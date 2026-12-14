/* PS5 save slots and Quick Resume. SPDX-License-Identifier: GPL-3.0-or-later */
#include "ps5_states.h"
#include "emulation.h"
#include "rom_library.h"
#include "save_file.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#endif

enum { MAX_BYTES = 32 * 1024 * 1024, HASH_BYTES = 32 };

/* Bump this tag whenever a built-in core changes its snapshot format.
 * PS5 and PC payloads can have different native layouts. */
static const char format[8] = "DGPS501";
struct identity {
    char format[8], key[DIGAMMA_ROM_KEY_MAX + 1];
    uint8_t rom_hash[HASH_BYTES];
};

/* Separate hashes let the picker read only the fixed-size header. */
struct header {
    uint8_t header_hash[HASH_BYTES], payload_hash[HASH_BYTES];
    struct identity id;
    uint32_t slot, bytes;
    int64_t written;
    uint8_t rgba[PS5_STATE_WIDTH * PS5_STATE_HEIGHT * 4];
};
_Static_assert(sizeof(struct header) % 16 == 0, "Keep the core payload naturally aligned");

struct session {
    struct identity id;
    char directory[DIGAMMA_PATH_CAP], prefix[DIGAMMA_PATH_CAP];
    size_t size;
};
static struct session active;
static struct header preview; /* One app thread. Keep the thumbnail off its stack. */
static const char *error = "";

const char *ps5_state_error(void) { return error; }
static int fail(const char *message)
{
    error = message;
    return -1;
}

/* BLAKE2s-256 for ROM identity and corruption detection. Both x86-64
 * targets store words little-endian and support unaligned byte copies.
 * Inputs are capped at 32 MiB, so the counter's high word stays zero. */
static const uint32_t iv[8] = {
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
};
static uint32_t rotate(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void hash_block(uint32_t h[8], const void *block, uint32_t count, int final)
{
    static const uint8_t sigma[10][16] = {
        {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15},
        {14,10,4,8,9,15,13,6,1,12,0,2,11,7,5,3},
        {11,8,12,0,5,2,15,13,10,14,3,6,7,1,9,4},
        {7,9,3,1,13,12,11,14,2,6,5,10,4,0,15,8},
        {9,0,5,7,2,4,10,15,14,1,11,12,6,8,3,13},
        {2,12,6,10,0,11,8,3,4,13,7,5,15,14,1,9},
        {12,5,1,15,14,13,4,10,0,7,6,3,9,2,8,11},
        {13,11,7,14,12,1,3,9,5,0,15,4,8,6,2,10},
        {6,15,14,9,11,3,0,8,12,2,13,7,1,4,10,5},
        {10,2,8,4,7,6,1,5,15,11,9,14,3,12,13,0},
    };
    uint32_t m[16], v[16];
    memcpy(m, block, sizeof m);
    memcpy(v, h, sizeof iv);
    memcpy(v + 8, iv, sizeof iv);
    v[12] ^= count;
    if (final) v[14] = ~v[14];
#define MIX(a,b,c,d,i) do { \
    v[a] += v[b] + m[s[i]]; v[d] = rotate(v[d] ^ v[a], 16); \
    v[c] += v[d]; v[b] = rotate(v[b] ^ v[c], 12); \
    v[a] += v[b] + m[s[(i)+1]]; v[d] = rotate(v[d] ^ v[a], 8); \
    v[c] += v[d]; v[b] = rotate(v[b] ^ v[c], 7); \
} while (0)
    for (int r = 0; r < 10; ++r) {
        const uint8_t *s = sigma[r];
        MIX(0,4,8,12,0); MIX(1,5,9,13,2); MIX(2,6,10,14,4); MIX(3,7,11,15,6);
        MIX(0,5,10,15,8); MIX(1,6,11,12,10); MIX(2,7,8,13,12); MIX(3,4,9,14,14);
    }
#undef MIX
    for (int i = 0; i < 8; ++i) h[i] ^= v[i] ^ v[i + 8];
}

/* A file is streamed in 4 KiB pieces, memory inputs need no scratch copy. */
static int digest(FILE *file, const void *data, size_t size, uint8_t out[HASH_BYTES])
{
    uint32_t h[8];
    memcpy(h, iv, sizeof h);
    h[0] ^= 0x01010020;
    const uint8_t *p = data;
    uint8_t buffer[4096];
    for (size_t offset = 0; offset < size; offset += 64) {
        size_t left = size - offset;
        if (file && !(offset % sizeof buffer)) {
            size_t n = left < sizeof buffer ? left : sizeof buffer;
            if (fread(buffer, 1, n, file) != n) return 0;
            p = buffer;
        }
        if (left < 64) {
            uint8_t end[64] = {0};
            memcpy(end, p, left);
            hash_block(h, end, (uint32_t)size, 1);
            break;
        }
        hash_block(h, p, (uint32_t)(offset + 64), left == 64);
        p += 64;
    }
    memcpy(out, h, HASH_BYTES);
    return size != 0;
}

static int cartridge_hash(const char *path, uint8_t hash[HASH_BYTES])
{
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    long length = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    int ok = length > 0 && length <= MAX_BYTES && !fseek(file, 0, SEEK_SET) &&
             digest(file, NULL, (size_t)length, hash) && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return ok;
}

static int valid_key(const char *key)
{
    char path[DIGAMMA_PATH_CAP];
    if (!key || strlen(key) > DIGAMMA_ROM_KEY_MAX || strchr(key, ':') ||
        digamma_rom_path(path, "roms", key, "")) return 0;
    for (const unsigned char *p = (const unsigned char *)key; *p; ++p)
        if (*p < ' ') return 0;
    return 1;
}

static int directory(struct session *s, const char *root, int create)
{
    if (!root || !*root) return 0;
    int n = snprintf(s->directory, sizeof s->directory, "%s/states", root);
    if (n <= 0 || n >= DIGAMMA_PATH_CAP - 80) return 0;
#ifdef _WIN32
    if (create && _mkdir(s->directory) && errno != EEXIST) return 0;
    DWORD attrs = GetFileAttributesA(s->directory);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    if (create && mkdir(s->directory, 0777) && errno != EEXIST) return 0;
    struct stat info;
    return !lstat(s->directory, &info) && S_ISDIR(info.st_mode);
#endif
}

/* The stored cartridge name is never used as a path. */
static void make_prefix(struct session *s)
{
    uint8_t hash[HASH_BYTES];
    digest(NULL, &s->id, sizeof s->id, hash);
    char name[33];
    for (unsigned i = 0; i < 16; ++i) snprintf(name + 2 * i, 3, "%02x", hash[i]);
    snprintf(s->prefix, sizeof s->prefix, "%s/%s", s->directory, name);
}

void ps5_state_close(void) { memset(&active, 0, sizeof active); }
int ps5_state_available(void) { return active.size != 0; }

int ps5_state_open(const char *root, const char *key, const char *rom_path)
{
    ps5_state_close();
    error = "";
    if (!valid_key(key) || !rom_path || !*rom_path) return fail("Invalid cartridge path");
    size_t size = digamma_state_size();
    if (!size || size > MAX_BYTES) return fail("Save states unavailable for this core");
    if (!directory(&active, root, 1)) return fail("Check the states folder");
    memcpy(active.id.format, format, sizeof format);
    strcpy(active.id.key, key);
    if (!cartridge_hash(rom_path, active.id.rom_hash)) return fail("Cannot identify the cartridge");
    make_prefix(&active);
    active.size = size;
    return 0;
}

static int slot_path(const struct session *s, int slot, char path[DIGAMMA_PATH_CAP])
{
    if ((unsigned)slot > 3 || !s->prefix[0]) return 0;
    int n = snprintf(path, DIGAMMA_PATH_CAP, "%s-%d.dgs", s->prefix, slot);
    return n > 0 && n < DIGAMMA_PATH_CAP;
}

static void thumbnail(uint8_t *rgba, struct digamma_video v)
{
    for (size_t i = 0; i < PS5_STATE_WIDTH * PS5_STATE_HEIGHT; ++i) rgba[4 * i + 3] = 255;
    if (!v.rgba || !v.width || !v.height || v.pitch < v.width * 4) return;
    unsigned w = PS5_STATE_WIDTH, h = PS5_STATE_HEIGHT;
    if (v.width * h > v.height * w) h = (v.height * w + v.width / 2) / v.width;
    else w = (v.width * h + v.height / 2) / v.height;
    unsigned left = (PS5_STATE_WIDTH - w) / 2, top = (PS5_STATE_HEIGHT - h) / 2;
    for (unsigned y = 0; y < h; ++y) {
        const uint8_t *row = v.rgba + ((2 * y + 1) * v.height / (2 * h)) * v.pitch;
        uint8_t *out = rgba + 4 * ((top + y) * PS5_STATE_WIDTH + left);
        for (unsigned x = 0; x < w; ++x)
            memcpy(out + 4 * x, row + 4 * ((2 * x + 1) * v.width / (2 * w)), 3);
    }
}

static void header_digest(const struct header *h, uint8_t hash[HASH_BYTES])
{
    digest(NULL, (const uint8_t *)h + HASH_BYTES, sizeof *h - HASH_BYTES, hash);
}

int ps5_state_save(int slot)
{
    error = "";
    char path[DIGAMMA_PATH_CAP];
    if (!active.size || !slot_path(&active, slot, path)) return fail("Save slot unavailable");
    struct header *h = calloc(1, sizeof *h + active.size);
    if (!h || digamma_state_write(h + 1, active.size)) {
        free(h);
        return fail("Could not capture the game state");
    }
    h->id = active.id;
    h->slot = (uint32_t)slot;
    h->bytes = (uint32_t)active.size;
    h->written = time(NULL);
    thumbnail(h->rgba, digamma_pixels());
    digest(NULL, h + 1, active.size, h->payload_hash);
    header_digest(h, h->header_hash);
    int result = digamma_replace_save(path, (const uint8_t *)h, sizeof *h + active.size);
    free(h);
    if (result) return fail("Could not write the save state");
    if (!slot) {
        snprintf(path, sizeof path, "%s/recent.bin", active.directory);
        if (digamma_replace_save(path, (const uint8_t *)&active.id, sizeof active.id))
            return fail("Saved but could not update Quick Resume");
    }
    return 0;
}

static int read_slot(const struct session *s, int slot, void *data)
{
    char path[DIGAMMA_PATH_CAP];
    if (!slot_path(s, slot, path)) return 0;
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    struct header *h = &preview;
    uint8_t hash[HASH_BYTES];
    long length = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    int ok = length > 0 && !fseek(file, 0, SEEK_SET) && fread(h, 1, sizeof *h, file) == sizeof *h &&
             h->bytes && h->bytes <= MAX_BYTES && (!s->size || s->size == h->bytes) &&
             (size_t)length == sizeof *h + h->bytes && h->slot == (unsigned)slot &&
             !memcmp(&s->id, &h->id, sizeof h->id);
    if (ok) {
        header_digest(h, hash);
        ok = !memcmp(hash, h->header_hash, HASH_BYTES);
    }
    if (ok && data) {
        ok = fread(data, 1, h->bytes, file) == h->bytes && fgetc(file) == EOF &&
             digest(NULL, data, h->bytes, hash) && !memcmp(hash, h->payload_hash, HASH_BYTES);
    }
    ok = ok && !ferror(file);
    fclose(file);
    return ok;
}

int ps5_state_exists(int slot) { return active.size && read_slot(&active, slot, NULL); }

int ps5_state_preview(int slot, uint8_t *rgba, char *time_text, size_t capacity)
{
    if ((time_text && capacity < 17) || !ps5_state_exists(slot)) return -1;
    if (time_text) {
        time_t timestamp = (time_t)preview.written;
        struct tm *t = localtime(&timestamp);
        if (!t) return -1;
        snprintf(time_text, capacity, "%04d-%02d-%02d %02d:%02d", t->tm_year + 1900, t->tm_mon + 1,
                 t->tm_mday, t->tm_hour, t->tm_min);
    }
    if (rgba) memcpy(rgba, preview.rgba, sizeof preview.rgba);
    return 0;
}

int ps5_state_recent(const char *root, char *key, size_t capacity)
{
    struct session recent = {0};
    if (!key || !capacity) return -1;
    key[0] = 0;
    if (!directory(&recent, root, 0)) return -1;
    char path[DIGAMMA_PATH_CAP];
    snprintf(path, sizeof path, "%s/recent.bin", recent.directory);
    struct identity *id = &recent.id;
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    int ok = fread(id, 1, sizeof *id, file) == sizeof *id && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!ok || memcmp(id->format, format, sizeof format) || id->key[DIGAMMA_ROM_KEY_MAX] ||
        !valid_key(id->key) || strlen(id->key) >= capacity) return -1;
    make_prefix(&recent);
    if (!read_slot(&recent, 0, NULL)) return -1;
    strcpy(key, id->key);
    return 0;
}

int ps5_state_load(int slot)
{
    error = "";
    if (!active.size || (unsigned)slot > 3) return fail("Save slot unavailable");
    void *data = malloc(active.size);
    if (!data) return fail("Not enough memory to load state");
    if (!read_slot(&active, slot, data)) {
        free(data);
        return fail("State missing, damaged or incompatible");
    }
    /* A core can reject a snapshot after it has already changed its memory. */
    void *backup = malloc(active.size);
    int result = 0;
    if (!backup || digamma_state_write(backup, active.size))
        result = fail("Cannot back up current game");
    else if (digamma_save()) result = fail("Cannot save current battery data");
    else if (digamma_state_read(data, active.size)) {
        result = fail(digamma_state_read(backup, active.size) ? "Restore failed. Restart cartridge"
                                                             : "The core rejected this state");
    }
    free(backup);
    free(data);
    return result;
}
