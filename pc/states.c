/* Persistent Windows save states. SPDX-License-Identifier: GPL-3.0-or-later */
#define _WIN32_WINNT 0x0a00
#include "states.h"
#include "retro.h"

#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_BYTES = 32 * 1024 * 1024, HASH_BYTES = 32 };

/* Windows x64 format. The last-game index contains only this identity.
 * No folder or file path supplied by a state file is ever opened. */
struct identity {
    char format[8];
    char key[DIGAMMA_ROM_KEY_MAX + 1], core[128];
    uint32_t retro;
    uint8_t rom_hash[HASH_BYTES];
};

/* Independent header and payload hashes let the picker read just the
 * thumbnail. Always verify the entire payload before calling a core. */
struct header {
    uint8_t header_hash[HASH_BYTES], payload_hash[HASH_BYTES];
    struct identity id;
    uint32_t slot, bytes;
    FILETIME written;
    uint8_t rgba[PC_STATE_WIDTH * PC_STATE_HEIGHT * 4];
};

struct session {
    struct identity id;
    char directory[DIGAMMA_PATH_CAP], prefix[DIGAMMA_PATH_CAP];
    size_t size;
};
static struct session active;
static const char *error = "";

const char *pc_state_error(void) { return error; }
static int fail(const char *message)
{
    error = message;
    return -1;
}

static int digest(const void *data, size_t size, uint8_t hash[HASH_BYTES])
{
    return BCryptHash(BCRYPT_SHA256_ALG_HANDLE, NULL, 0, (PUCHAR)data,
                      (ULONG)size, hash, HASH_BYTES) == 0;
}

static int cartridge_hash(const char *path, uint8_t hash[HASH_BYTES])
{
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    BCRYPT_HASH_HANDLE h = NULL;
    int ok = !BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, NULL, 0, NULL, 0, 0);
    uint8_t block[65536];
    size_t total = 0, n;
    while (ok && (n = fread(block, 1, sizeof block, file))) {
        total += n;
        ok = total <= MAX_BYTES && !BCryptHashData(h, block, (ULONG)n, 0);
    }
    ok = ok && total && !ferror(file) && !BCryptFinishHash(h, hash, HASH_BYTES, 0);
    if (h) BCryptDestroyHash(h);
    fclose(file);
    return ok;
}

static int valid_key(const char *key)
{
    char path[DIGAMMA_PATH_CAP];
    if (!key || strpbrk(key, ":*?\"<>|") || digamma_rom_path(path, "roms", key, "")) return 0;
    for (const unsigned char *p = (const unsigned char *)key; *p; ++p)
        if (*p < ' ') return 0;
    return 1;
}

static int directory(struct session *s, const char *root)
{
    if (!root || !*root) return 0;
    int n = snprintf(s->directory, sizeof s->directory, "%s\\states", root);
    return n > 0 && n < DIGAMMA_PATH_CAP - 80;
}

static int make_prefix(struct session *s)
{
    uint8_t hash[HASH_BYTES];
    if (!digest(&s->id, sizeof s->id, hash)) return 0;
    /* Short paths even for a 255-byte cartridge name. A collision must
     * additionally pass the full identity check on every read. */
    char name[33];
    for (unsigned i = 0; i < 16; ++i) snprintf(name + 2 * i, 3, "%02x", hash[i]);
    int n = snprintf(s->prefix, sizeof s->prefix, "%s\\%s-%s", s->directory,
                     name, s->id.retro ? "retro" : "builtin");
    return n > 0 && n < DIGAMMA_PATH_CAP - 16;
}

void pc_state_close(void) { memset(&active, 0, sizeof active); }
int pc_state_available(void) { return active.size != 0; }

int pc_state_open(const char *root, const char *key, const char *rom_path, int retro)
{
    pc_state_close();
    error = "";
    if (!directory(&active, root) || !valid_key(key) || !rom_path || !*rom_path)
        return fail("Invalid save state path.");
    size_t size = retro ? pc_retro_state_size() : digamma_state_size();
    if (!size || size > MAX_BYTES) return fail("Save states unavailable for this core.");
    /* Bump the native ABI on changes to the built-in cores' state layouts. */
    const char *core = retro ? pc_retro_state_id() : "Digamma native state ABI 1";
    if (!*core || strlen(core) >= sizeof active.id.core) return fail("Unknown core version.");
    strcpy(active.id.format, "DGST001");
    strcpy(active.id.key, key);
    strcpy(active.id.core, core);
    active.id.retro = !!retro;
    if (!cartridge_hash(rom_path, active.id.rom_hash) || !make_prefix(&active))
        return fail("Could not identify the cartridge.");
    if (!CreateDirectoryA(active.directory, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return fail("Cannot create the states folder.");
    DWORD attrs = GetFileAttributesA(active.directory);
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) ||
        (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return fail("Check the states folder.");
    active.size = size;
    return 0;
}

static int slot_path(const struct session *s, int slot, char path[DIGAMMA_PATH_CAP])
{
    if ((unsigned)slot > 3 || !s->prefix[0]) return 0;
    int n = snprintf(path, DIGAMMA_PATH_CAP, "%s-%d.dgs", s->prefix, slot);
    return n > 0 && n < DIGAMMA_PATH_CAP;
}

/* Keep the old slot until a complete replacement has reached disk. Each
 * writer owns its temporary file exclusively, in the destination directory. */
static int replace(const char *path, const void *header, DWORD bytes,
                   const void *payload, DWORD size)
{
    char temp[DIGAMMA_PATH_CAP + 40];
    static unsigned serial;
    HANDLE file = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 16; ++i) {
        snprintf(temp, sizeof temp, "%s.%lx.%x.tmp", path, GetCurrentProcessId(), ++serial);
        file = CreateFileA(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS) return 0;
    }
    if (file == INVALID_HANDLE_VALUE) return 0;
    DWORD n;
    int ok = WriteFile(file, header, bytes, &n, NULL) && n == bytes &&
             (!size || (WriteFile(file, payload, size, &n, NULL) && n == size)) &&
             FlushFileBuffers(file);
    if (!CloseHandle(file)) ok = 0;
    if (ok && MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 1;
    DeleteFileA(temp);
    return 0;
}

static void thumbnail(uint8_t *rgba, struct digamma_video v)
{
    for (size_t i = 0; i < PC_STATE_WIDTH * PC_STATE_HEIGHT; ++i) rgba[4 * i + 3] = 255;
    if (!v.rgba || !v.width || !v.height || v.pitch < v.width * 4) return;
    unsigned w = PC_STATE_WIDTH, h = PC_STATE_HEIGHT;
    if (v.width * h > v.height * w) h = (v.height * w + v.width / 2) / v.width;
    else w = (v.width * h + v.height / 2) / v.height;
    unsigned left = (PC_STATE_WIDTH - w) / 2, top = (PC_STATE_HEIGHT - h) / 2;
    for (unsigned y = 0; y < h; ++y) {
        const uint8_t *row = v.rgba + ((2 * y + 1) * v.height / (2 * h)) * v.pitch;
        uint8_t *out = rgba + ((top + y) * PC_STATE_WIDTH + left) * 4;
        for (unsigned x = 0; x < w; ++x)
            memcpy(out + 4 * x, row + 4 * ((2 * x + 1) * v.width / (2 * w)), 3);
    }
}

static int capture(void *buffer)
{
    return active.id.retro ? pc_retro_state_write(buffer, active.size)
                           : digamma_state_write(buffer, active.size);
}

static int restore(const void *buffer)
{
    return active.id.retro ? pc_retro_state_read(buffer, active.size)
                           : digamma_state_read(buffer, active.size);
}

static int header_digest(const struct header *h, uint8_t hash[HASH_BYTES])
{
    return digest((const uint8_t *)h + HASH_BYTES, sizeof *h - HASH_BYTES, hash);
}

int pc_state_save(int slot)
{
    error = "";
    char path[DIGAMMA_PATH_CAP];
    if (!active.size || !slot_path(&active, slot, path)) return fail("Save slot unavailable.");
    void *data = calloc(1, active.size);
    if (!data || capture(data)) {
        free(data);
        return fail("Could not capture the game state.");
    }
    struct header h = {.id = active.id, .slot = slot, .bytes = (uint32_t)active.size};
    GetSystemTimeAsFileTime(&h.written);
    thumbnail(h.rgba, active.id.retro ? pc_retro_pixels() : digamma_pixels());
    int ok = digest(data, active.size, h.payload_hash) && header_digest(&h, h.header_hash) &&
             replace(path, &h, sizeof h, data, h.bytes);
    free(data);
    if (!ok) return fail("Could not write the save state.");
    if (!slot) {
        snprintf(path, sizeof path, "%s\\recent.bin", active.directory);
        if (!replace(path, &h.id, sizeof h.id, NULL, 0))
            return fail("State saved. Could not update Resume.");
    }
    return 0;
}

static int read_slot(const struct session *s, int slot, struct header *h, void *data)
{
    char path[DIGAMMA_PATH_CAP];
    if (!slot_path(s, slot, path)) return 0;
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    uint8_t hash[HASH_BYTES];
    long length = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    int ok = length > 0 && !fseek(file, 0, SEEK_SET) && fread(h, 1, sizeof *h, file) == sizeof *h &&
             h->bytes && h->bytes <= MAX_BYTES && (!s->size || s->size == h->bytes) &&
             (size_t)length == sizeof *h + h->bytes && h->slot == (unsigned)slot &&
             !memcmp(&s->id, &h->id, sizeof h->id) &&
             header_digest(h, hash) && !memcmp(hash, h->header_hash, HASH_BYTES);
    if (ok && data) {
        ok = fread(data, 1, h->bytes, file) == h->bytes && fgetc(file) == EOF &&
             digest(data, h->bytes, hash) && !memcmp(hash, h->payload_hash, HASH_BYTES);
    }
    ok = ok && !ferror(file);
    fclose(file);
    return ok;
}

int pc_state_exists(int slot)
{
    struct header h;
    return active.size && read_slot(&active, slot, &h, NULL);
}

int pc_state_preview(int slot, uint8_t *rgba, char *time_text, size_t capacity)
{
    struct header h;
    SYSTEMTIME utc, local;
    if (!active.size || !rgba || !time_text || capacity < 17 ||
        !read_slot(&active, slot, &h, NULL) || !FileTimeToSystemTime(&h.written, &utc) ||
        !SystemTimeToTzSpecificLocalTime(NULL, &utc, &local)) return -1;
    snprintf(time_text, capacity, "%04u-%02u-%02u %02u:%02u", local.wYear, local.wMonth,
             local.wDay, local.wHour, local.wMinute);
    memcpy(rgba, h.rgba, sizeof h.rgba);
    return 0;
}

int pc_state_recent(const char *root, char *key, size_t capacity, int *retro)
{
    struct session recent = {0};
    if (!key || !capacity || !retro || !directory(&recent, root)) return -1;
    key[0] = 0;
    *retro = 0;
    char path[DIGAMMA_PATH_CAP];
    snprintf(path, sizeof path, "%s\\recent.bin", recent.directory);
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    struct identity *id = &recent.id;
    int ok = fread(id, 1, sizeof *id, file) == sizeof *id && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    struct header h;
    if (!ok || memcmp(id->format, "DGST001", sizeof id->format) || id->retro > 1 ||
        id->key[DIGAMMA_ROM_KEY_MAX] || !valid_key(id->key) || strlen(id->key) >= capacity ||
        !make_prefix(&recent) || !read_slot(&recent, 0, &h, NULL)) return -1;
    strcpy(key, id->key);
    *retro = id->retro;
    return 0;
}

int pc_state_load(int slot)
{
    error = "";
    if (!active.size || (unsigned)slot > 3) return fail("Save slot unavailable.");
    struct header h;
    void *data = malloc(active.size);
    if (!data) return fail("Not enough memory for a save state.");
    if (!read_slot(&active, slot, &h, data)) {
        free(data);
        return fail("State missing, damaged or incompatible.");
    }
    /* Keep a separate, aligned rollback buffer and flush battery data before
     * allowing a core to change anything. A failed read can be destructive. */
    void *backup = calloc(1, active.size);
    int result = 0;
    if (!backup || capture(backup)) result = fail("Could not back up the current game.");
    else if (active.id.retro ? pc_retro_save() : digamma_save())
        result = fail("Cannot save current battery data.");
    else if (restore(data))
        result = fail(restore(backup) ? "Load and rollback failed. Restart the game."
                                      : "The core rejected this save state.");
    free(backup);
    free(data);
    return result;
}
