/* Runtime gameplay artwork for the FruitBasket phone. SPDX-License-Identifier: GPL-3.0-or-later */
#include "ps5_skins.h"
#include "frame.h"
#include "rom_library.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#endif

/* Only the PNG reader is needed. Bound even a malformed stream's inflated
 * data, including the decoder's temporary allocations. */
enum { MAX_FILE = 32 * 1024 * 1024, MAX_PIXELS = 16 * 1024 * 1024 };
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 8192
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_MALLOC(n) ((size_t)(n) > 9u * MAX_PIXELS ? NULL : malloc(n))
#define STBI_REALLOC(p,n) ((size_t)(n) > 9u * MAX_PIXELS ? NULL : realloc(p,n))
#define STBI_FREE(p) free(p)
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"

/* Reserve the first 17 one-byte indices for the bundled artwork. */
enum { MAX_CUSTOM = 256 - 17, SIDE = 128, PANEL = 3 * SIDE, PANEL_LIMIT = 336, LID = 256,
       LCD_BOTTOM = 548, PANEL_TOP = 672, LID_BOTTOM = 696, PHONE_HEIGHT = 1536 };
_Static_assert(PS5_SKIN_TILES == 9, "A single 3 by 3 grid holds every controller");
struct skin {
    char name[256], suffix[5];
    uint32_t size;
    uint64_t modified;
};
static char folder[DIGAMMA_PATH_CAP];
static struct skin skins[MAX_CUSTOM];
static int count;

static int compare(const void *a, const void *b)
{
    const struct skin *left = a, *right = b;
    const char *x = left->name, *y = right->name;
    for (; *x && *y; ++x, ++y) {
        unsigned char l = *x, r = *y;
        if (l >= 'A' && l <= 'Z') l += 'a' - 'A';
        if (r >= 'A' && r <= 'Z') r += 'a' - 'A';
        if (l != r) return (int)l - r;
    }
    if (*x || *y) return *x ? 1 : -1;
    int order = strcmp(left->name, right->name);
    return order ? order : strcmp(left->suffix, right->suffix);
}

static int regular_directory(void)
{
    if (!folder[0]) return 0;
#ifdef _WIN32
    DWORD mode = GetFileAttributesA(folder);
    return mode != INVALID_FILE_ATTRIBUTES && (mode & FILE_ATTRIBUTE_DIRECTORY) &&
           !(mode & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    struct stat info;
    return !lstat(folder, &info) && S_ISDIR(info.st_mode);
#endif
}

static int metadata(const char *path, struct skin *file)
{
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow > MAX_FILE) return 0;
    file->size = info.nFileSizeLow;
    file->modified = ((uint64_t)info.ftLastWriteTime.dwHighDateTime << 32) | info.ftLastWriteTime.dwLowDateTime;
#else
    struct stat info;
    if (lstat(path, &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 || info.st_size > MAX_FILE) return 0;
    file->size = (uint32_t)info.st_size;
    file->modified = (uint64_t)info.st_mtim.tv_sec * 1000000000u + info.st_mtim.tv_nsec;
#endif
    return 1;
}

/* Check dimensions and the end marker before listing a new file. This also
 * lets a partially uploaded PNG appear on the next successful scan. */
static int readable(FILE *input)
{
    static const uint8_t marker[] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 174, 66, 96, 130};
    uint8_t end[sizeof marker];
    int w, h, channels;
    return !fseek(input, -(long)sizeof end, SEEK_END) &&
           fread(end, 1, sizeof end, input) == sizeof end && !memcmp(end, marker, sizeof end) &&
           !fseek(input, 0, SEEK_SET) && stbi_info_from_file(input, &w, &h, &channels) &&
           w >= 32 && h >= 32 && w <= STBI_MAX_DIMENSIONS && h <= STBI_MAX_DIMENSIONS &&
           w * h <= MAX_PIXELS;
}

void ps5_skins_init(const char *root)
{
    count = 0;
    int n = root && *root ? snprintf(folder, sizeof folder, "%s/skins", root) : -1;
    if (n < 0 || n >= (int)sizeof folder) {
        folder[0] = 0;
        return;
    }
#ifdef _WIN32
    _mkdir(folder);
#else
    mkdir(folder, 0777);
#endif
    ps5_skins_scan();
}

int ps5_skins_count(void) { return count; }

const char *ps5_skin_name(int index)
{
    return index >= 0 && index < count ? skins[index].name : "";
}

int ps5_skin_find(const char *name)
{
    if (name && *name)
        for (int i = 0; i < count; ++i)
            if (!strcmp(skins[i].name, name)) return i;
    return -1;
}

static int file_path(char *path, const struct skin *file)
{
    int n = snprintf(path, DIGAMMA_PATH_CAP, "%s/%s%s", folder, file->name, file->suffix);
    return n > 0 && n < DIGAMMA_PATH_CAP;
}

int ps5_skins_scan(void)
{
    DIR *dir = regular_directory() ? opendir(folder) : NULL;
    if (!dir) {
        int changed = count != 0;
        count = 0;
        return changed;
    }
    struct skin *next = calloc(MAX_CUSTOM, sizeof *next);
    if (!next) { closedir(dir); return 0; }
    const struct dirent *entry;
    int n = 0;
    while (n < MAX_CUSTOM && (entry = readdir(dir))) {
        const char *name = entry->d_name;
        size_t length = strlen(name);
        if (length <= 4 || length >= sizeof next->name || name[0] == '.') continue;
        const char *ext = name + length - 4;
        if (ext[0] != '.' || (ext[1] != 'p' && ext[1] != 'P') ||
            (ext[2] != 'n' && ext[2] != 'N') || (ext[3] != 'g' && ext[3] != 'G')) continue;
        /* The SDK interprets tilde escapes in bound text. */
        if (strpbrk(name, "~\\/:") || strcspn(name, "\r\n\t") != length) continue;
        struct skin *item = &next[n];
        memset(item, 0, sizeof *item);
        memcpy(item->name, name, length - 4);
        strcpy(item->suffix, ext);
        char path[DIGAMMA_PATH_CAP];
        if (!file_path(path, item) || !metadata(path, item)) continue;
        int old = ps5_skin_find(item->name);
        if (old < 0 || memcmp(&skins[old], item, sizeof *item)) {
            FILE *input = fopen(path, "rb");
            if (!input) continue;
            int good = readable(input);
            fclose(input);
            if (!good) continue;
        }
        ++n;
    }
    closedir(dir);
    qsort(next, n, sizeof *next, compare);
    /* On a case-sensitive filesystem two extensions can share one stem. */
    int unique = 0;
    for (int i = 0; i < n; ++i)
        if (!unique || strcmp(next[i].name, next[unique-1].name))
            next[unique++] = next[i];
    int changed = unique != count || memcmp(next, skins, unique * sizeof *next);
    if (changed) {
        count = unique;
        memcpy(skins, next, count * sizeof *next);
    }
    free(next);
    return changed;
}

struct rect { int x, y, w, h; };

/* Treat transparent padding and black phone glass alike. */
static struct rect ink_bounds(const uint8_t *image, int w, int h)
{
    int left = w, top = h, right = 0, bottom = 0;
    for (int y = 0; y < h; ++y) {
        const uint8_t *p = image + y * w * 4;
        for (int x = 0; x < w; ++x, p += 4) {
            if (!p[3] || !(p[0] | p[1] | p[2])) continue;
            if (x < left) left = x;
            if (x >= right) right = x + 1;
            if (y < top) top = y;
            bottom = y + 1;
        }
    }
    return (struct rect){left, top, right - left, bottom - top};
}

static int find_lcd(const uint8_t *image, int width, struct rect ink, struct rect *lcd)
{
    /* Intersect the central transparent spans enclosed by a visible frame. */
    int top = ink.y, left = ink.x, right = ink.x + ink.w;
    for (int y = ink.y; y < ink.y + 2 * ink.h / 3; ++y) {
        const uint8_t *alpha = image + y * width * 4 + 3;
        int a = ink.x + ink.w / 2, b = a;
        while (a > ink.x && alpha[4 * (a - 1)] <= 4) --a;
        while (b < ink.x + ink.w && alpha[4 * b] <= 4) ++b;
        if (a > ink.x && b < ink.x + ink.w && b - a >= ink.w / 3 && b > left && a < right) {
            if (a > left) left = a;
            if (b < right) right = b;
            continue;
        }
        if (top > ink.y && y - top >= ink.w / 4 && right - left >= ink.w / 3) {
            *lcd = (struct rect){left, top, right - left, y - top};
            return 1;
        }
        top = y + 1;
        left = ink.x;
        right = ink.x + ink.w;
    }
    /* Opaque SP shells have a 3:2 black opening at 82.5% casing width.
     * Ignore the faint outline, but reject artwork inside the aperture. */
    int w = (ink.w * 33 + 20) / 40, h = (ink.w * 11 + 10) / 20;
    int x = ink.x + (ink.w - w) / 2, y = ink.y + (ink.w * 27 + 100) / 200;
    if (x <= ink.x || y <= ink.y || y + h >= ink.y + ink.h || x + w >= ink.x + ink.w) return 0;
    for (int j = y + 2; j < y + h - 2; ++j) {
        for (int i = x + 2; i < x + w - 2; ++i) {
            const uint8_t *pixel = image + (j * width + i) * 4;
            if (pixel[3] > 4 && (pixel[0] > 12 || pixel[1] > 12 || pixel[2] > 12)) return 0;
        }
    }
    *lcd = (struct rect){x, y, w, h};
    return 1;
}

/* Box-average source areas into BC7 texels. Alpha is composited over black.
 * The clamshell's three slices along each axis keep the LCD aligned with
 * the fixed gameplay rectangle even when the source has extra margins. */
static void scale_rect(uint8_t *texture, int pitch, const uint8_t *image, int stride,
                       struct rect src, struct rect dst)
{
    for (int j = 0; j < dst.h; ++j) {
        int y0 = src.y + j * src.h / dst.h, y1 = src.y + (j + 1) * src.h / dst.h;
        if (y0 == y1) ++y1;
        for (int i = 0; i < dst.w; ++i) {
            int x0 = src.x + i * src.w / dst.w, x1 = src.x + (i + 1) * src.w / dst.w;
            if (x0 == x1) ++x1;
            uint64_t sum[3] = {0};
            for (int y = y0; y < y1; ++y) {
                const uint8_t *p = image + (y * stride + x0) * 4;
                for (int x = x0; x < x1; ++x, p += 4)
                    for (int k = 0; k < 3; ++k) sum[k] += p[k] * p[3];
            }
            uint8_t *pixel = texture + ((dst.y + j) * pitch + dst.x + i) * 4;
            uint64_t denom = (uint64_t)(x1 - x0) * (y1 - y0) * 255;
            for (int k = 0; k < 3; ++k) pixel[k] = (uint8_t)((sum[k] + denom / 2) / denom);
        }
    }
}

static int normalize(uint8_t *panel, uint8_t *lid, const uint8_t *image, int width, int height)
{
    struct rect ink = ink_bounds(image, width, height);
    if (ink.w < 16 || ink.h < 16) return -1;
    if (ink.h * 5 <= ink.w * 6) {
        /* The bottom 864 phone pixels start at y=672. Leave at least 48
         * texture rows clear so the controls start at or below y=780. */
        int cols = PANEL, rows = (ink.h * PANEL + width / 2) / width;
        if (rows < 1) return -1;
        if (rows > PANEL_LIMIT) {
            rows = PANEL_LIMIT;
            cols = (width * rows + ink.h / 2) / ink.h;
        }
        scale_rect(panel, PANEL, image, width, (struct rect){0, ink.y, width, ink.h},
                   (struct rect){(PANEL - cols) / 2, PANEL - rows, cols, rows});
        return 0;
    }
    struct rect lcd;
    if (!find_lcd(image, width, ink, &lcd)) return -1;
    const int x[] = {ink.x, lcd.x, lcd.x + lcd.w, ink.x + ink.w};
    /* The two pictures overlap for 24 phone units at the hinge. Sample the
     * same strip of source artwork twice so the lid extends behind the panel. */
    int bottom = ink.y + ink.h, edge = lcd.y + lcd.h;
    int span = bottom - edge;
    int panel_top = edge + span * (PANEL_TOP - LCD_BOTTOM) / (PHONE_HEIGHT - LCD_BOTTOM);
    int lid_end = bottom - span * (PHONE_HEIGHT - LID_BOTTOM) / (PHONE_HEIGHT - LCD_BOTTOM);
    const int y[] = {ink.y, lcd.y, edge, lid_end};
    /* 864x1536 phone: shell x=32..832, LCD x=102..762 and y=108..548.
     * Round the aperture outward in the lid's 864x696 display rectangle. */
    static const int tx[] = {9, 30, 226, 247}, ty[] = {0, 39, 202, LID};
    static const int px[] = {14, 45, 339, 370};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (i == 1 && j == 1) continue;
            scale_rect(lid, LID, image, width,
                       (struct rect){x[i], y[j], x[i+1]-x[i], y[j+1]-y[j]},
                       (struct rect){tx[i], ty[j], tx[i+1]-tx[i], ty[j+1]-ty[j]});
        }
        scale_rect(panel, PANEL, image, width,
                   (struct rect){x[i], panel_top, x[i+1]-x[i], bottom-panel_top},
                   (struct rect){px[i], 0, px[i+1]-px[i], PANEL});
    }
    return 1;
}

int ps5_skin_decode(int index, uint8_t tiles[PS5_SKIN_TILES][16384], uint8_t lid[65536])
{
    if (index < 0 || index >= count || !tiles || !lid || !regular_directory()) return -1;
    char path[DIGAMMA_PATH_CAP];
    struct skin check;
    if (!file_path(path, &skins[index]) || !metadata(path, &check)) return -1;
    FILE *input = fopen(path, "rb");
    if (!input) return -1;
    int w, h, channels;
    uint8_t *image = readable(input) ? stbi_load_from_file(input, &w, &h, &channels, 4) : NULL;
    fclose(input);
    if (!image) return -1;
    /* Reuse the lid's scratch space to encode each lower tile in turn. */
    uint8_t *texture = calloc(PANEL * PANEL + LID * LID, 4);
    uint8_t *scratch = texture ? texture + PANEL * PANEL * 4 : NULL;
    int type = texture ? normalize(texture, scratch, image, w, h) : -1;
    stbi_image_free(image);
    if (type >= 0) {
        for (int i = 0; i < PANEL * PANEL + LID * LID; ++i) texture[i * 4 + 3] = 255;
        digamma_encode_lid(scratch, lid);
        for (int i = 0; i < PS5_SKIN_TILES; ++i) {
            int x = (i % 3) * SIDE;
            int top = (i / 3) * SIDE;
            for (int row = 0; row < SIDE; ++row)
                memcpy(scratch + 4 * row * SIDE, texture + 4 * ((top + row) * PANEL + x), 4 * SIDE);
            digamma_encode_tile(scratch, tiles[i]);
        }
    }
    free(texture);
    return type;
}
