/* Windows software-video libretro frontend. SPDX-License-Identifier: GPL-3.0-or-later */
#include "retro.h"
#include "digamma_controls.h"
#include "save_file.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reuse the ABI declarations shipped with Digamma's built-in NES core. */
#define RETRO_API
#include "cores/nes/upstream/src/drivers/libretro/libretro-common/include/libretro.h"

static const struct {
    const char *name, *file;
} cores[DIGAMMA_SECTION_COUNT] = {
    [DIGAMMA_SECTION_GB]      = {"SameBoy", "sameboy"},
    [DIGAMMA_SECTION_GBC]     = {"SameBoy", "sameboy"},
    [DIGAMMA_SECTION_GBA]     = {"mGBA", "mgba"},
    [DIGAMMA_SECTION_NES]     = {"Mesen", "mesen"},
    [DIGAMMA_SECTION_SNES]    = {"bsnes", "bsnes"},
    [DIGAMMA_SECTION_GENESIS] = {"Genesis Plus GX", "genesis_plus_gx"},
};

const char *pc_retro_name(enum digamma_section section)
{
    return (unsigned)section < DIGAMMA_SECTION_COUNT ? cores[section].name : "";
}

#define CORE_FUNCTIONS(F) \
    F(api_version) F(init) F(deinit) F(get_system_info) F(get_system_av_info) \
    F(set_environment) F(set_video_refresh) F(set_audio_sample) F(set_audio_sample_batch) \
    F(set_input_poll) F(set_input_state) F(set_controller_port_device) \
    F(load_game) F(run) F(unload_game) F(get_memory_data) F(get_memory_size)
#define STATE_FUNCTIONS(F) F(serialize_size) F(serialize) F(unserialize)

enum { MAX_ROM = 32 * 1024 * 1024, MAX_SAVE = 2 * 1024 * 1024, MAX_OPTIONS = 256 };

struct memory {
    char path[DIGAMMA_PATH_CAP];
    size_t size;
    uint8_t *snapshot;
};

static struct {
    HMODULE module;
#define DECLARE(name) __typeof__(&retro_##name) name;
    CORE_FUNCTIONS(DECLARE)
    STATE_FUNCTIONS(DECLARE)
#undef DECLARE
    bool initialized, loaded, ran, restore_gba_ram;
    char state_id[128];
    size_t state_size;
    uint64_t serialization_quirks;
    struct retro_game_info game;
    enum digamma_section section;
    char system_dir[DIGAMMA_PATH_CAP], save_dir[DIGAMMA_PATH_CAP], rom_path[DIGAMMA_PATH_CAP];
    uint8_t *rom, *rgba;
    size_t capacity;
    enum retro_pixel_format format;
    struct digamma_video video;
    uint16_t pad;
    unsigned sample_rate;
    int32_t sum[2];
    unsigned accumulated;
    double interval;
    struct memory ram, rtc;
    struct { char key[128], value[128]; } options[MAX_OPTIONS];
    size_t option_count;
} core;
static digamma_audio_sink audio_sink;
static const char *error = "";

const char *pc_retro_error(void) { return error; }
struct digamma_video pc_retro_pixels(void) { return core.video; }
double pc_retro_frame_seconds(void) { return core.interval > 0 ? core.interval : 1.0 / 60; }
void pc_retro_set_audio(digamma_audio_sink sink)
{
    audio_sink = sink;
    core.accumulated = core.sum[0] = core.sum[1] = 0;
}

static bool timing(const struct retro_system_av_info *av)
{
    if (!(av->timing.fps >= 40 && av->timing.fps <= 70 &&
          av->timing.sample_rate >= 8000 &&
          (av->timing.sample_rate <= 192000 || av->timing.sample_rate == 2097152))) return false;
    core.accumulated = core.sum[0] = core.sum[1] = 0;
    core.interval = 1.0 / av->timing.fps;
    core.sample_rate = (unsigned)(av->timing.sample_rate + 0.5);
    return true;
}

/* All target cores support the original options API. Its first choice is
 * the default. The strings can expire as soon as set_environment returns. */
static void set_defaults(const struct retro_variable *v)
{
    core.option_count = 0;
    for (; v->key && core.option_count < MAX_OPTIONS; ++v) {
        const char *start = v->value ? strchr(v->value, ';') : NULL;
        if (!start) continue;
        while (*++start == ' ') {}
        size_t n = strcspn(start, "|");
        size_t i = core.option_count;
        if (!n || n >= sizeof core.options[i].value ||
            strlen(v->key) >= sizeof core.options[i].key) continue;
        strcpy(core.options[i].key, v->key);
        memcpy(core.options[i].value, start, n);
        core.options[i].value[n] = '\0';
        ++core.option_count;
    }
}

static void log_message(enum retro_log_level level, const char *fmt, ...)
{
    if (level < RETRO_LOG_ERROR) return;
    va_list args;
    va_start(args, fmt);
    char text[1024];
    vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    OutputDebugStringA(text);
}

static bool environment(unsigned command, void *data)
{
    if (command == RETRO_ENVIRONMENT_GET_INPUT_BITMASKS) return true;
    if (!data) return command == RETRO_ENVIRONMENT_GET_VARIABLE ||
                      command == RETRO_ENVIRONMENT_SET_VARIABLES;
    switch (command) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        enum retro_pixel_format format = *(enum retro_pixel_format *)data;
        if (format != RETRO_PIXEL_FORMAT_XRGB8888 && format != RETRO_PIXEL_FORMAT_RGB565 &&
            format != RETRO_PIXEL_FORMAT_0RGB1555) return false;
        core.format = format;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = core.system_dir; return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = core.save_dir; return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool *)data = true; return true;
    case RETRO_ENVIRONMENT_GET_LANGUAGE: *(unsigned *)data = RETRO_LANGUAGE_ENGLISH; return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)data)->log = log_message; return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)data = 0; return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES: set_defaults(data); return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)data = false; return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        v->value = NULL;
        for (size_t i = 0; v->key && i < core.option_count; ++i)
            if (!strcmp(v->key, core.options[i].key)) {
                v->value = core.options[i].value;
                break;
            }
        return true;
    }
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: return timing(data);
    case RETRO_ENVIRONMENT_SET_GEOMETRY: return true; /* refresh supplies actual dimensions */
    case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        core.serialization_quirks = *(uint64_t *)data;
        /* Use the standard, non-increasing buffer size contract. */
        *(uint64_t *)data &= ~RETRO_SERIALIZATION_QUIRK_FRONT_VARIABLE_SIZE;
        return true;
    default: return false;
    }
}

static void refresh(const void *pixels, unsigned width, unsigned height, size_t pitch)
{
    /* A null buffer repeats the previous frame. Never borrow core storage. */
    bool rgb32 = core.format == RETRO_PIXEL_FORMAT_XRGB8888;
    bool rgb565 = core.format == RETRO_PIXEL_FORMAT_RGB565;
    if (!pixels || pixels == RETRO_HW_FRAME_BUFFER_VALID || !width || !height ||
        width > 4096 || height > 4096 || pitch < width * (rgb32 ? 4 : 2)) return;
    size_t bytes = width * height * 4;
    if (bytes > core.capacity) {
        uint8_t *buffer = realloc(core.rgba, bytes);
        if (!buffer) return;
        core.rgba = buffer;
        core.capacity = bytes;
    }
    uint8_t *out = core.rgba;
    for (unsigned y = 0; y < height; ++y) {
        const uint8_t *row = (const uint8_t *)pixels + y * pitch;
        for (unsigned x = 0; x < width; ++x, out += 4) {
            if (rgb32) {
                out[0] = row[4 * x + 2];
                out[1] = row[4 * x + 1];
                out[2] = row[4 * x];
            } else {
                uint16_t v;
                memcpy(&v, row + 2 * x, sizeof v);
                out[0] = ((v >> (rgb565 ? 11 : 10)) & 31) * 255 / 31;
                out[1] = rgb565 ? ((v >> 5) & 63) * 255 / 63 : ((v >> 5) & 31) * 255 / 31;
                out[2] = (v & 31) * 255 / 31;
            }
            out[3] = 255;
        }
    }
    core.video = (struct digamma_video){core.rgba, width, height, width * 4};
}

static size_t batch(const int16_t *samples, size_t frames)
{
    if (!audio_sink || !core.sample_rate || !samples || !frames) return frames;
    if (core.sample_rate == 2097152) {
        /* SameBoy emits one sample per two clock cycles. Average small blocks
         * before feeding the regular resampler, including across callbacks. */
        int16_t reduced[512][2];
        size_t used = 0;
        for (size_t i = 0; i < frames; ++i) {
            core.sum[0] += samples[2 * i];
            core.sum[1] += samples[2 * i + 1];
            if (++core.accumulated != 32) continue;
            reduced[used][0] = core.sum[0] / 32;
            reduced[used][1] = core.sum[1] / 32;
            core.accumulated = core.sum[0] = core.sum[1] = 0;
            if (++used == 512) {
                audio_sink(reduced[0], used, 65536, 2);
                used = 0;
            }
        }
        if (used) audio_sink(reduced[0], used, 65536, 2);
    } else {
        audio_sink(samples, frames, core.sample_rate, 2);
    }
    return frames;
}

static void sample(int16_t left, int16_t right)
{
    const int16_t pair[2] = {left, right};
    batch(pair, 1);
}

static void poll(void) {}

static int restore_memory(const struct memory *memory, unsigned id);

static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port || index || (device & RETRO_DEVICE_MASK) != RETRO_DEVICE_JOYPAD) return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)core.pad;
    return id < 16 && (core.pad & (1u << id));
}

#define PAD(key) (1u << RETRO_DEVICE_ID_JOYPAD_##key)
void pc_retro_frame(uint16_t keys)
{
    if (!core.loaded) return;
    core.pad = 0;
    if (keys & DIGAMMA_UP)     core.pad |= PAD(UP);
    if (keys & DIGAMMA_DOWN)   core.pad |= PAD(DOWN);
    if (keys & DIGAMMA_LEFT)   core.pad |= PAD(LEFT);
    if (keys & DIGAMMA_RIGHT)  core.pad |= PAD(RIGHT);
    if (keys & DIGAMMA_START)  core.pad |= PAD(START);
    if (keys & DIGAMMA_SELECT) core.pad |= PAD(SELECT);
    if (core.section == DIGAMMA_SECTION_GENESIS) {
        /* Genesis Plus GX arranges A/B/C on RetroPad Y/B/A and X/Y/Z on L/X/R. */
        if (keys & DIGAMMA_A)           core.pad |= PAD(Y);
        if (keys & DIGAMMA_B)           core.pad |= PAD(B);
        if (keys & FB_DIGAMMA_TRIANGLE) core.pad |= PAD(A);
        if (keys & FB_DIGAMMA_L2)       core.pad |= PAD(L);
        if (keys & FB_DIGAMMA_R2)       core.pad |= PAD(X);
        if (keys & FB_DIGAMMA_L3)       core.pad |= PAD(R);
    } else {
        if (keys & DIGAMMA_A) core.pad |= PAD(A);
        if (keys & DIGAMMA_B) core.pad |= PAD(B);
        if (core.section == DIGAMMA_SECTION_SNES || core.section == DIGAMMA_SECTION_GBA) {
            if (keys & FB_DIGAMMA_L2) core.pad |= PAD(L);
            if (keys & FB_DIGAMMA_R2) core.pad |= PAD(R);
        }
        if (core.section == DIGAMMA_SECTION_SNES) {
            if (keys & FB_DIGAMMA_TRIANGLE) core.pad |= PAD(X);
            if (keys & FB_DIGAMMA_L3) core.pad |= PAD(Y);
        }
    }
    core.run();
    core.ran = true;
    /* mGBA defers copying serialized SRAM over the frontend's buffer
     * until its first frame after a load. Preserve the newer battery. */
    if (core.restore_gba_ram) {
        core.restore_gba_ram = false;
        restore_memory(&core.ram, RETRO_MEMORY_SAVE_RAM);
    }
}
#undef PAD

static int load_memory(struct memory *memory, unsigned id, const char *path, const char *suffix)
{
    if (!path) return 0;
    size_t size = core.get_memory_size(id);
    if (!size) return 0;
    int n = snprintf(memory->path, sizeof memory->path, "%s%s", path, suffix);
    if (n < 0 || n >= DIGAMMA_PATH_CAP || size > MAX_SAVE) return -1;
    uint8_t *data = core.get_memory_data(id);
    if (!data || !(memory->snapshot = malloc(size))) return -1;
    if (digamma_read_save(memory->path, data, size)) return -1;
    memory->size = size;
    memcpy(memory->snapshot, data, size);
    return 0;
}

static int save_memory(struct memory *memory, unsigned id)
{
    if (!memory->size) return 0;
    size_t size = core.get_memory_size(id);
    const uint8_t *data = core.get_memory_data(id);
    if (!data || size > memory->size) return -1;
    /* mGBA auto-detects save type and Genesis Plus GX trims trailing 0xff.
     * Preserve the initial load size on disk, reading only the active bytes. */
    uint8_t *padded = NULL;
    if (size < memory->size) {
        if (id != RETRO_MEMORY_SAVE_RAM || (core.section != DIGAMMA_SECTION_GBA &&
            core.section != DIGAMMA_SECTION_GENESIS)) return -1;
        padded = malloc(memory->size);
        if (!padded) return -1;
        memcpy(padded, data, size);
        memset(padded + size, 0xff, memory->size - size);
        data = padded;
    }
    int result = 0;
    if (memcmp(memory->snapshot, data, memory->size)) {
        result = digamma_replace_save(memory->path, data, memory->size);
        if (!result) memcpy(memory->snapshot, data, memory->size);
    }
    free(padded);
    return result;
}

int pc_retro_save(void)
{
    if (!core.loaded) return 0;
    int ram = save_memory(&core.ram, RETRO_MEMORY_SAVE_RAM);
    int rtc = save_memory(&core.rtc, RETRO_MEMORY_RTC);
    return ram || rtc ? -1 : 0;
}

const char *pc_retro_state_id(void) { return core.state_id; }

size_t pc_retro_state_size(void)
{
    if (!core.loaded || !core.state_id[0] || !core.serialize_size ||
        !core.serialize || !core.unserialize ||
        (core.serialization_quirks & RETRO_SERIALIZATION_QUIRK_SINGLE_SESSION)) return 0;
    /* mGBA shrinks its state after identifying the game's save type. Preserve
     * the original capacity so that a cold restart accepts the same size. */
    if (!core.state_size) core.state_size = core.serialize_size();
    return core.state_size <= MAX_ROM ? core.state_size : 0;
}

static void silent_frame(void)
{
    digamma_audio_sink sink = audio_sink;
    pc_retro_set_audio(NULL);
    pc_retro_frame(0);
    pc_retro_set_audio(sink);
}

int pc_retro_state_write(void *data, size_t size)
{
    if (!size || !data || size != pc_retro_state_size()) return -1;
    if (core.serialize(data, size)) return 0;
    /* A newly loaded SameBoy cartridge needs one frame before it can supply
     * a rollback copy. Keep this initialization frame silent. */
    if (core.ran || (core.section != DIGAMMA_SECTION_GB && core.section != DIGAMMA_SECTION_GBC))
        return -1;
    silent_frame();
    return core.serialize(data, size) ? 0 : -1;
}

static int restore_memory(const struct memory *memory, unsigned id)
{
    if (!memory->size) return 0;
    size_t size = core.get_memory_size(id);
    void *data = core.get_memory_data(id);
    if (!data || size > memory->size) return -1;
    memcpy(data, memory->snapshot, size);
    return 0;
}

int pc_retro_state_read(const void *data, size_t size)
{
    if (!size || !data || size != pc_retro_state_size()) return -1;
    /* SameBoy remembers the previous frame's physical keys across a load.
     * Release them before restoring, so a held button cannot leak through. */
    if (core.pad && (core.section == DIGAMMA_SECTION_GB || core.section == DIGAMMA_SECTION_GBC))
        silent_frame();
    core.pad = 0;
    bool ok = core.unserialize(data, size);
    /* A core can move its save memory, or even restore it from the state.
     * Re-query the pointers and keep the last flushed battery and clock. */
    int ram = restore_memory(&core.ram, RETRO_MEMORY_SAVE_RAM);
    int rtc = restore_memory(&core.rtc, RETRO_MEMORY_RTC);
    core.restore_gba_ram = ok && core.section == DIGAMMA_SECTION_GBA && core.ram.size;
    core.accumulated = core.sum[0] = core.sum[1] = 0;
    core.ran = true;
    return ok && !ram && !rtc ? 0 : -1;
}

int pc_retro_suspend(void)
{
    if (pc_retro_save()) return -1;
    if (!core.loaded || !core.ran || core.section != DIGAMMA_SECTION_SNES || core.ram.size)
        return 0;

    /* bsnes writes its own .srm on unload and exposes no save RAM. Keep the
     * live session in memory while the core flushes, then resume that state. */
    if (!core.serialize_size || !core.serialize || !core.unserialize) return -1;
    size_t size = core.serialize_size();
    if (!size || size > MAX_ROM || GetFileAttributesA(core.rom_path) == INVALID_FILE_ATTRIBUTES)
        return -1;
    void *state = malloc(size);
    if (!state) return -1;
    bool ok = core.serialize(state, size);
    if (ok) {
        core.unload_game();
        core.loaded = core.load_game(&core.game);
        ok = core.loaded && core.unserialize(state, size);
        core.ran = false;
    }
    free(state);
    return ok ? 0 : -1;
}

void pc_retro_close(void)
{
    if (core.loaded) core.unload_game();
    if (core.initialized) core.deinit();
    if (core.module) FreeLibrary(core.module);
    free(core.ram.snapshot);
    free(core.rtc.snapshot);
    free(core.rom);
    free(core.rgba);
    memset(&core, 0, sizeof core);
}

static int fail(const char *message)
{
    pc_retro_close();
    error = message;
    return 1;
}

static bool read_game(struct retro_game_info *game, bool full_path)
{
    FILE *file = fopen(game->path, "rb");
    if (!file) return false;
    long size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    bool ok = size > 0 && size <= MAX_ROM && fseek(file, 0, SEEK_SET) == 0;
    if (ok && !full_path) {
        core.rom = malloc((size_t)size);
        game->data = core.rom;
        game->size = (size_t)size;
        ok = core.rom && fread(core.rom, 1, game->size, file) == game->size;
    }
    fclose(file);
    return ok;
}

static bool absolute(const char *path, char out[DIGAMMA_PATH_CAP])
{
    DWORD n = path && *path ? GetFullPathNameA(path, DIGAMMA_PATH_CAP, out, NULL) : 0;
    return n && n < DIGAMMA_PATH_CAP;
}

int pc_retro_load(const char *data_dir, const char *rom_path, const char *save_path,
                  enum digamma_section section)
{
    if (pc_retro_save()) {
        error = "Could not save the previous cartridge";
        return 1;
    }
    pc_retro_close();
    error = "";
    char dir[DIGAMMA_PATH_CAP], dll[DIGAMMA_PATH_CAP];
    if ((unsigned)section >= DIGAMMA_SECTION_COUNT || !absolute(data_dir, dir) ||
        !absolute(rom_path, core.rom_path) || (save_path && (!*save_path || !strcmp(rom_path, save_path))))
        return fail("Invalid cartridge or directory");
    int n = snprintf(dll, sizeof dll, "%s\\cores\\%s_libretro.dll", dir, cores[section].file);
    if (n < 0 || n >= DIGAMMA_PATH_CAP) return fail("Core path is too long");
    snprintf(core.system_dir, sizeof core.system_dir, "%s\\system", dir);
    snprintf(core.save_dir, sizeof core.save_dir, "%s\\saves", dir);
    core.section = section;
    if (GetFileAttributesA(dll) == INVALID_FILE_ATTRIBUTES) {
        DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) return -1;
        return fail("Cannot access core DLL");
    }
    core.module = LoadLibraryExA(dll, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!core.module) return fail("Unable to load the Windows x64 core or its dependencies");
#define RESOLVE(name) \
    core.name = (__typeof__(core.name))GetProcAddress(core.module, "retro_" #name); \
    if (!core.name) return fail("Missing core function retro_" #name);
    CORE_FUNCTIONS(RESOLVE)
#undef RESOLVE
#define RESOLVE_OPTIONAL(name) core.name = (__typeof__(core.name))GetProcAddress(core.module, "retro_" #name);
    STATE_FUNCTIONS(RESOLVE_OPTIONAL)
#undef RESOLVE_OPTIONAL
    if (core.api_version() != RETRO_API_VERSION) return fail("Unsupported libretro version");

    struct retro_system_info info = {0};
    core.get_system_info(&info);
    if (info.library_name && info.library_version) {
        int count = snprintf(core.state_id, sizeof core.state_id, "%s / %s / %s",
                             cores[section].file, info.library_name, info.library_version);
        if (count < 0 || (size_t)count >= sizeof core.state_id) core.state_id[0] = 0;
    }
    core.game.path = core.rom_path;
    if (!read_game(&core.game, info.need_fullpath)) return fail("Could not read cartridge (32 MiB maximum)");
    core.set_environment(environment);
    /* Mesen installs callbacks into objects created by retro_init. */
    core.init();
    core.initialized = true;
    core.set_video_refresh(refresh);
    core.set_audio_sample(sample);
    core.set_audio_sample_batch(batch);
    core.set_input_poll(poll);
    core.set_input_state(input);
    if (!core.load_game(&core.game)) return fail("Core rejected the cartridge");
    core.loaded = true;
    /* Genesis Plus GX defaults to a three-button pad for some cartridges. */
    core.set_controller_port_device(0, section == DIGAMMA_SECTION_GENESIS ?
        RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 1) : RETRO_DEVICE_JOYPAD);
    struct retro_system_av_info av = {0};
    core.get_system_av_info(&av);
    if (!timing(&av)) return fail("Unsupported core timing");
    if (load_memory(&core.ram, RETRO_MEMORY_SAVE_RAM, save_path, "") ||
        load_memory(&core.rtc, RETRO_MEMORY_RTC, save_path, ".rtc"))
        return fail("Cannot read save or its size does not match the core");
    pc_retro_state_size();
    return 0;
}
