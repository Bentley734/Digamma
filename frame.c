// BC7 encoder and tiling adapted from FruityFish cover.c.
// Copyright (C) 2026 hadobedo. GPL-3.0-or-later (see LICENSE).
#include <string.h>
#include "frame.h"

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

/* Static artwork can be encoded on the app thread without touching the
 * renderer's block cache. Each 64px square holds 16 x 16 swizzled blocks. */
static void encode_picture(const uint8_t *rgba, uint8_t *out, unsigned side)
{
    for (unsigned y = 0; y < side / 4; ++y) {
        for (unsigned x = 0; x < side / 4; ++x) {
            uint8_t block[16][4];
            for (unsigned row = 0; row < 4; ++row)
                memcpy(&block[row * 4], rgba + ((y * 4 + row) * side + x * 4) * 4, 16);
            unsigned tile = (y / 16) * (side / 64) + x / 16;
            bc7_block(block, out + (tile * 256 + swz(x % 16, y % 16)) * 16);
        }
    }
}

void digamma_encode_tile(const uint8_t *rgba, uint8_t *out)
{
    encode_picture(rgba, out, 128);
}

void digamma_encode_lid(const uint8_t *rgba, uint8_t *out)
{
    encode_picture(rgba, out, 256);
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

static int valid_video(struct digamma_video video)
{
    return video.rgba && video.width && video.height && video.width <= 1024 && video.height <= 1024 &&
           video.pitch >= video.width * 4u && video.pitch <= 4096;
}

struct frame_grid {
    unsigned width, height, step;  // A zero step selects proportional sampling.
};

static struct frame_grid integer_frame_grid(struct digamma_video video)
{
    struct frame_grid grid = {video.width, video.height, 1};
    /* A 512px SNES raster or a 320px Genesis mode cannot fit in one
     * texture at 1:1. Divide both axes by the same integer throughout. */
    while (grid.width > DIGAMMA_FRAME_SIDE || grid.height > DIGAMMA_FRAME_SIDE) {
        grid.width = (grid.width + 1) / 2;
        grid.height = (grid.height + 1) / 2;
        grid.step *= 2;
    }
    return grid;
}

unsigned digamma_video_scale(struct digamma_video video, enum digamma_system system,
                             enum digamma_theme theme)
{
    (void)theme;
    if (!valid_video(video)) return 3;
    const struct frame_grid grid = integer_frame_grid(video);
    if (system == DIGAMMA_SNES && grid.step > 1) return 2;
    if ((system == DIGAMMA_GB || (system == DIGAMMA_GENESIS && grid.step > 1)) &&
        grid.width * 4 <= 820 && grid.height * 4 <= 800)
        return 4;
    return 3;
}

static struct frame_grid proportional_frame_grid(struct digamma_video video, unsigned height)
{
    enum { FIT_WIDTH = DIGAMMA_FRAME_SIDE };
    // Match the limiting axis. Round only the other dimension to a texel.
    struct frame_grid grid = {FIT_WIDTH, height, 0};
    if (video.width * height >= video.height * FIT_WIDTH) {
        grid.height = (video.height * FIT_WIDTH + video.width / 2) / video.width;
        if (!grid.height) grid.height = 1;
    } else {
        grid.width = (video.width * height + video.height / 2) / video.height;
        if (!grid.width) grid.width = 1;
    }
    return grid;
}

static unsigned sample_position(unsigned index, unsigned source, unsigned target, unsigned step)
{
    if (step) return index * step;
    // Nearest source sample to the center of this target texel.
    return ((2 * index + 1) * source) / (2 * target);
}

static void encode_video_grid(struct digamma_video video, struct frame_grid grid,
                              uint8_t out[DIGAMMA_FRAME_BYTES])
{
    const int contiguous = grid.step == 1 || (!grid.step && grid.width == video.width);
    unsigned x_offset[DIGAMMA_FRAME_SIDE], y_offset[DIGAMMA_FRAME_SIDE];
    for (unsigned x = 0; x < grid.width; x++)
        x_offset[x] = sample_position(x, video.width, grid.width, grid.step) * 4;
    for (unsigned y = 0; y < grid.height; y++)
        y_offset[y] = sample_position(y, video.height, grid.height, grid.step) * (unsigned)video.pitch;
    const unsigned left = (DIGAMMA_FRAME_SIDE - grid.width) / 2;
    const unsigned top = (DIGAMMA_FRAME_SIDE - grid.height) / 2;
    const unsigned right = left + grid.width;
    const unsigned bottom = top + grid.height;
    static const uint8_t transparent[16] = {0};
    static const uint8_t transparent_bc7[16] = {0x40};
    for (unsigned by = 0; by < DIGAMMA_FRAME_SIDE / 4; ++by) {
        const unsigned y0 = by * 4;
        const int outside_row = y0 + 4 <= top || y0 >= bottom;
        const uint8_t *rows[4] = {0};
        for (unsigned y = 0; y < 4; y++) {
            const unsigned row = y0 + y;
            if (row >= top && row < bottom)
                rows[y] = video.rgba + y_offset[row - top];
        }
        for (unsigned bx = 0; bx < DIGAMMA_FRAME_SIDE / 4; ++bx) {
            const unsigned x0 = bx * 4;
            uint8_t *encoded = out + swz(bx, by) * 16;
            if (outside_row || x0 + 4 <= left || x0 >= right) {
                memcpy(encoded, transparent_bc7, sizeof transparent_bc7);
                continue;
            }
            uint8_t block[16][4];
            const int inside = x0 >= left && x0 + 4 <= right;
            for (unsigned y = 0; y < 4; y++) {
                if (!rows[y]) {
                    memcpy(&block[y * 4], transparent, sizeof transparent);
                } else if (inside && contiguous) {
                    memcpy(&block[y * 4], rows[y] + (x0 - left) * 4, 16);
                    for (unsigned x = 0; x < 4; ++x) block[y * 4 + x][3] = 255;
                } else {
                    for (unsigned x = 0; x < 4; x++) {
                        const unsigned column = x0 + x;
                        if (inside || (column >= left && column < right)) {
                            const uint8_t *pixel = rows[y] + x_offset[column - left];
                            memcpy(block[y * 4 + x], pixel, 3);
                            block[y * 4 + x][3] = 255;
                        } else {
                            memcpy(block[y * 4 + x], transparent, 4);
                        }
                    }
                }
            }
            encode_cached(block, encoded);
        }
    }
}

int digamma_encode_video(struct digamma_video video, enum digamma_system system,
                          uint8_t out[DIGAMMA_FRAME_BYTES])
{
    (void)system;
    if (!out || !valid_video(video)) return -1;
    encode_video_grid(video, integer_frame_grid(video), out);
    return 0;
}

int digamma_encode_fit_video(struct digamma_video video, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    if (!out || !valid_video(video)) return -1;
    encode_video_grid(video, proportional_frame_grid(video, 240), out);
    return 0;
}

unsigned digamma_sp_scale(struct digamma_video video)
{
    if (!valid_video(video)) return 1;
    struct frame_grid grid = integer_frame_grid(video);
    for (unsigned scale = 3; scale > 1; --scale)
        if (grid.width*scale <= 660 && grid.height*scale <= 440) return scale;
    return 1;
}

int digamma_encode_sp_video(struct digamma_video video, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    if (!out || !valid_video(video)) return -1;
    /* 171 rows on a 656-wide texture occupy 438px of the 440px LCD. */
    encode_video_grid(video, proportional_frame_grid(video, 171), out);
    return 0;
}

void digamma_encode_frame(const uint8_t *rgba, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    digamma_encode_video((struct digamma_video){rgba, GB_CORE_WIDTH, GB_CORE_HEIGHT, GB_CORE_WIDTH * 4},
                          DIGAMMA_GB, out);
}
