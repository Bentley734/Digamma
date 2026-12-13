/* Digamma's phone application. SPDX-License-Identifier: GPL-3.0-or-later */
#include "app_gen.h"
#include "audio.h"
#include "controls_input.h"
#include "phone.h"
#include "presentation.h"
#include "proto.h"
#include "rom_library.h"
#include "save_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

enum { HOME, PLAY, FIRST_LIBRARY, SETTINGS = FIRST_LIBRARY + DIGAMMA_SECTION_COUNT, PAGE_COUNT, ROWS = 5 };
enum { HELP_SLOT = 6 };
enum preference { THEME, SCALE, VIDEO, BUTTONS, MUTE, SPEAKERS, SPEED, FAST_KEY, PREF_COUNT };
static const struct {
    int action;
    const char *file;
    unsigned choices;
} preferences[PREF_COUNT] = {
    [THEME] = {EV_DIGAMMA_THEME, "theme", DIGAMMA_THEME_COUNT},
    [SCALE] = {EV_DIGAMMA_SCALING, "scale", 2},
    [VIDEO] = {EV_DIGAMMA_OUTPUT, "output", 2},
    [BUTTONS] = {EV_DIGAMMA_BUTTONS, "buttons", 3},  /* 0 Standard, 1 Square/Triangle, 2 X/O swapped */
    [MUTE] = {EV_DIGAMMA_AUDIO, "mute", 2},           /* the Sound row: TV, Controller, Both or None */
    [SPEAKERS] = {-1, "sound", 3},                     /* 0 TV, 1 Controller, 2 Both */
    [SPEED] = {EV_DIGAMMA_SPEED, "fast-forward", 4},
    [FAST_KEY] = {EV_DIGAMMA_FAST_KEY, "fast-forward-key", 2},  /* 0 hold L3, 1 L3 turns it on / off */
};
static const int row_events[ROWS] = {
    EV_DIGAMMA_CART0, EV_DIGAMMA_CART1, EV_DIGAMMA_CART2, EV_DIGAMMA_CART3, EV_DIGAMMA_CART4,
};
static const char *const system_titles[DIGAMMA_SECTION_COUNT] = {
    "Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "Super Nintendo", "Sega Genesis",
};
static const unsigned speed_percent[4] = {150, 200, 300, 400};  /* while L3 is held */
static const char *const setting_labels[PREF_COUNT][4] = {
    [THEME] = {"Theme · Pocket Black", "Theme · Atomic Purple", "Theme · Plain"},
    [SCALE] = {"Scale · Integer", "Scale · Fit"},
    [VIDEO] = {"Video · 30 FPS", "Video · Native"},
    [BUTTONS] = {"Buttons · Standard", "Buttons · Square/Triangle", "Buttons · X/O swapped"},
    [SPEAKERS] = {"Sound · TV", "Sound · Controller", "Sound · Both"},
    [SPEED] = {"Fast forward · 150%", "Fast forward · 200%", "Fast forward · 300%", "Fast forward · 400%"},
    [FAST_KEY] = {"L3 · Hold to fast forward", "L3 · Toggle fast forward"},
};

struct shelf {
    size_t items[DIGAMMA_ROM_LIMIT], count, first;
    char selected[DIGAMMA_ROM_KEY_MAX + 1];
};
static struct {
    struct digamma_rom_library library;
    struct shelf shelves[DIGAMMA_SECTION_COUNT];
    enum digamma_section section;
    char rom_dir[DIGAMMA_PATH_CAP], save_dir[DIGAMMA_PATH_CAP];
    char loaded[DIGAMMA_ROM_KEY_MAX + 1], notice[160];
    unsigned settings[PREF_COUNT];
    enum digamma_output output;
    enum digamma_speakers speakers;
    int page;
} phone;

static struct {
    enum digamma_system system;
    struct digamma_l1_input help;
    double next_core, next_send, next_save, next_audio_log, video_credit;
    unsigned capture_steps, scale;
    uint16_t edges;
    int armed, running, audio_requested, picture_shown, skin_shown, suppress_start;
    int back;  /* the page L1 + R3 returns to (Circle is a game button here) */
    int fast;  /* L3 held: fast forward */
    const char *audio_status;
    uint8_t pixels[DIGAMMA_FRAME_BYTES];
} play = {.scale = 3};

static int make_path(char out[DIGAMMA_PATH_CAP], const char *root, const char *leaf)
{
    int len = snprintf(out, DIGAMMA_PATH_CAP, "%s/%s", root, leaf);
    return len >= 0 && len < DIGAMMA_PATH_CAP;
}

static void mkdir_if_needed(const char *path)
{
    if (!path[0]) return;
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0777);
#endif
}

static void set_notice(const char *message)
{
    snprintf(phone.notice, sizeof phone.notice, "%s", message);
    phone_text(5, message[0] ? phone.notice : " ");
    phone_int(4, message[0] != 0);
}

static void show_name(int field, const char *name, int selected)
{
    char title[DIGAMMA_ROM_NAME_MAX + 3];
    size_t len = 0;
    if (selected) {
        title[len++] = '>';
        title[len++] = ' ';
    }
    for (const unsigned char *ch = (const unsigned char *)digamma_rom_basename(name); *ch && len + 1 < sizeof title; ++ch) {
        if (*ch >= 32 && *ch != 127 && *ch != '~') title[len++] = (char)*ch;
    }
    title[len] = '\0';
    phone_text(field, len ? title : " ");
}

static void scan_roms(void)
{
    int error = !phone.rom_dir[0] || digamma_rom_scan(&phone.library, phone.rom_dir);
    if (error) phone.library = (struct digamma_rom_library){0};
    for (size_t j = 0; j < DIGAMMA_SECTION_COUNT; ++j) phone.shelves[j].count = 0;
    for (size_t i = 0; i < phone.library.count; ++i) {
        enum digamma_section section = digamma_rom_section(phone.library.names[i]);
        if (section < DIGAMMA_SECTION_COUNT) {
            struct shelf *shelf = &phone.shelves[section];
            shelf->items[shelf->count++] = i;
        }
    }
    for (size_t j = 0; j < DIGAMMA_SECTION_COUNT; ++j) {
        struct shelf *shelf = &phone.shelves[j];
        size_t index = 0;
        if (shelf->selected[0]) {
            for (; index < shelf->count; ++index)
                if (!strcmp(shelf->selected, phone.library.names[shelf->items[index]])) break;
            if (index == shelf->count) shelf->selected[0] = '\0';
        }
        if (shelf->first >= shelf->count) shelf->first = 0;
    }
    set_notice(error ? "Cartridge folder unavailable" : "");
}

static void update_layout(void)
{
    unsigned mode = 72 + 6 * phone.settings[VIDEO] + 2 * phone.settings[THEME] + play.picture_shown
                    + 12 * (play.scale - 2) + 36 * play.skin_shown + 72 * phone.settings[SCALE];
    phone_int(2, (int32_t)mode);
}

static void show_shelves(void)
{
    for (int i = 0; i < DIGAMMA_SECTION_COUNT; ++i) {
        char count[16];
        snprintf(count, sizeof count, "%zu", phone.shelves[i].count + phone.library.omitted_by_section[i]);
        phone_text(i == DIGAMMA_SECTION_GENESIS ? 6 : i, count);
    }
    phone_int(1, phone.loaded[0] != '\0');
}

static void show_settings(void)
{
    for (int i = 0; i <= BUTTONS; ++i)
        phone_text(i, setting_labels[i][phone.settings[i]]);
    phone_text(4, phone.settings[MUTE] ? "Sound · None" : setting_labels[SPEAKERS][phone.speakers - 1]);
    phone_text(6, setting_labels[SPEED][phone.settings[SPEED]]);
    phone_text(7, setting_labels[FAST_KEY][phone.settings[FAST_KEY]]);
}

static void show_cartridges(void)
{
    struct shelf *shelf = &phone.shelves[phone.section];
    size_t rows = shelf->count - shelf->first;
    if (rows > ROWS) rows = ROWS;
    for (size_t i = 0; i < ROWS; ++i) {
        const char *name = i < rows ? phone.library.names[shelf->items[shelf->first + i]] : "";
        show_name((int)i, name, name[0] && !strcmp(name, shelf->selected));
    }
    phone_int(0, (int32_t)rows);
    phone_int(1, shelf->selected[0] != '\0');
    phone_text(7, system_titles[phone.section]);
    if (phone.notice[0]) return;

    char text[96];
    if (rows)
        snprintf(text, sizeof text, "%zu–%zu of %zu%s", shelf->first + 1, shelf->first + rows,
                 shelf->count, phone.library.omitted_by_section[phone.section] ? " indexed" : "");
    else
        snprintf(text, sizeof text, "Add cartridges to roms/%s, then choose Refresh.",
                 digamma_section_folder(phone.section));
    phone_text(5, text);
}

static void update_audio(void)
{
    int wanted = play.running && !phone.settings[MUTE];
    if (wanted == play.audio_requested) return;
    play.audio_requested = wanted;
    int result = digamma_audio_active(wanted);
    digamma_set_audio_sink(wanted && !result ? digamma_audio_feed : NULL);
    if (wanted && result) {
        phone_log("Could not start the emulator audio worker");
        set_notice("Audio could not start. Gameplay is still available.");
    }
}

static int phone_audio_available(void)
{
#ifdef PH_CAP_AUDIO
    return !!(phone_host_caps() & PH_CAP_AUDIO);
#else
    return 0;
#endif
}

/* Registration completes after app_init. Keep the saved choice across hosts. */
static void select_output(void)
{
    /* Older FruitBasket can't play app sound: Digamma plays to the TV itself. */
    enum digamma_output output = phone_audio_available() ? OUTPUT_PHONE : OUTPUT_PS5;
    enum digamma_speakers speakers = output == OUTPUT_PHONE ? phone.settings[SPEAKERS] + 1 : SPEAKERS_TV;
    if (phone.output == output && phone.speakers == speakers) return;
    phone.output = output;
    phone.speakers = speakers;
    if (digamma_audio_set_output(output, speakers))
        set_notice("Could not change the sound output");
    if (phone.page == SETTINGS) show_settings();
}

static void save_preference(enum preference setting)
{
    uint8_t value = '0' + phone.settings[setting];
    char path[DIGAMMA_PATH_CAP];
    if (!make_path(path, phone_dir(), preferences[setting].file) || digamma_replace_save(path, &value, 1))
        set_notice("Could not write the preference");
    else
        set_notice("");
}

/* The Sound row: TV, Controller, Both, None, then around again (TV and None on older FruitBasket). */
static void next_sound(void)
{
    if (phone.settings[MUTE]) {
        phone.settings[MUTE] = 0;
        phone.settings[SPEAKERS] = 0;
    } else if (phone.output == OUTPUT_PHONE && phone.settings[SPEAKERS] < 2) {
        ++phone.settings[SPEAKERS];
    } else {
        phone.settings[MUTE] = 1;
    }
    save_preference(MUTE);
    save_preference(SPEAKERS);
    select_output();
}

static void change_preference(enum preference setting)
{
    if (setting == MUTE && phone.page == SETTINGS) next_sound();
    else {
        phone.settings[setting] = (phone.settings[setting] + 1) % preferences[setting].choices;
        save_preference(setting);
    }
    update_audio();
}

static void show_mute_hint(void)
{
    phone_text(2, phone.settings[MUTE] ? "L1 + R1 Unmute audio" : "L1 + R1 Mute audio");
}

static void show_controls(void)
{
    /* One short line per row (layout.py CONTROL_SLOTS); rows left over stay blank. */
    const int alt = phone.settings[BUTTONS] == 1, swap = phone.settings[BUTTONS] == 2;
    const char *rows[5] = {"D-pad Move     R1 Start", NULL, NULL, NULL, NULL};
    int n = 1;
    switch (play.system) {
    case DIGAMMA_SNES:
        rows[n++] = alt ? "Square A     Triangle B" : swap ? "Circle A     Cross B" : "Cross A     Circle B";
        rows[n++] = alt ? "Cross X     Circle Y     L2 L     R2 R" : "Triangle X     Square Y     L2 L     R2 R";
        break;
    case DIGAMMA_GENESIS:
        rows[n++] = alt ? "Square A     Triangle B     Cross C" : swap ? "Square A     Circle B     Cross C" : "Square A     Cross B     Circle C";
        rows[n++] = alt ? "L2 X     R2 Y     Circle Z" : "L2 X     R2 Y     Triangle Z";
        break;
    case DIGAMMA_GBA:
        rows[n++] = alt ? "Square A     Triangle B" : swap ? "Circle A     Cross B" : "Cross A     Circle B";
        rows[n++] = "L2 L     R2 R";
        break;
    default:
        rows[n++] = alt ? "Square A     Triangle B" : swap ? "Circle A     Cross B" : "Cross A     Circle B";
        break;
    }
    const char *fast = phone.settings[FAST_KEY] ? "L3 Fast forward on / off" : "Hold L3 Fast forward";
    char last[80];
    snprintf(last, sizeof last, "%s     %s", play.system == DIGAMMA_GENESIS ? "Tap L1 Mode" : "Tap L1 Select", fast);
    rows[n++] = last;
    rows[n++] = "L1 + R3 Exit";
    static const int slots[5] = {3, 4, 8, 9, 7};
    for (int i = 0; i < 5; ++i) phone_text(slots[i], rows[i] ? rows[i] : " ");
    show_mute_hint();
}

static void save_battery(void)
{
    if (phone.loaded[0] && digamma_save()) {
        phone_log("Could not write the cartridge save");
        set_notice("Could not save this cartridge");
    }
}

static void reset_controls(void)
{
    play.help = (struct digamma_l1_input){0};
    play.edges = 0;
    play.fast = 0;
    play.suppress_start = 0;
    phone_int(HELP_SLOT, 0);
}

static void suspend_play(void)
{
    int was_running = play.running;
    play.running = 0;
    update_audio();
    reset_controls();
    if (!was_running) return;
    digamma_present_reset();
    phone_picture(PIC_DISPLAY, NULL, 0);
    play.picture_shown = play.skin_shown = 0;
    update_layout();
    save_battery();
}

static int open_cartridge(const char *key)
{
    if (!key[0]) return GB_CORE_LOAD_ARGS;
    if (!strcmp(key, phone.loaded)) return GB_CORE_LOAD_OK;
    char rom[DIGAMMA_PATH_CAP], save[DIGAMMA_PATH_CAP];
    if (!phone.rom_dir[0] || !phone.save_dir[0] ||
        digamma_rom_path(rom, phone.rom_dir, key, "") ||
        digamma_rom_path(save, phone.save_dir, digamma_rom_basename(key), ".sav")) return GB_CORE_LOAD_ARGS;
    int result = digamma_load(digamma_rom_system(key), rom, save);
    if (!result) {
        snprintf(phone.loaded, sizeof phone.loaded, "%s", key);
        play.system = digamma_rom_system(key);
    } else if (!digamma_pixels().rgba) {
        phone.loaded[0] = '\0';
    }
    return result;
}

static void enter_page(int next)
{
    int previous = phone.page;
    if (previous == PLAY) suspend_play();
    play.armed = 0;
    phone.page = next;
    set_notice("");
    if (next == HOME) {
        show_shelves();
    } else if (next == SETTINGS) {
        show_settings();
    } else if (next == PLAY) {
        const char *key = previous == HOME || previous == PLAY ? phone.loaded : phone.shelves[phone.section].selected;
        if (previous != PLAY) play.back = previous;
        reset_controls();
        play.scale = 3;
        play.picture_shown = play.skin_shown = 0;
        update_layout();
        int result = open_cartridge(key);
        show_name(0, key, 0);
        if (result) {
            const char *error = digamma_load_message(digamma_rom_system(key), result);
            phone_log("Cartridge load failed: %s", error);
            set_notice(error);
        } else {
            phone.section = digamma_rom_section(key);
            play.armed = 1;
            show_controls();
            phone_log("Cartridge ready");
        }
    } else {
        if (previous != PLAY) phone.section = next - FIRST_LIBRARY;
        show_cartridges();
    }
}

static int pad_ready(int fresh, uint16_t buttons, uint16_t newly_pressed, uint16_t *held, uint16_t *edges)
{
    *held = fresh ? digamma_from_phone_pad(buttons) : 0;
    *edges = fresh ? digamma_from_phone_pad(newly_pressed) : 0;
    return fresh && (play.running || buttons == 0);
}

static void handle_buttons(double now, uint16_t *held, uint16_t *edges)
{
    if (phone.settings[FAST_KEY]) play.fast ^= !!(*edges & FB_DIGAMMA_L3);
    else play.fast = !!(*held & FB_DIGAMMA_L3);
    *held &= ~FB_DIGAMMA_L3;
    *edges &= ~FB_DIGAMMA_L3;
    int was_help = digamma_help_visible(&play.help);
    digamma_l1_filter(&play.help, now, held, edges);
    int show_help = digamma_help_visible(&play.help);
    if (was_help != show_help) phone_int(HELP_SLOT, show_help);
    if (show_help && !play.suppress_start && (*edges & DIGAMMA_START)) {
        change_preference(MUTE);
        show_mute_hint();
        play.suppress_start = 1;
    }
    if (play.suppress_start) {
        play.suppress_start = !!(*held & DIGAMMA_START);
        *held &= ~DIGAMMA_START;
        *edges &= ~DIGAMMA_START;
    }
    if (phone.settings[BUTTONS] == 1) {
        *held = digamma_square_triangle(*held);
        *edges = digamma_square_triangle(*edges);
    } else {
        if (phone.settings[BUTTONS] == 2) {
            *held = digamma_swap_cross_circle(*held);
            *edges = digamma_swap_cross_circle(*edges);
        }
        *held = digamma_standard(*held, play.system);
        *edges = digamma_standard(*edges, play.system);
    }
}

static void run_frame_clock(double now, uint16_t held)
{
    const double interval = digamma_frame_seconds() * (play.fast ? 100.0 / speed_percent[phone.settings[SPEED]] : 1.0);
    if (now - play.next_core > 0.150 || play.next_core - now > 0.150) {
        play.next_core = now;
        play.edges = 0;
    }
    unsigned frames = 0;
    while (now + 0.000001 >= play.next_core && frames < 3) {
        play.next_core += interval;
        ++frames;
    }
    if (!frames) return;
    play.capture_steps += frames;
    play.video_credit += frames * interval;
    const int caught_up = play.next_core > now;
    const int capture = caught_up && (!play.picture_shown || (phone.settings[VIDEO] ?
        play.video_credit + 0.000001 >= 1.0 / 30.0 : play.capture_steps >= 2));
    for (unsigned i = 0; i < frames; ++i) {
        digamma_frame_with_video(held | play.edges, capture && i + 1 == frames);
        play.edges = 0;
    }
    if (!capture) return;
    struct digamma_video video = digamma_pixels();
    unsigned scale = phone.settings[SCALE] ? play.scale : digamma_video_scale(video, play.system, phone.settings[THEME]);
    if (digamma_present_submit(video, play.system, phone.settings[SCALE], scale)) return;
    play.capture_steps = 0;
    play.video_credit = play.video_credit > 2.0 / 30.0 ? 0 : play.video_credit - 1.0 / 30.0;
    if (play.video_credit < 0) play.video_credit = 0;
}

static void present_frame(double now)
{
    if (now - play.next_send > 1.0 / 30.0 || play.next_send - now > 1.0 / 30.0)
        play.next_send = now;
    if (now < play.next_send) return;
    unsigned scale;
    if (!digamma_present_take(play.pixels, &scale)) return;
    play.next_send += 1.0 / 30.0;
    if (phone_picture(PIC_DISPLAY, play.pixels, sizeof play.pixels)) {
        set_notice("FruitBasket could not display a frame");
        return;
    }
    if (!play.picture_shown || play.scale != scale) {
        play.scale = scale;
        play.picture_shown = 1;
        update_layout();
    }
}

void app_tick(double now)
{
    if (!play.running) select_output();
    if (phone.page != PLAY) return;
    /* Circle stays with the game (keep_circle), so L1 + R3 leaves, even when a cartridge didn't load. */
    uint16_t pad = 0, pad_pressed = 0;
    const int fresh = phone_pad_state(&pad, &pad_pressed);
    if (fresh && (pad & PHONE_PAD_L1) && (pad_pressed & PHONE_PAD_R3)) {
        phone_page(play.back);
        return;
    }
    if (!play.armed) return;
    if (!phone_live_picture_supported() || !(phone_host_caps() & PH_CAP_PAD)) {
        suspend_play();
        set_notice("Update to official FruitBasket 0.2.5 or later");
        return;
    }
    if (!phone_live_picture_visible()) {
        suspend_play();
        return;
    }
    uint16_t buttons, edges;
    int ready = pad_ready(fresh, pad, pad_pressed, &buttons, &edges);
    if (!play.running) {
        if (!ready) {
            set_notice("Release the controller buttons to play");
            return;
        }
        set_notice("");
        edges = 0;
        play.running = play.skin_shown = 1;
        play.next_core = play.next_send = now;
        play.next_save = now + 5.0;
        play.video_credit = 0;
        play.capture_steps = 0;
        play.audio_status = NULL;
        update_layout();
        update_audio();
    }
    if (ready) handle_buttons(now, &buttons, &edges);
    else reset_controls();
    play.edges |= edges;
    run_frame_clock(now, buttons);
    digamma_audio_tick(now);
    present_frame(now);
    if (now >= play.next_save) {
        save_battery();
        play.next_save = now + 5.0;
    }
    const char *audio_status = digamma_audio_status();
    const int audio_changed = play.audio_status != audio_status;
    if (audio_changed) {
        play.audio_status = audio_status;
        if (audio_status && audio_status[0]) phone_log("Audio: %s", audio_status);
    }
    if (play.audio_requested && (audio_changed || now >= play.next_audio_log)) {
        struct digamma_audio_stats stats;
        digamma_audio_stats(&stats);
        phone_log("Audio diagnostics: init=%08x background=%08x main=%08x volume=%08x output_error=%08x input=%llu sent=%llu peak=%u",
                  (unsigned)stats.init_result, (unsigned)stats.background_result, (unsigned)stats.main_result,
                  (unsigned)stats.volume_result, (unsigned)stats.output_error,
                  (unsigned long long)stats.input_frames, (unsigned long long)stats.output_frames, stats.peak);
        play.next_audio_log = now + (audio_changed ? 2.0 : 5.0);
    }
}

void app_event(int event)
{
    if (event == PHONE_EV_HIDDEN || event == PHONE_EV_GAME) {
        if (phone.page == PLAY) suspend_play();
        return;
    }
    if (event >= PHONE_EV_PAGE(0) && event < PHONE_EV_PAGE(PAGE_COUNT)) {
        enter_page(event - PHONE_EV_PAGE(0));
        return;
    }
    if (phone.page == PLAY) return;
    if (phone.page == SETTINGS) {
        for (size_t i = 0; i < PREF_COUNT; ++i) {
            if (event != preferences[i].action) continue;
            change_preference((enum preference)i);
            show_settings();
            return;
        }
        return;
    }
    if (event == EV_DIGAMMA_REFRESH) {
        scan_roms();
        if (phone.page == HOME) show_shelves();
        else show_cartridges();
        return;
    }
    if (phone.page == HOME) return;
    struct shelf *shelf = &phone.shelves[phone.section];
    if (event == EV_DIGAMMA_PREV && shelf->first >= ROWS) shelf->first -= ROWS;
    if (event == EV_DIGAMMA_NEXT && shelf->first + ROWS < shelf->count) shelf->first += ROWS;
    for (size_t i = 0; i < ROWS && shelf->first + i < shelf->count; ++i) {
        if (event == row_events[i])
            snprintf(shelf->selected, sizeof shelf->selected, "%s", phone.library.names[shelf->items[shelf->first + i]]);
    }
    set_notice("");
    show_cartridges();
}

static void shutdown_app(void)
{
    suspend_play();
    save_battery();
    digamma_close();
    digamma_audio_shutdown();
    digamma_present_shutdown();
}

void app_init(void)
{
    if (!make_path(phone.rom_dir, phone_dir(), "roms")) phone.rom_dir[0] = '\0';
    if (!make_path(phone.save_dir, phone_dir(), "saves")) phone.save_dir[0] = '\0';
    mkdir_if_needed(phone.rom_dir);
    mkdir_if_needed(phone.save_dir);
    if (phone.rom_dir[0]) digamma_rom_create_folders(phone.rom_dir);
    phone.settings[SPEAKERS] = 2;  /* Both */
    phone.settings[SPEED] = 1;  /* 200% */
    for (size_t i = 0; i < PREF_COUNT; ++i) {
        char path[DIGAMMA_PATH_CAP];
        uint8_t value;
        if (make_path(path, phone_dir(), preferences[i].file) &&
            !digamma_read_save(path, &value, 1) && value >= '0' &&
            (unsigned)(value - '0') < preferences[i].choices) phone.settings[i] = value - '0';
    }
    atexit(shutdown_app);
    scan_roms();
    select_output();
    show_shelves();
}
