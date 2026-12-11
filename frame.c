// BC7 encoder and tiling adapted from FruityFish cover.c.
// Copyright (C) 2026 hadobedo. GPL-3.0-or-later (see LICENSE).
#include <string.h>
#include "frame.h"
#include "themes_gen.h"

// ---- BC7 mode 6 (one subset, RGBA 7+7 bit endpoints with a p-bit each, 4-bit indices) ----
static const int W4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

// endpoint v[4] (0..255) -> 7-bit c[4] + p, chosen for the smallest error; e = the decoded endpoint
static void quant(const float v[4], int c[4], int *p, int e[4]) {
    int best = 1 << 30;
    for (int pp = 0; pp < 2; pp++) {
        int cc[4], ee[4], err = 0;
        for (int k = 0; k < 4; k++) {
            int q = (int)((v[k] - pp) / 2.0f + 0.5f);
            if (q < 0) q = 0;
            if (q > 127) q = 127;
            cc[k] = q; ee[k] = (q << 1) | pp;
            int d = ee[k] - (int)(v[k] + 0.5f); err += d * d;
        }
        if (err < best) { best = err; *p = pp; memcpy(c, cc, sizeof cc); memcpy(e, ee, sizeof ee); }
    }
}
static void bc7_block(const uint8_t px[16][4], uint8_t out[16]) {
    float mean[4] = {0}, cov[4][4] = {{0}};
    for (int i = 0; i < 16; i++) for (int k = 0; k < 4; k++) mean[k] += px[i][k] / 16.0f;
    for (int i = 0; i < 16; i++) for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++)
        cov[a][b] += (px[i][a] - mean[a]) * (px[i][b] - mean[b]);
    float ax[4] = { 1, 1, 1, 0.25f };                       // principal axis by power iteration
    for (int it = 0; it < 8; it++) {
        float nx[4] = {0}, m = 0;
        for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) nx[a] += cov[a][b] * ax[b];
        for (int a = 0; a < 4; a++) if (nx[a] * nx[a] > m) m = nx[a] * nx[a];
        if (m < 1e-6f) break;
        float s = 1.0f / __builtin_sqrtf(m);
        for (int a = 0; a < 4; a++) ax[a] = nx[a] * s;
    }
    float tmin = 1e9f, tmax = -1e9f, l2 = 0;
    for (int a = 0; a < 4; a++) l2 += ax[a] * ax[a];
    for (int i = 0; i < 16; i++) {
        float t = 0;
        for (int a = 0; a < 4; a++) t += (px[i][a] - mean[a]) * ax[a];
        t /= l2 > 1e-6f ? l2 : 1;
        if (t < tmin) tmin = t;
        if (t > tmax) tmax = t;
    }
    if (l2 <= 1e-6f) tmin = tmax = 0;
    float v0[4], v1[4];
    for (int a = 0; a < 4; a++) {
        v0[a] = mean[a] + tmin * ax[a]; v1[a] = mean[a] + tmax * ax[a];
        if (v0[a] < 0) v0[a] = 0;
        if (v0[a] > 255) v0[a] = 255;
        if (v1[a] < 0) v1[a] = 0;
        if (v1[a] > 255) v1[a] = 255;
    }
    int c0[4], c1[4], p0, p1, e0[4], e1[4];
    quant(v0, c0, &p0, e0); quant(v1, c1, &p1, e1);
    int pal[16][4], idx[16];
    for (int j = 0; j < 16; j++) for (int a = 0; a < 4; a++) pal[j][a] = ((64 - W4[j]) * e0[a] + W4[j] * e1[a] + 32) >> 6;
    for (int i = 0; i < 16; i++) {
        int best = 1 << 30, bj = 0;
        for (int j = 0; j < 16; j++) {
            int d = 0;
            for (int a = 0; a < 4; a++) { int x = pal[j][a] - px[i][a]; d += x * x; }
            if (d < best) { best = d; bj = j; }
        }
        idx[i] = bj;
    }
    if (idx[0] & 8) {                                       // anchor index has 3 bits: its top bit must be 0
        int t[4]; memcpy(t, c0, sizeof t); memcpy(c0, c1, sizeof t); memcpy(c1, t, sizeof t);
        int tp = p0; p0 = p1; p1 = tp;
        for (int i = 0; i < 16; i++) idx[i] = 15 - idx[i];
    }
    /* Mode marker, endpoints and their first p-bit occupy the low word.
     * The other p-bit and the three-bit anchor share the first high nibble. */
    uint64_t low = UINT64_C(0x40) | (uint64_t)p0 << 63;
    uint64_t high = (uint64_t)p1 | (uint64_t)idx[0] << 1;
    for (unsigned a = 0; a < 4; a++) {
        low |= (uint64_t)c0[a] << (7 + a * 14);
        low |= (uint64_t)c1[a] << (14 + a * 14);
    }
    for (unsigned i = 1; i < 16; i++) high |= (uint64_t)idx[i] << (i * 4);
    for (unsigned i = 0; i < 8; i++) {
        out[i] = (uint8_t)(low >> (i * 8));
        out[i + 8] = (uint8_t)(high >> (i * 8));
    }
}
// FruitBasket textures are GPU-swizzled: block (x, y) of the 64x64 blocks sits at block address bits
// y0 y1 x0 x1 y2 x2 y3 x3 x4 x5 y4 y5 (bit 0 first). Found from the game's own icon (decodes cleanly only this way).
static uint32_t swz(uint32_t x, uint32_t y) {
    return ((y & 1) << 0) | ((y >> 1 & 1) << 1) | ((x & 1) << 2) | ((x >> 1 & 1) << 3) | ((y >> 2 & 1) << 4) |
           ((x >> 2 & 1) << 5) | ((y >> 3 & 1) << 6) | ((x >> 3 & 1) << 7) | ((x >> 4 & 1) << 8) | ((x >> 5 & 1) << 9) |
           ((y >> 4 & 1) << 10) | ((y >> 5 & 1) << 11);
}

enum { BLOCK_CACHE_SIZE = 4096 };
static struct cached_block {
    uint8_t rgba[16][4];
    uint8_t encoded[16];
    uint8_t ready;
} block_cache[BLOCK_CACHE_SIZE];

static void encode_cached(const uint8_t block[16][4], uint8_t out[16])
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int i = 0; i < 16; i += 2) {
        uint64_t pair;
        memcpy(&pair, &block[i], sizeof pair);
        hash = (hash ^ pair) * UINT64_C(1099511628211);
    }
    struct cached_block *entry = &block_cache[(hash ^ (hash >> 32)) & (BLOCK_CACHE_SIZE - 1)];
    if (!entry->ready || memcmp(entry->rgba, block, sizeof entry->rgba)) {
        bc7_block(block, entry->encoded);
        memcpy(entry->rgba, block, sizeof entry->rgba);
        entry->ready = 1;
    }
    memcpy(out, entry->encoded, sizeof entry->encoded);
}

struct frame_box { unsigned x, y, w, h; };

static int valid_video(struct digamma_video video)
{
    return video.rgba && video.width && video.height && video.width <= 1024 && video.height <= 1024 &&
           video.pitch >= video.width * 4u && video.pitch <= 4096;
}

static void encode_box(struct digamma_video video, struct frame_box area, struct frame_box game,
                       uint8_t out[DIGAMMA_FRAME_BYTES])
{
    unsigned columns[256];
    for (unsigned x = game.x; x < game.x + game.w; ++x)
        columns[x] = (x - game.x) * video.width / game.w * 4;
    static const uint8_t black[16] = {0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255};
    for (unsigned by = area.y / 4; by < (area.y + area.h) / 4; by++) {
        const uint8_t *rows[4] = {0};
        for (unsigned y = 0; y < 4; y++) {
            const unsigned row = by * 4 + y;
            if (row >= game.y && row < game.y + game.h)
                rows[y] = video.rgba + (row - game.y) * video.height / game.h * video.pitch;
        }
        for (unsigned bx = area.x / 4; bx < (area.x + area.w) / 4; bx++) {
            uint8_t block[16][4];
            const unsigned left = bx * 4;
            const int inside = left >= game.x && left + 4 <= game.x + game.w;
            for (unsigned y = 0; y < 4; y++) {
                if (!rows[y]) {
                    memcpy(&block[y * 4], black, sizeof black);
                } else if (inside) {
                    for (unsigned x = 0; x < 4; x++)
                        memcpy(block[y * 4 + x], rows[y] + columns[left + x], 4);
                } else {
                    for (unsigned x = 0; x < 4; x++) {
                        const unsigned column = left + x;
                        const uint8_t *pixel = column >= game.x && column < game.x + game.w ?
                                               rows[y] + columns[column] : black;
                        memcpy(block[y * 4 + x], pixel, 4);
                    }
                }
            }
            encode_cached(block, out + swz(bx, by) * 16);
        }
    }
}

int digamma_encode_video(struct digamma_video video, enum digamma_system system,
                          uint8_t out[DIGAMMA_FRAME_BYTES])
{
    if (!valid_video(video)) return -1;
    /* The texture is square but the phone paints it into a 720x648 widget. */
    unsigned height = 256;
    if (system == DIGAMMA_GBA) height = 256 * 10 * 2 / (9 * 3);
    else if (system != DIGAMMA_GB) height = 256 * 10 * 3 / (9 * 4);
    encode_box(video, (struct frame_box){0, 0, 256, 256},
               (struct frame_box){0, (256 - height) / 2, 256, height}, out);
    return 0;
}

void digamma_theme_begin(enum digamma_theme theme, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    if (theme == DIGAMMA_THEME_POCKET_BLACK) memcpy(out, theme_pocket_black, DIGAMMA_FRAME_BYTES);
    if (theme == DIGAMMA_THEME_ATOMIC_PURPLE) memcpy(out, theme_atomic_purple, DIGAMMA_FRAME_BYTES);
}

int digamma_encode_themed_video(struct digamma_video video, enum digamma_system system,
                                 uint8_t out[DIGAMMA_FRAME_BYTES])
{
    if (!valid_video(video)) return -1;
    const struct frame_box area = {THEME_GAME_LEFT, THEME_GAME_TOP, THEME_GAME_WIDTH, THEME_GAME_HEIGHT};
    const unsigned ratio_w = system == DIGAMMA_GB ? 10 : system == DIGAMMA_GBA ? 3 : 4;
    const unsigned ratio_h = system == DIGAMMA_GB ? 9 : system == DIGAMMA_GBA ? 2 : 3;
    const unsigned texture_w = ratio_w * THEME_VIEW_HEIGHT;
    const unsigned texture_h = ratio_h * THEME_VIEW_WIDTH;
    struct frame_box game = area;
    if (area.w * texture_h > area.h * texture_w) game.w = area.h * texture_w / texture_h;
    else game.h = area.w * texture_h / texture_w;
    game.x += (area.w - game.w) / 2;
    game.y += (area.h - game.h) / 2;
    encode_box(video, area, game, out);
    return 0;
}

void digamma_encode_frame(const uint8_t *rgba, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    digamma_encode_video((struct digamma_video){rgba, GB_CORE_WIDTH, GB_CORE_HEIGHT, GB_CORE_WIDTH * 4},
                          DIGAMMA_GB, out);
}
