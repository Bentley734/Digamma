#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "app_gen.h"
#include "phone.h"
#include "frame.h"
#include "emulation.h"
#include "rom_library.h"
#include "save_file.h"
#include "video_timing.h"

#define ROWS 5
#define SYSTEMS_PAGE 0
#define PLAY_PAGE 1
#define FIRST_SECTION_PAGE 2
#define IDLE_SECONDS 30.0
#define SAVE_SECONDS 5.0

static struct digamma_rom_library library;
static char rom_directory[DIGAMMA_PATH_CAP], save_directory[DIGAMMA_PATH_CAP];
static char selected[DIGAMMA_ROM_KEY_MAX + 1], loaded[DIGAMMA_ROM_KEY_MAX + 1];
static char status[160];
static size_t offset, section_count;
static size_t section_rows[DIGAMMA_ROM_LIMIT];
static enum digamma_section section = DIGAMMA_SECTION_COUNT;
static uint16_t pending_buttons;
static uint8_t frame[DIGAMMA_FRAME_BYTES];
static enum digamma_system system_playing;
static enum digamma_theme theme;
static unsigned native_output, frames_since_video;
static double elapsed, last_tick, last_input, next_picture, next_save;
static double next_frame, frame_report;
static unsigned frames_stepped, frames_sampled, frame_resyncs;
static int page, idle, waiting_pad, first_picture;

static void publish_video_options(void)
{
    phone_int(2, native_output * DIGAMMA_THEME_COUNT * 2 + theme * 2 +
                 (page == PLAY_PAGE && first_picture));
}

static int preference_path(char path[DIGAMMA_PATH_CAP], const char *name)
{
    int size = snprintf(path, DIGAMMA_PATH_CAP, "%s/%s", phone_dir(), name);
    return size < 0 || size >= DIGAMMA_PATH_CAP ? -1 : 0;
}

static uint8_t read_preference(const char *name, unsigned count)
{
    char path[DIGAMMA_PATH_CAP];
    uint8_t value = '0';
    if (preference_path(path, name) || digamma_read_save(path, &value, 1) != GB_CORE_LOAD_OK ||
        value < '0' || (unsigned)(value - '0') >= count) return 0;
    return value - '0';
}

static void display_name(char *out, size_t size, const char *name)
{
    size_t used = 0;
    while (*name && used + 1 < size) {
        unsigned char c = (unsigned char)*name++;
        if (c == '~' || c < 32 || c == 127) continue;
        out[used++] = (char)c;
    }
    out[used] = '\0';
}

static void index_section(void)
{
    section_count = 0;
    int found = 0;
    for (size_t i = 0; i < library.count; i++) {
        if (digamma_rom_section(library.names[i]) != section) continue;
        section_rows[section_count++] = i;
        if (!strcmp(selected, library.names[i])) found = 1;
    }
    if (!found) selected[0] = '\0';
    if (offset >= section_count) offset = 0;
}

static void refresh_library(void)
{
    if (digamma_rom_scan(&library, rom_directory)) {
        snprintf(status, sizeof status, "Cartridge folder unavailable");
        memset(&library, 0, sizeof library);
    } else {
        status[0] = '\0';
    }
    offset = 0;
    index_section();
}

static void show_systems(void)
{
    size_t counts[DIGAMMA_SECTION_COUNT];
    memcpy(counts, library.omitted_by_section, sizeof counts);
    for (size_t i = 0; i < library.count; i++) {
        enum digamma_section group = digamma_rom_section(library.names[i]);
        if (group < DIGAMMA_SECTION_COUNT) counts[group]++;
    }
    for (int i = 0; i < DIGAMMA_SECTION_COUNT; i++) {
        char count[32];
        snprintf(count, sizeof count, "%zu", counts[i]);
        phone_text(i, count);
    }
    if (status[0]) phone_text(5, status);
    phone_int(0, status[0] != '\0');
    phone_int(1, 0);
    publish_video_options();
}

static void show_library(void)
{
    unsigned count = 0;
    for (unsigned row = 0; row < ROWS; row++) {
        char text[DIGAMMA_ROM_NAME_MAX + 12] = " ";
        if (offset + row < section_count) {
            const char *name = library.names[section_rows[offset + row]];
            int selection = !strcmp(name, selected);
            if (selection) memcpy(text, "> ", 2);
            display_name(text + (selection ? 2 : 0), sizeof text - (selection ? 2 : 0), digamma_rom_basename(name));
            count++;
        }
        phone_text((int)row, text);
    }
    phone_int(0, (int32_t)count);
    phone_int(1, selected[0] != '\0');
    phone_int(2, section);

    if (status[0]) {
        phone_text(5, status);
    } else if (!section_count && library.omitted_by_section[section]) {
        phone_text(5, "Library limit reached before this system could be indexed.");
    } else if (!section_count) {
        char empty_label[100];
        snprintf(empty_label, sizeof empty_label, "Add cartridges to roms/%s/, then choose Refresh.",
                 digamma_section_folder(section));
        phone_text(5, empty_label);
    } else {
        char count_label[100];
        snprintf(count_label, sizeof count_label, "%zu–%zu of %zu%s", offset + 1, offset + count,
                 section_count, library.omitted_by_section[section] ? " indexed. Library limit reached." : "");
        phone_text(5, count_label);
    }
}

static void close_cartridge(void)
{
    digamma_save();
    digamma_close();
}

static void show_controls(void)
{
    const char *face = "D-pad  Move   ·   Cross  A   ·   Square  B";
    const char *other = "L1  Select   ·   R1  Start   ·   Circle  Back";
    if (system_playing == DIGAMMA_GBA)
        other = "L2/R2  L/R   ·   L1  Select   ·   R1  Start\nCircle  Back";
    else if (system_playing == DIGAMMA_SNES) {
        face = "D-pad  Move   ·   Cross/Square  A/B\nTriangle/L3  X/Y   ·   L2/R2  L/R";
    } else if (system_playing == DIGAMMA_GENESIS) {
        face = "D-pad  Move   ·   Cross/Square/Triangle  A/B/C\nL2/R2/L3  X/Y/Z";
        other = "L1  Mode   ·   R1  Start   ·   Circle  Back";
    }
    phone_text(3, face);
    phone_text(4, other);
    phone_text(5, theme != DIGAMMA_THEME_PLAIN && first_picture ? " " : "Controller ready");
}

static int open_cartridge(void)
{
    if (!selected[0]) return GB_CORE_LOAD_ARGS;
    system_playing = digamma_rom_system(selected);
    if (strcmp(loaded, selected)) {
        char rom[DIGAMMA_PATH_CAP], battery[DIGAMMA_PATH_CAP];
        if (digamma_rom_path(rom, rom_directory, selected, "") ||
            digamma_rom_path(battery, save_directory, digamma_rom_basename(selected), ".sav"))
            return GB_CORE_LOAD_ARGS;
        loaded[0] = '\0';
        int status = digamma_load(system_playing, rom, battery);
        if (status != GB_CORE_LOAD_OK) return status;
        strcpy(loaded, selected);
    }
    pending_buttons = 0;
    idle = waiting_pad = first_picture = 0;
    frames_since_video = 0;
    digamma_theme_begin(theme, frame);
    elapsed = next_picture = 0;
    next_frame = frame_report = 0;
    frames_stepped = frames_sampled = frame_resyncs = 0;
    last_input = last_tick = phone_now();
    next_save = last_tick + SAVE_SECONDS;
    return GB_CORE_LOAD_OK;
}

void app_init(void)
{
    snprintf(rom_directory, sizeof rom_directory, "%s/roms", phone_dir());
    snprintf(save_directory, sizeof save_directory, "%s/saves", phone_dir());
    theme = read_preference("theme", DIGAMMA_THEME_COUNT);
    native_output = read_preference("output", 2);
#ifdef _WIN32
    _mkdir(rom_directory);
    _mkdir(save_directory);
#else
    mkdir(rom_directory, 0777);
    mkdir(save_directory, 0777);
#endif
    digamma_rom_create_folders(rom_directory);
    atexit(close_cartridge);
    refresh_library();
    show_systems();
}

void app_tick(double now)
{
    if (page != PLAY_PAGE || !loaded[0] || strcmp(loaded, selected)) return;
    uint16_t held, pressed;
    if (!phone_pad_state_extended(&held, &pressed)) {
        if (!waiting_pad) {
            waiting_pad = 1;
            pending_buttons = 0;
            elapsed = 0;
            next_frame = frame_report = 0;
            frames_stepped = frames_sampled = frame_resyncs = 0;
            if (digamma_save()) phone_log("Battery save failed");
            phone_text(5, "Waiting for controller input. Use FruitBasket-compat10.");
        }
        return;
    }
    if (waiting_pad) {
        waiting_pad = 0;
        last_input = last_tick = now;
        if (!idle) show_controls();
    }
    if (system_playing != DIGAMMA_GB && system_playing != DIGAMMA_NES && !phone_pad_extended()) {
        phone_text(5, "Load FruitBasket-compat10 for this system's controls.");
        return;
    }
    const int native_deadline = phone_video_deadline();
    if (held || pressed || (idle && native_deadline)) {
        last_input = now;
        if (idle) {
            idle = 0;
            last_tick = now;
            show_controls();
        }
    }
    if (!native_deadline && now - last_input > IDLE_SECONDS) {
        if (!idle) {
            idle = 1;
            pending_buttons = 0;
            if (digamma_save()) phone_log("Battery save failed");
            phone_text(5, "Paused. Press a controller button to resume.");
        }
        return;
    }
    if (idle) return;

    pending_buttons |= pressed;
    double dt = now - last_tick;
    last_tick = now;
    const double frame_seconds = digamma_frame_seconds();
    unsigned steps = 0;
    if (native_deadline) {
        if (!next_frame) next_frame = now + frame_seconds;
        if (!frame_report) frame_report = now;
        steps = fb_native_steps(now, &next_frame, frame_seconds, &frame_resyncs);
        frames_stepped += steps;
    } else {
        next_frame = 0;
        if (dt > 0) elapsed += dt < 0.25 ? dt : 0.25;
        while (elapsed >= frame_seconds) {
            steps++;
            elapsed -= frame_seconds;
        }
    }
    for (unsigned i = 0; i < steps; i++) {
        digamma_frame(held | pending_buttons);
        pending_buttons = 0;
    }
    frames_since_video += steps;
    const int sample_native = steps && (native_output || !first_picture || frames_since_video >= 2);
    if (phone_video_native() ? sample_native : fb_frame_due(now, &next_picture, phone_video_interval())) {
        struct digamma_video video = digamma_pixels();
        int encoded = theme == DIGAMMA_THEME_PLAIN ? digamma_encode_video(video, system_playing, frame) :
                                                      digamma_encode_themed_video(video, system_playing, frame);
        if (!encoded) {
            if (phone_picture(PIC_DISPLAY, frame, sizeof frame))
                phone_text(5, "Video update failed");
            else {
                frames_since_video = 0;
                frames_sampled += native_deadline;
                if (!first_picture) {
                    first_picture = 1;
                    publish_video_options();
                    if (theme != DIGAMMA_THEME_PLAIN) phone_text(5, " ");
                    phone_log("Cartridge rendered; submitted the first frame to FruitBasket");
                }
            }
        }
    }
    if (now >= next_save) {
        if (digamma_save()) phone_text(5, "Could not write the cartridge save");
        next_save = now + SAVE_SECONDS;
    }
    if (native_deadline && now - frame_report >= 5) {
        phone_log("Native %.3f Hz: %u emulated frames, %u video samples in %.2f s, %u timeline resyncs",
                  1.0 / frame_seconds, frames_stepped, frames_sampled, now - frame_report, frame_resyncs);
        frame_report = now;
        frames_stepped = frames_sampled = frame_resyncs = 0;
    }
}

double app_native_deadline(void)
{
    return page == PLAY_PAGE && !waiting_pad && !idle && loaded[0] && !strcmp(loaded, selected) ? next_frame : 0;
}

void app_event(int ev)
{
    if (ev >= PHONE_EV_PAGE(0) && ev < PHONE_EV_PAGE(8)) {
        const int previous = page;
        int new_page = ev - PHONE_EV_PAGE(0);
        if (page == PLAY_PAGE && new_page != PLAY_PAGE) {
            pending_buttons = 0;
            if (digamma_save())
                snprintf(status, sizeof status, "Could not write the cartridge save");
            phone_picture(PIC_DISPLAY, NULL, 0);
        }
        page = new_page;
        first_picture = 0;
        if (page == SYSTEMS_PAGE) {
            show_systems();
        } else if (page == PLAY_PAGE) {
            publish_video_options();
            char name[sizeof selected];
            display_name(name, sizeof name, digamma_rom_basename(selected));
            phone_text(0, name);
            phone_text(3, " ");
            phone_text(4, " ");
            int status = open_cartridge();
            if (status != GB_CORE_LOAD_OK) {
                const char *message = digamma_load_message(system_playing, status);
                phone_log("Cartridge load failed: %s", message);
                phone_text(5, message);
            } else {
                phone_log("Cartridge loaded");
                show_controls();
            }
        } else if (page < FIRST_SECTION_PAGE + DIGAMMA_SECTION_COUNT) {
            // All section pages share one list. Circle from Play opens its common page
            // and keeps the filter, selection and scroll position from the cartridge.
            enum digamma_section chosen = page - FIRST_SECTION_PAGE;
            if ((previous != PLAY_PAGE || section == DIGAMMA_SECTION_COUNT) && section != chosen) {
                section = chosen;
                selected[0] = '\0';
                offset = 0;
                index_section();
            }
            show_library();
        }
        return;
    }

    if (page == PLAY_PAGE) return;
    if (ev == EV_DIGAMMA_REFRESH) {
        refresh_library();
        if (page == SYSTEMS_PAGE) show_systems();
        else show_library();
        return;
    }

    if (page == SYSTEMS_PAGE && (ev == EV_DIGAMMA_THEME || ev == EV_DIGAMMA_OUTPUT)) {
        const char *name;
        uint8_t value;
        if (ev == EV_DIGAMMA_THEME) {
            theme = (theme + 1) % DIGAMMA_THEME_COUNT;
            name = "theme";
            value = '0' + theme;
        } else {
            native_output = !native_output;
            name = "output";
            value = '0' + native_output;
        }
        char path[DIGAMMA_PATH_CAP];
        if (preference_path(path, name) || digamma_replace_save(path, &value, 1))
            snprintf(status, sizeof status, "Could not save the video preference");
        else
            status[0] = '\0';
        show_systems();
        return;
    }
    if (page == SYSTEMS_PAGE) return;

    static const int carts[ROWS] = { EV_DIGAMMA_CART0, EV_DIGAMMA_CART1, EV_DIGAMMA_CART2, EV_DIGAMMA_CART3, EV_DIGAMMA_CART4 };
    for (size_t i = 0; i < ROWS && offset + i < section_count; i++) {
        if (ev == carts[i]) {
            strcpy(selected, library.names[section_rows[offset + i]]);
            status[0] = '\0';
            show_library();
            return;
        }
    }
    if (ev == EV_DIGAMMA_PREV && offset) offset -= ROWS;
    else if (ev == EV_DIGAMMA_NEXT && offset + ROWS < section_count) offset += ROWS;
    else return;
    show_library();
}
