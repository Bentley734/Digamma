/* Digamma's phone application. SPDX-License-Identifier: GPL-3.0-or-later */
#include "app_gen.h"
#include "audio.h"
#include "controls_input.h"
#include "phone.h"
#include "presentation.h"
#include "ps5_art.h"
#include "ps5_skins.h"
#include "ps5_states.h"
#include "proto.h"
#include "ps5_runtime.h"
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
#define FIXED_SKINS (digamma_classic && !digamma_hd)
#define HELP_SLOT (digamma_classic ? 1 : 6)
enum { TOOL_VOLUME = 4, TOOL_SPEED, TOOLS, VOLUME_STEPS = 20 };
enum { PANEL, CLAMSHELL, PLAIN };
enum { BUILTINS = sizeof skin_names / sizeof *skin_names, STYLES = sizeof wallpapers / sizeof *wallpapers };
static const char *const styles[] = {"iPhone", "iPhone Dark", "Liquid Glass", "Liquid Glass Dark",
                                    "Golden Hour", "Vice Pink", "Golden Hour Dark", "Vice Pink Dark"};
_Static_assert(STYLES == sizeof styles / sizeof *styles && BUILTINS == 17, "PS5 artwork order");
enum preference { THEME, SCALE, VIDEO, BUTTONS, MUTE, SPEAKERS, STYLE, SPEED, FAST_KEY, VOLUME, PREF_COUNT };
static const struct {
    int action;
    const char *file;
    unsigned choices;
} preferences[PREF_COUNT] = {
    [THEME] = {EV_DIGAMMA_THEME, "theme", BUILTINS},
    [SCALE] = {EV_DIGAMMA_SCALING, "scale", 2},
    [VIDEO] = {EV_DIGAMMA_OUTPUT, "output", 2},
    [BUTTONS] = {EV_DIGAMMA_BUTTONS, "button-layout", 3},
    [MUTE] = {EV_DIGAMMA_AUDIO, "mute", 2},
    [SPEAKERS] = {-1, "sound", 3},
    [STYLE] = {EV_DIGAMMA_STYLE, "menu-style", STYLES},
    [SPEED] = {EV_DIGAMMA_SPEED, "speed", 5},
    [FAST_KEY] = {EV_DIGAMMA_FAST_KEY, "fast-forward-key", 2},
    [VOLUME] = {EV_DIGAMMA_VOLUME, "volume", VOLUME_STEPS + 1},
};
static const int row_events[ROWS] = {
    EV_DIGAMMA_CART0, EV_DIGAMMA_CART1, EV_DIGAMMA_CART2, EV_DIGAMMA_CART3, EV_DIGAMMA_CART4,
};
static const char *const system_titles[DIGAMMA_SECTION_COUNT] = {
    "Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "Super Nintendo", "Sega Genesis",
};
static const char *const setting_labels[PREF_COUNT][4] = {
    [SCALE] = {"Scale · Integer", "Scale · Fit"},
    [VIDEO] = {"Video · 30 FPS", "Video · Native"},
    [BUTTONS] = {"Buttons · Standard", "Buttons · Square/Triangle", "Buttons · X/O swapped"},
    [SPEAKERS] = {"Sound · TV", "Sound · Controller", "Sound · Both", "Sound · None"},
    [FAST_KEY] = {"L3 · Hold", "L3 · Toggle"},
};

/* The first three indices are saved by older versions. */
static const struct { unsigned halves; const char *label; } speeds[] = {
    {4, "2x"}, {8, "4x"}, {16, "8x"}, {3, "1.5x"}, {6, "3x"},
};

struct shelf {
    size_t items[DIGAMMA_ROM_LIMIT], count, first;
};
static struct {
    struct digamma_rom_library library;
    struct shelf shelves[DIGAMMA_SECTION_COUNT];
    enum digamma_section section;
    size_t focused_row;
    char rom_dir[DIGAMMA_PATH_CAP], save_dir[DIGAMMA_PATH_CAP];
    char loaded[DIGAMMA_ROM_KEY_MAX + 1], notice[160];
    unsigned settings[PREF_COUNT];
    enum digamma_output output;
    enum digamma_speakers speakers;
    int mixer_host, audio_ready, options;
    char recent[DIGAMMA_ROM_KEY_MAX + 1], custom[256];
    double next_scan;
    int shape;
    int page;
} phone;

/* The SDK can announce visibility before or after the home page. HDW also
 * needs an acknowledgement before its menu texture is safe to display. */
static struct {
    enum { IDLE, WAIT_HOME, WAIT_ART, SHOW_ART } phase;
    double until;
} launch;

static struct {
    enum digamma_system system;
    struct digamma_l1_input help;
    struct digamma_l3_input l3;
    double next_core, next_send, next_save, next_audio_log, video_credit;
    unsigned capture_steps, scale;
    uint16_t edges;
    int armed, running, audio_requested, picture_shown, skin_shown, suppress_r1;
    int tools, tool, confirm, fast, wait_release, r3, dirty;
    int back_page, exiting, half_frame, shifted_l3;
    double r3_down, repeat, next_resume, return_after, no_pad_since;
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

/* Compat17 has only three app integers. Home and Settings share the
 * style index with the notice flag. Play and the browser use slot 0
 * for their original purposes. */
static void menu_status(void)
{
    int status = (int)phone.settings[STYLE] + (phone.notice[0] ? STYLES : 0);
    phone_int(0, launch.phase == SHOW_ART || launch.phase == WAIT_ART ? -1 : status);
}

static void set_notice(const char *message)
{
    snprintf(phone.notice, sizeof phone.notice, "%s", message);
    phone_text(5, message[0] ? phone.notice : " ");
    if (!digamma_classic) phone_int(4, launch.phase == SHOW_ART ? 2 : message[0] != 0);
    else if (phone.page == PLAY) phone_int(0, message[0] != 0);
    else if (phone.page == HOME || phone.page == SETTINGS) menu_status();
}

static void show_name(int field, const char *name, const char *prefix)
{
    char title[DIGAMMA_ROM_NAME_MAX + 32];
    size_t len = (size_t)snprintf(title, sizeof title, "%s", prefix);
    for (const unsigned char *ch = (const unsigned char *)digamma_rom_basename(name); *ch && len + 1 < sizeof title; ++ch) {
        if (*ch >= 32 && *ch != 127 && *ch != '~') title[len++] = (char)*ch;
    }
    title[len] = '\0';
    phone_text(field, len ? title : " ");
}

static void scan_roms(void)
{
    char last[DIGAMMA_ROM_KEY_MAX+1] = {0};
    phone.recent[0] = 0;
    if (ps5_state_recent(phone_dir(), last, sizeof last)) last[0] = 0;
    int error = !phone.rom_dir[0] || digamma_rom_scan(&phone.library, phone.rom_dir);
    if (error) phone.library = (struct digamma_rom_library){0};
    for (size_t j = 0; j < DIGAMMA_SECTION_COUNT; ++j) phone.shelves[j].count = 0;
    for (size_t i = 0; i < phone.library.count; ++i) {
        enum digamma_section section = digamma_rom_section(phone.library.names[i]);
        if (section < DIGAMMA_SECTION_COUNT) {
            struct shelf *shelf = &phone.shelves[section];
            shelf->items[shelf->count++] = i;
            if (!strcmp(phone.library.names[i], last)) strcpy(phone.recent, last);
        }
    }
    for (size_t j = 0; j < DIGAMMA_SECTION_COUNT; ++j) {
        struct shelf *shelf = &phone.shelves[j];
        if (shelf->first >= shelf->count) shelf->first = 0;
    }
    set_notice(error ? "Cartridge folder unavailable" : "");
}

/* Leave menu values 0..11 in the range where both HD texture groups
 * initialize. On Play, the sign/range selects exactly one controller even
 * on renderers that don't propagate the parent panel's Alpha to images. */
static void show_overlay(int overlay)
{
    if (digamma_hd && phone.page == PLAY && phone.shape != PLAIN)
        overlay += phone.shape == CLAMSHELL ? -3 : 12;
    phone_int(HELP_SLOT, overlay);
}

static void update_layout(void)
{
    if (digamma_classic) {
        /* 120 is the loading HUD. No backdrop is allowed on library pages.
         * HD uses a layout ID, so all skin names share three geometries. */
        unsigned scale = phone.settings[SCALE] ? 5 : play.scale;
        unsigned layout = digamma_hd ? (unsigned)phone.shape : phone.settings[THEME];
        unsigned mode = 121 + 2 * layout + 6 * scale + 36 * play.skin_shown;
        phone_int(2, play.picture_shown ? (int32_t)mode : 120);
        return;
    }
    unsigned mode = play.skin_shown ? 100 + 10*phone.shape : 0;
    if (play.picture_shown) mode += phone.settings[SCALE] ? 5 : play.scale;
    phone_int(2, (int32_t)mode);
}

static void show_shelves(void)
{
    const char *resume = phone.loaded[0] ? phone.loaded : phone.recent;
    if (digamma_classic) {
        menu_status();
        phone_int(1, *resume != 0);
        if (*resume) show_name(0, resume, "Quick Resume · ");
        return;
    }
    for (int i = 0; i < DIGAMMA_SECTION_COUNT; ++i) {
        char count[16];
        snprintf(count, sizeof count, "%zu", phone.shelves[i].count + phone.library.omitted_by_section[i]);
        phone_text(i == DIGAMMA_SECTION_GENESIS ? 6 : i, count);
    }
    if (*resume) show_name(7, resume, "Quick Resume · ");
    phone_int(1, *resume != 0);
}

static unsigned volume(void)
{
    return phone.settings[MUTE] ? 0 : 5 * phone.settings[VOLUME];
}

static const char *speed_label(void) { return speeds[phone.settings[SPEED]].label; }

static void menu_style(void)
{
    /* The gameplay layer is gated by the Play page. Reuse its mode
     * (compat17) or overlay (upstream) field while browsing. */
    int style = (int)phone.settings[STYLE];
    /* Until the menu image is available, keep the native background.
     * Values 8..15 display the matching texture. Play starts at 120. */
    if (digamma_hd_wallpaper && hdw_digamma_wallpaper_ready()) {
        if (launch.phase == SHOW_ART) style = 2 * STYLES;
        else if (launch.phase != WAIT_ART) style += STYLES;
    }
    phone_int(digamma_classic ? 2 : HELP_SLOT, style);
}

static void set_wallpaper(void)
{
    if (!digamma_classic || digamma_hd_wallpaper)
        phone_picture(PIC_WALLPAPER, wallpapers[phone.settings[STYLE]], sizeof wallpapers[0]);
    menu_style();
}

static void end_launch(void)
{
    if (launch.phase == IDLE) return;
    launch.phase = IDLE;
    if (digamma_hd_wallpaper) {
        set_wallpaper();
        menu_status();
    } else phone_int(4, phone.notice[0] != 0);
}

static void begin_launch(double now)
{
    if (digamma_hd_wallpaper) {
        if (phone_picture(PIC_WALLPAPER, launch_wallpaper, sizeof launch_wallpaper)) return;
        launch.phase = WAIT_ART;
        launch.until = now + .5;
        menu_style();
    } else if (!digamma_classic) {
        launch.phase = SHOW_ART;
        launch.until = now + 1.0;
        phone_int(4, 2);
    }
}

static int apply_skin(void)
{
    _Static_assert(PIC_SHELL8 - PIC_SHELL0 + 1 == PS5_SKIN_TILES &&
                   sizeof shells[0] == PS5_SKIN_TILES * 16384, "PS5 skin layout");
    static uint8_t custom[PS5_SKIN_TILES][16384];
    unsigned i = phone.settings[THEME];
    const uint8_t (*tiles)[16384] = shells[0];
    int valid = 1;
    if (FIXED_SKINS) {
        phone.shape = i == 2 ? PLAIN : PANEL;
        return 1;  /* Two baked tile pairs and Plain. */
    }
    phone.shape = PANEL;
    if (i < BUILTINS) {
        tiles = shells[i];
        phone.shape = i == 7 ? CLAMSHELL : i == 2 ? PLAIN : PANEL;
    } else {
        int shape = ps5_skin_decode(i - BUILTINS, custom);
        if (shape < 0) {
            valid = 0;
            set_notice("Cannot display this PNG. Using Pocket Black.");
        } else {
            tiles = custom;
            phone.shape = shape;
        }
    }
    for (int tile = 0; tile < PS5_SKIN_TILES; ++tile) {
        if (phone_picture(PIC_SHELL0 + tile, tiles[tile], 16384)) {
            set_notice("Skin unavailable. Gameplay is still available.");
            return 0;
        }
    }
    return valid;
}

static int refresh_skins(int force)
{
    if (!ps5_skins_scan() && !force) return 0;
    if (phone.custom[0]) {
        int i = ps5_skin_find(phone.custom);
        phone.settings[THEME] = i < 0 ? 0 : BUILTINS + i;
    } else if (phone.settings[THEME] >= BUILTINS) phone.settings[THEME] = 0;
    apply_skin();
    return 1;
}

static void show_settings(void)
{
    char text[320];
    unsigned i = phone.settings[THEME];
    const char *name = i < BUILTINS ? skin_names[i] : ps5_skin_name(i - BUILTINS);
    if (digamma_classic) {
        /* Six text slots, including notices in slot 5. Two short choices
         * share INT(1) with the static labels in compat_layout.settings_page. */
        phone_text(0, name);
        for (int k = SCALE; k <= BUTTONS; ++k)
            phone_text(k, setting_labels[k][phone.settings[k]]);
        snprintf(text, sizeof text, "Volume · %u%%", volume());
        phone_text(4, text);
        menu_status();
        phone_int(1, phone.settings[SPEED] * 2 + phone.settings[MUTE]);
        return;
    }
    snprintf(text, sizeof text, "Game skin · %s", name);
    phone_text(0, text);
    for (int k = SCALE; k <= BUTTONS; ++k)
        phone_text(k, setting_labels[k][phone.settings[k]]);
    phone_text(4, setting_labels[SPEAKERS][phone.settings[MUTE] ? 3 : phone.mixer_host ? phone.settings[SPEAKERS] : 0]);
    phone_text(6, setting_labels[FAST_KEY][phone.settings[FAST_KEY]]);
    snprintf(text, sizeof text, "Menu style · %s", styles[phone.settings[STYLE]]);
    phone_text(7, text);
    snprintf(text, sizeof text, "Fast-forward · %s", speed_label());
    phone_text(8, text);
    snprintf(text, sizeof text, "%u%%", volume());
    phone_text(9, text);
    phone_int(1, 100);
    phone_int(2, phone.shape == PLAIN ? 0 : phone.shape == CLAMSHELL ? 2 : 1);
    phone_int(5, volume());
}

static void show_cartridges(void)
{
    struct shelf *shelf = &phone.shelves[phone.section];
    size_t rows = shelf->count - shelf->first;
    if (rows > ROWS) rows = ROWS;
    for (size_t i = 0; i < ROWS; ++i) {
        const char *name = i < rows ? phone.library.names[shelf->items[shelf->first + i]] : "";
        show_name((int)i, name, "");
    }
    phone_int(0, (int32_t)rows);
    phone_int(1, digamma_classic ? (int)phone.section : 0);
    if (!digamma_classic) phone_text(7, system_titles[phone.section]);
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
    int wanted = phone.audio_ready && play.running && !play.tools && !play.fast &&
                 !play.exiting && !play.wait_release && !play.no_pad_since && volume();
    if (wanted == play.audio_requested) return;
    play.audio_requested = wanted;
    int result = digamma_audio_active(wanted);
    digamma_set_audio_sink(wanted && !result ? digamma_audio_feed : NULL);
    if (wanted && result) {
        phone_log("Could not start the emulator audio worker");
        set_notice("Audio could not start. Gameplay is still available.");
    }
}

/* Capabilities arrive after registration. Once the host advertises its
 * mixer or 0.2.9 features, losing audiod must never grab the radio's port.
 * Only older hosts use the TV fallback. All SDK calls run on the app thread. */
static void select_output(void)
{
    unsigned caps = phone_host_caps();
    if (!caps && !phone.speakers) return;
    if (caps & (PH_CAP_AUDIO | PH_CAP_OPTIONS | PH_CAP_ROWS)) phone.mixer_host = 1;
    enum digamma_output output = phone.mixer_host ? OUTPUT_PHONE : OUTPUT_PS5;
    enum digamma_speakers speakers = phone.mixer_host ? SPEAKERS_TV + phone.settings[SPEAKERS] : SPEAKERS_TV;
    int ready = !!(caps & (phone.mixer_host ? PH_CAP_AUDIO : PH_CAP_PAD));
    if (phone.output != output || phone.speakers != speakers) {
        phone.audio_ready = 0;
        update_audio();
        if (digamma_audio_set_output(output, speakers)) {
            set_notice("Could not select audio output");
            return;
        }
        phone.output = output;
        phone.speakers = speakers;
        if (phone.page == SETTINGS) show_settings();
    }
    if (phone.audio_ready != ready) {
        phone.audio_ready = ready;
        update_audio();
    }
}

/* Preserve the original one-digit files. A dropped skin is stored by
 * filename so adding another PNG cannot move the selection. */
static const char *preference_file(enum preference option)
{
    return FIXED_SKINS && option == THEME ? "compat17-theme" : preferences[option].file;
}

static int store(enum preference option)
{
    char path[DIGAMMA_PATH_CAP], value[264];
    if (!make_path(path, phone_dir(), preference_file(option))) return -1;
    int n = option == THEME && phone.custom[0]
        ? snprintf(value, sizeof value, "png:%s", phone.custom)
        : snprintf(value, sizeof value, "%u", phone.settings[option]);
    return digamma_replace_save(path, (const uint8_t *)value, (size_t)n);
}

static void read_preference(enum preference option)
{
    char path[DIGAMMA_PATH_CAP], value[264];
    if (!make_path(path, phone_dir(), preference_file(option))) return;
    FILE *file = fopen(path, "rb");
    /* The retired shoulder profiles used values 2 and 3. Keep their
     * face buttons without interpreting the old 2 as X/O swapped. */
    int legacy_buttons = !file && option == BUTTONS;
    if (legacy_buttons && make_path(path, phone_dir(), "buttons")) file = fopen(path, "rb");
    if (!file) return;
    size_t n = fread(value, 1, sizeof value, file);
    int ok = n > 0 && n < sizeof value && !ferror(file);
    fclose(file);
    if (!ok) return;
    value[n] = 0;
    if (!FIXED_SKINS && option == THEME && n > 4 && n - 4 < sizeof phone.custom && !strncmp(value, "png:", 4)) {
        strcpy(phone.custom, value + 4);
        return;
    }
    if (n > 2 || strspn(value, "0123456789") != n) return;
    unsigned index = (unsigned)atoi(value);
    if (legacy_buttons && index < 4) index &= 1;
    if (digamma_classic && option == BUTTONS && index == 2) index = 0;
    if (FIXED_SKINS && option == THEME && index >= 3) return;
    if (index < preferences[option].choices && (option != VOLUME || index)) phone.settings[option] = index;
}

static void change_preference(enum preference setting, int step)
{
    int failed = 0;
    set_notice("");
    if (setting == MUTE && phone.page == SETTINGS && phone.mixer_host) {
        int current = phone.settings[MUTE] ? 3 : (int)phone.settings[SPEAKERS];
        int next = (current + 4 + step) % 4;
        phone.settings[MUTE] = next == 3;
        if (next != 3) {
            phone.settings[SPEAKERS] = next;
            failed = store(SPEAKERS);
            select_output();
        }
    } else if (setting == VOLUME) {
        int level = (int)(volume()/5) + step;
        if (level > VOLUME_STEPS) level = VOLUME_STEPS;
        if (level > 0) phone.settings[VOLUME] = level;
        phone.settings[MUTE] = level <= 0;
        failed = store(MUTE);
    } else {
        int count = preferences[setting].choices;
        if (setting == THEME) count = FIXED_SKINS ? 3 : count + ps5_skins_count();
        if (setting == BUTTONS && digamma_classic) count = 2;
        int i = ((int)phone.settings[setting] + count + step) % count;
        if (setting == SPEED && !digamma_classic) {
            static const int order[] = {3, 0, 4, 1, 2};  /* 1.5, 2, 3, 4, 8 */
            for (int j = 0; j < count; ++j)
                if ((unsigned)order[j] == phone.settings[SPEED]) i = order[(j + count + step) % count];
        }
        phone.settings[setting] = i;
        if (setting == THEME) {
            /* Keep the cursor on a bad PNG so either arrow can move past it.
             * Only persist a selection that actually decoded. */
            if (!apply_skin()) return;
            strcpy(phone.custom, i < BUILTINS ? "" : ps5_skin_name(i - BUILTINS));
        }
    }
    if (setting == STYLE) set_wallpaper();
    if (setting == MUTE || setting == VOLUME) digamma_audio_volume(volume());
    if (store(setting) || failed) set_notice("Could not write the preference");
    update_audio();
}

static void show_mute_hint(void)
{
    char text[100];
    if (digamma_classic) {
        snprintf(text, sizeof text, "R1   %s     Triangle   Tools or hold for speed",
                 phone.settings[MUTE] ? "Unmute" : "Mute");
        phone_text(2, text);
        return;
    }
    phone_text(2, phone.settings[MUTE] ? "L1 + R1 Unmute audio" : "L1 + R1 Mute audio");
}

static void show_controls(void)
{
    const int alt = phone.settings[BUTTONS] == 1, swap = phone.settings[BUTTONS] == 2;
    int genesis = play.system == DIGAMMA_GENESIS;
    int snes = play.system == DIGAMMA_SNES;
    char text[120];
    if (digamma_classic) {
        const char *extra = "D-pad   Move";
        if (snes) extra = alt ? "Cross X   L1+L3 Y" : "Triangle X   L1+L3 Y";
        if (genesis) extra = alt ? "Cross C   L1+L3 Z" : "Triangle C   L1+L3 Z";
        snprintf(text, sizeof text, "%s~n~%s", alt ? "Square A   Triangle B" : "Cross A   Square B", extra);
        phone_text(3, text);
        const char *shoulders = genesis ? "L2 / L3   X / Y" :
            play.system == DIGAMMA_GBA || snes ? "L2 / L3   L / R" : "";
        snprintf(text, sizeof text, "Tap L1 %s    R1 Start    Circle Back~n~%s", genesis ? "Mode" : "Select", shoulders);
        phone_text(4, text);
        show_mute_hint();
        return;
    }

    /* One short, plain line per row. These slots double as Game tools labels. */
    phone_text(3, phone.options ? "D-pad Move     Options Start" : "D-pad Move     R1 Start");
    const char *face = alt ? "Square A     Triangle B" : swap ? "Circle A     Cross B" : "Cross A     Circle B";
    const char *right = phone.options ? "R1" : "L1+L3";
    if (genesis) {
        face = alt ? "Square A     Triangle B     Cross C" : swap ? "Square A     Circle B     Cross C" :
                                                                  "Square A     Cross B     Circle C";
        snprintf(text, sizeof text, "L2 X    %s Y    %s Z", right, alt ? "Circle" : "Triangle");
    } else if (snes) {
        snprintf(text, sizeof text, "%s    L2 L    %s R", alt ? "Cross X    Circle Y" : "Triangle X    Square Y", right);
    } else if (play.system == DIGAMMA_GBA) {
        snprintf(text, sizeof text, "L2 L     %s R", right);
    } else strcpy(text, " ");
    phone_text(4, face);
    phone_text(8, text);
    snprintf(text, sizeof text, "Tap L1 %s    %s", genesis ? "Mode" : "Select",
             phone.settings[FAST_KEY] ? "L3 Toggle speed" : "Hold L3 Fast-forward");
    phone_text(9, text);
    phone_text(7, "R3 Tools     L1 + R3 Exit");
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
    play.l3 = (struct digamma_l3_input){0};
    play.edges = 0;
    play.suppress_r1 = play.shifted_l3 = play.half_frame = 0;
    show_overlay(0);
}

static void checkpoint(void)
{
    if (!play.dirty || !ps5_state_available()) return;
    if (ps5_state_save(0)) {
        set_notice(ps5_state_error());
        phone_log("Quick Resume: %s", ps5_state_error());
    } else {
        strcpy(phone.recent, phone.loaded);
        play.dirty = 0;
    }
}

static void suspend_play(void)
{
    int was_running = play.running;
    play.running = play.tools = play.fast = play.r3 = play.wait_release = play.confirm = 0;
    play.no_pad_since = 0;
    update_audio();
    reset_controls();
    if (!was_running) return;
    checkpoint();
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
        play.dirty = 0;
        if (ps5_state_open(phone_dir(), key, rom)) phone_log("Save states: %s", ps5_state_error());
    } else if (!digamma_pixels().rgba) {
        ps5_state_close();
        phone.loaded[0] = '\0';
    }
    return result;
}

static const char *cartridge_at(size_t row)
{
    const struct shelf *shelf = &phone.shelves[phone.section];
    if (row >= ROWS || shelf->first + row >= shelf->count) return "";
    return phone.library.names[shelf->items[shelf->first + row]];
}

static void enter_page(int next)
{
    int previous = phone.page;
    if (next != HOME) end_launch();
    if (previous != PLAY || play.armed) set_notice("");
    if (previous == PLAY) suspend_play();
    play.armed = 0;
    phone.page = next;
    if (next != PLAY) menu_style();
    if (digamma_classic) {
        phone_log("Compat17 page %d -> %d", previous, next);
        if (next == PLAY) phone_int(0, 0);
    }
    if (next == HOME) {
        show_shelves();
        if (launch.phase == WAIT_HOME && phone_now() < launch.until)
            begin_launch(phone_now());
    } else if (next == SETTINGS) {
        select_output();
        if (!FIXED_SKINS) refresh_skins(1);
        show_settings();
    } else if (next == PLAY) {
        phone.options = !!(phone_host_caps() & PH_CAP_OPTIONS);
        if (previous != PLAY) play.back_page = previous;
        play.exiting = 0;
        play.no_pad_since = play.return_after = 0;
        int resume = previous == HOME && !phone.loaded[0] && phone.recent[0];
        const char *key = resume ? phone.recent : previous == HOME || previous == PLAY ?
                          phone.loaded : cartridge_at(phone.focused_row);
        reset_controls();
        play.scale = 3;
        play.picture_shown = play.skin_shown = 0;
        update_layout();
        int result = open_cartridge(key);
        show_name(0, key, "");
        if (result) {
            const char *error = digamma_load_message(digamma_rom_system(key), result);
            phone_log("Cartridge load failed: %s", error);
            set_notice(error);
        } else if (resume && (!ps5_state_available() || ps5_state_load(0))) {
            set_notice(ps5_state_error());
            phone_log("Quick Resume: %s", ps5_state_error());
            ps5_state_close();
            digamma_close();
            phone.loaded[0] = 0;
        } else {
            phone.section = digamma_rom_section(key);
            play.armed = 1;
            if (digamma_classic) set_notice("Starting game...    Circle   Back");
            show_controls();
            phone_log("Cartridge ready");
        }
    } else {
        if (previous != PLAY) {
            phone.section = next - FIRST_LIBRARY;
            phone.focused_row = 0;
        }
        show_cartridges();
    }
}

static void show_compat_tools(const char *message)
{
    char label[64], value[40];
    const char *hint;
    if (play.tool == TOOL_VOLUME) {
        strcpy(label, "Volume");
        snprintf(value, sizeof value, "%u%%", volume());
        hint = "Left / right   Adjust volume~n~Cross   Mute or unmute";
    } else if (play.tool == TOOL_SPEED) {
        strcpy(label, "Fast-forward");
        snprintf(value, sizeof value, "%s", speed_label());
        hint = "Left / right   Change speed";
    } else {
        if (play.tool) snprintf(label, sizeof label, "Save slot %d", play.tool);
        else strcpy(label, "Quick Resume");
        if (ps5_state_preview(play.tool, NULL, value, sizeof value))
            strcpy(value, ps5_state_available() ? "Empty" : "Unavailable");
        hint = play.tool ? "Square   Save      Cross   Load" : "Cross   Load automatic save";
    }
    if (play.confirm) hint = play.confirm == 1 ? "Press Square again to replace this save." :
                                                "Press Cross again to restore this save.";
    phone_text(1, value);
    phone_text(2, label);
    phone_text(3, message && *message ? message : hint);
    phone_text(4, play.confirm ? "Triangle   Cancel" : "Up / down   Choose tool~n~Triangle   Resume     Circle   Leave game");
    show_overlay(2);
}

/* Upstream has a separate thumbnail slot. */
static void show_tools(const char *message)
{
    if (digamma_classic) {
        show_compat_tools(message);
        return;
    }
    static uint8_t tile[128*128*4], preview[PS5_STATE_WIDTH*PS5_STATE_HEIGHT*4], packed[16384];
    char text[96], stamp[20];
    phone_int(0, play.tool);
    phone_int(1, 100);
    phone_int(5, volume());
    memset(tile, 0, sizeof tile);
    for (int i = 0; i <= 3; ++i) {
        int filled = !ps5_state_preview(i, i == play.tool ? preview : NULL, stamp, sizeof stamp);
        const char *value = filled ? stamp : ps5_state_available() ? "Empty" : "Unavailable";
        if (i) snprintf(text, sizeof text, "Save slot %d     %s", i, value);
        else snprintf(text, sizeof text, "Quick Resume     %s", value);
        phone_text(6+i, text);
        if (i == play.tool && filled)
            for (int y = 0; y < PS5_STATE_HEIGHT; ++y)
                memcpy(tile + 4*((24+y)*128+4), preview + 4*y*PS5_STATE_WIDTH, 4*PS5_STATE_WIDTH);
    }
    digamma_encode_tile(tile, packed);
    phone_picture(PIC_THUMBNAIL, packed, sizeof packed);
    const char *hint = play.tool == TOOL_VOLUME ? "Left or right adjusts only Digamma. Cross toggles mute." :
                       play.tool == TOOL_SPEED ? (phone.settings[FAST_KEY] ? "Press L3 to toggle fast-forward." :
                                                   "Hold L3 to speed up. Release to restore audio.") :
                       play.tool == 0 ? "Saved automatically during play and when you leave." :
                       "Square saves here. Cross loads this slot.";
    if (play.confirm) hint = play.confirm == 1 ? "Press Square again to replace this save." :
                                               "Press Cross again to restore this save.";
    phone_text(1, message && *message ? message : hint);
    snprintf(text, sizeof text, "Volume     %u%%", volume());
    phone_text(2, text);
    snprintf(text, sizeof text, "Fast-forward     %s", speed_label());
    phone_text(3, text);
    phone_text(4, play.confirm ? "Triangle   Cancel~n~R3   Resume" :
                "D-pad   Navigate or adjust~n~Triangle or R3   Resume     Circle   Leave game");
    show_overlay(2);
}

static void leave_tools(double now)
{
    play.tools = play.confirm = 0;
    play.wait_release = 1;
    play.next_core = play.next_send = now;
    play.video_credit = play.capture_steps = 0;
    reset_controls();
    show_controls();
}

static void tool_input(double now, uint16_t held, uint16_t edges)
{
    unsigned arrows = held & (PHONE_PAD_LEFT | PHONE_PAD_RIGHT | PHONE_PAD_UP | PHONE_PAD_DOWN);
    if (edges & arrows) play.repeat = now + .35;
    else if (arrows && now >= play.repeat) {
        edges |= arrows;
        play.repeat = now + .12;
    }
    if (!edges) return;
    if (edges & (PHONE_PAD_R3 | PHONE_PAD_TRIANGLE)) {
        if (play.confirm && !(edges & PHONE_PAD_R3)) {
            play.confirm = 0;
            show_tools(NULL);
        } else leave_tools(now);
        return;
    }
    int dy = !!(edges & PHONE_PAD_DOWN) - !!(edges & PHONE_PAD_UP);
    int dx = !!(edges & PHONE_PAD_RIGHT) - !!(edges & PHONE_PAD_LEFT);
    if (dx || dy) play.confirm = 0;
    if (dy) {
        play.tool = (play.tool + TOOLS + dy) % TOOLS;
        show_tools(NULL);
        return;
    }
    int select = !!(edges & PHONE_PAD_CROSS);
    if (play.tool >= TOOL_VOLUME) {
        if (!dx && !select) return;
        change_preference(play.tool == TOOL_SPEED ? SPEED : dx ? VOLUME : MUTE, dx ? dx : 1);
        show_tools(phone.notice);
        return;
    }
    int write = !!(edges & PHONE_PAD_SQUARE);
    if (!write && !select) {
        if (dx) show_tools(NULL);
        return;
    }
    if (!ps5_state_available()) return show_tools(ps5_state_error());
    if (write && !play.tool) return show_tools("Use slots 1 to 3 for manual saves.");
    int exists = ps5_state_exists(play.tool);
    if (!write && !exists) return show_tools("There is no save in this slot.");
    int action = write ? 1 : 2;
    if (exists && action != play.confirm) {
        play.confirm = action;
        show_tools(NULL);
        return;
    }
    play.confirm = 0;
    if (write) {
        show_tools(ps5_state_save(play.tool) ? ps5_state_error() : "Saved.");
    } else if (ps5_state_load(play.tool)) {
        show_tools(ps5_state_error());
    } else {
        digamma_present_reset();
        play.dirty = play.picture_shown = 0;
        play.next_resume = now + 30;
        update_layout();
        leave_tools(now);
    }
}

static void fast_forward(int enabled)
{
    if (enabled == play.fast) return;
    char message[48];
    snprintf(message, sizeof message, "Fast-forward   %s", speed_label());
    play.fast = enabled;
    play.half_frame = 0;
    set_notice(enabled ? message : "");
    update_audio();
}

/* R3 alone opens tools on release. Compat17 synthesizes R3 from the
 * guide's Triangle button and keeps the existing long-press shortcut. */
static int handle_r3(double now, uint16_t held, uint16_t edges)
{
    if ((edges & PHONE_PAD_R3) && !play.r3) {
        play.r3 = 1;
        play.r3_down = now;
    }
    if (!play.r3) return 0;
    if (held & PHONE_PAD_R3) {
        if (digamma_classic && now - play.r3_down >= .28) fast_forward(1);
        return 0;
    }
    play.r3 = 0;
    if (digamma_classic && play.fast) {
        fast_forward(0);
        return 0;
    }
    play.tools = play.wait_release = 1;
    play.fast = 0;
    play.tool = 1;
    set_notice("");
    update_audio();
    reset_controls();
    show_tools(NULL);
    return 1;
}

static void handle_buttons(double now, uint16_t *held, uint16_t *edges)
{
    uint16_t raw = *held, pressed = *edges;
    *held = digamma_from_phone_pad(raw);
    *edges = digamma_from_phone_pad(pressed);
    int was_help = digamma_help_visible(&play.help);
    int extra = play.system == DIGAMMA_SNES || play.system == DIGAMMA_GENESIS;
    if (digamma_classic) {
        digamma_l3_filter(&play.l3, &play.help, extra, held, edges);
    } else {
        /* Older hosts without Options need R1 for Start. Reserve L1+L3
         * for the cartridge's right shoulder on those hosts only. */
        if ((pressed & PHONE_PAD_L3) && !phone.options && (extra || play.system == DIGAMMA_GBA) &&
            ((raw | pressed) & PHONE_PAD_L1)) {
            play.shifted_l3 = 1;
            play.help.phase = DIGAMMA_L1_WAIT_RELEASE;
        }
        if (!play.shifted_l3) {
            if (!phone.settings[FAST_KEY]) fast_forward(!!(raw & PHONE_PAD_L3));
            else if (pressed & PHONE_PAD_L3) fast_forward(!play.fast);
        }
    }
    digamma_l1_filter(&play.help, now, held, edges);
    int show_help = digamma_help_visible(&play.help);
    if (was_help != show_help) show_overlay(show_help);
    if (show_help && !play.suppress_r1 && (pressed & PHONE_PAD_R1)) {
        change_preference(MUTE, 1);
        show_mute_hint();
        play.suppress_r1 = 1;
    }
    if (play.suppress_r1) {
        play.suppress_r1 = !!(raw & PHONE_PAD_R1);
        *held &= ~DIGAMMA_START;
        *edges &= ~DIGAMMA_START;
    }
    if (digamma_classic) {
        if (phone.settings[BUTTONS] == 1) {
            *held = digamma_square_triangle(*held);
            *edges = digamma_square_triangle(*edges);
        }
        return;
    }
    *held = digamma_game_buttons(*held, raw, play.system, phone.settings[BUTTONS], phone.options, play.shifted_l3);
    *edges = digamma_game_buttons(*edges, pressed, play.system, phone.settings[BUTTONS], phone.options, play.shifted_l3);
    if (!(raw & PHONE_PAD_L3)) play.shifted_l3 = 0;
}

/* The compat17 SDK asks for the next emulation deadline only during play. */
double app_native_deadline(void)
{
    return play.running && !play.tools && !play.wait_release ? play.next_core : 0;
}

static void run_frame_clock(double now, uint16_t held)
{
    const double interval = digamma_frame_seconds();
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
    /* Keep the phone's presentation cadence independent from guest speed.
     * Bound work after a stall to avoid starving pad and visibility updates. */
    if (play.fast) {
        unsigned halves = frames * speeds[phone.settings[SPEED]].halves + play.half_frame;
        play.half_frame = halves & 1;
        frames = halves / 2;
        if (frames > 8) frames = 8;
    }
    play.dirty = 1;
    for (unsigned i = 0; i < frames; ++i) {
        digamma_frame_with_video(held | play.edges, capture && i + 1 == frames);
        play.edges = 0;
    }
    if (!capture) return;
    struct digamma_video video = digamma_pixels();
    int sp = phone.shape == CLAMSHELL;
    int fit = !phone.settings[SCALE] ? PRESENT_INTEGER : sp ? PRESENT_SP_FIT : PRESENT_FIT;
    unsigned scale = fit ? play.scale : sp ? digamma_sp_scale(video) :
        digamma_video_scale(video, play.system, phone.shape == PLAIN ? DIGAMMA_THEME_PLAIN : DIGAMMA_THEME_POCKET_BLACK);
    if (digamma_present_submit(video, play.system, fit, scale)) return;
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
    if (launch.phase != IDLE && now >= launch.until) end_launch();
    if (launch.phase == WAIT_ART && hdw_digamma_wallpaper_ready()) {
        launch.phase = SHOW_ART;
        launch.until = now + 1.0;
    }
    select_output();
    /* phone_int coalesces unchanged values. A late ACK or a page change
     * can make the wallpaper available without a settings event. */
    if (digamma_hd_wallpaper && phone.page != PLAY) menu_style();
    if (phone.page == SETTINGS && !FIXED_SKINS && now >= phone.next_scan) {
        phone.next_scan = now + 1;
        if (refresh_skins(0)) show_settings();
    }
    if (phone.page != PLAY) return;
    /* keep_circle leaves Back to the app. Even an unreadable ROM or a host
     * with no pad feed must have a way out. Keep any error on the caller. */
    if (!play.armed) {
        if (digamma_classic) return; /* Native Circle always leaves this page. */
        if (now >= play.return_after) {
            phone_page(play.back_page);
            play.return_after = now + .5;
        }
        return;
    }
    if (digamma_classic && !phone_live_picture_visible()) {
        if (play.running) {
            suspend_play();
            phone_int(2, 0);
        }
        return;
    }
    if (!phone_live_picture_supported() || !(phone_host_caps() & PH_CAP_PAD)) {
        suspend_play();
        set_notice(digamma_classic ? "Compat17 video or controller unavailable. Circle to go back." :
                                     "Update to official FruitBasket 0.2.5 or later");
        play.armed = 0;
        return;
    }
    if (!digamma_classic && !phone_live_picture_visible()) {
        suspend_play();
        return;
    }
    uint16_t buttons, edges;
    int ready = phone_pad_state(&buttons, &edges);
    /* Keep GTA's accelerator independent of every Digamma release gate,
     * including entry, Game tools and the L1 + R3 exit shortcut. */
    buttons &= ~PHONE_PAD_R2;
    edges &= ~PHONE_PAD_R2;
    if (!ready) {
        buttons = edges = 0;
        if (!play.no_pad_since) play.no_pad_since = now;
        if (now - play.no_pad_since > 5) {
            suspend_play();
            play.armed = 0;
            set_notice("Reconnect the controller and try again.");
            return;
        }
    } else play.no_pad_since = 0;
    if (play.exiting) {
        /* Release the shortcut before the menu can consume it. */
        if (ready && !(buttons & (PHONE_PAD_L1 | PHONE_PAD_R3 | PHONE_PAD_CIRCLE))) {
            suspend_play();
            play.armed = 0;
            set_notice("");
        }
        return;
    }
    if (!play.running) {
        if (!ready || buttons) {
            set_notice(digamma_classic ? "Release the controller buttons to play" :
                       "Release the controller buttons to play. L1 + R3 exits.");
            return;
        }
        set_notice("");
        edges = 0;
        play.running = 1;
        /* A host may restore the Play page without a new page event.
         * Rebuild any guide rows previously occupied by the tools menu. */
        show_controls();
        play.skin_shown = !digamma_classic;
        play.next_core = play.next_send = now;
        play.next_save = now + 5.0;
        play.next_resume = now + 30;
        play.video_credit = 0;
        play.capture_steps = 0;
        play.audio_status = NULL;
        update_layout();
        update_audio();
    }
    if (digamma_classic) {
        int painted = classic_digamma_skin_ready() != 0;
        if (painted != play.skin_shown) {
            play.skin_shown = painted;
            update_layout();
        }
    }
    if (!ready) {
        play.wait_release = 1;
        update_audio();
        if (play.tools) return;
        fast_forward(0);
        play.r3 = 0;
        reset_controls();
    }
    if (play.wait_release) {
        if (!ready || buttons) return;
        play.wait_release = 0;
        edges = 0;
        play.next_core = play.next_send = now;
        update_audio();
    }
    const uint16_t chord = PHONE_PAD_L1 | PHONE_PAD_R3;
    if ((!digamma_classic && ((buttons | edges) & chord) == chord && (edges & chord)) ||
        (play.tools && (edges & PHONE_PAD_CIRCLE))) {
        play.exiting = 1;
        show_overlay(0);
        update_audio();
        return;
    }
    if (play.tools) {
        tool_input(now, buttons, edges);
        return;
    }
    int options = !!(phone_host_caps() & PH_CAP_OPTIONS);
    if (options != phone.options) {
        phone.options = options;
        show_controls();
    }
    /* The compat17 pad has no R3. Only intercept a new Triangle press
     * in the guide, then keep it latched even if Select comes up first. */
    if (digamma_classic && (play.r3 || (digamma_help_visible(&play.help) && (edges & PHONE_PAD_TRIANGLE)))) {
        if (buttons & PHONE_PAD_TRIANGLE) buttons |= PHONE_PAD_R3;
        if (edges & PHONE_PAD_TRIANGLE) edges |= PHONE_PAD_R3;
        buttons &= ~PHONE_PAD_TRIANGLE;
        edges &= ~PHONE_PAD_TRIANGLE;
    }
    if (handle_r3(now, buttons, edges)) return;
    handle_buttons(now, &buttons, &edges);
    play.edges |= edges;
    run_frame_clock(now, buttons);
    if (play.audio_requested && phone.output == OUTPUT_PHONE) digamma_audio_tick(now);
    present_frame(now);
    if (now >= play.next_save) {
        save_battery();
        play.next_save = now + 5.0;
    }
    if (now >= play.next_resume) {
        checkpoint();
        play.next_resume = now + 30.0;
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

#ifdef DIGAMMA_DUAL
/* compat17 has eight host pages. Track the focused system separately so
 * six system tiles can open one browser without losing their own shelves. */
enum {
    EV_DIGAMMA_SYS0 = APP_NEVENTS, EV_DIGAMMA_SYS1, EV_DIGAMMA_SYS2,
    EV_DIGAMMA_SYS3, EV_DIGAMMA_SYS4, EV_DIGAMMA_SYS5,
};
_Static_assert(EV_DIGAMMA_SYS5 - EV_DIGAMMA_SYS0 + 1 == DIGAMMA_SECTION_COUNT, "System tiles");
#include "compat/actions.h"

void classic_event(int event)
{
    static int focused_system;
    if (event >= PHONE_EV_PAGE(0)) {
        switch (event) {
        case PHONE_EV_PAGE(0):
            focused_system = 0;
            /* Compat17 has no SHOWN event. A home notification while
             * already on Home is an open, not Back from an inner page. */
            if (digamma_hd_wallpaper && phone.page == HOME && launch.phase == IDLE)
                begin_launch(phone_now());
            app_event(PHONE_EV_PAGE(HOME));
            break;
        case PHONE_EV_PAGE(1):
            app_event(PHONE_EV_PAGE(PLAY));
            break;
        case PHONE_EV_PAGE(2):
            /* Circle from Play returns to the cartridge's system. */
            app_event(PHONE_EV_PAGE(FIRST_LIBRARY + (phone.page == PLAY ? (int)phone.section : focused_system)));
            break;
        case PHONE_EV_PAGE(3):
            app_event(PHONE_EV_PAGE(SETTINGS));
            break;
        }
        return;
    }
    unsigned id = event & ~PHONE_EV_LEFT;
    if (id >= sizeof compat_actions / sizeof *compat_actions) return;
    int action = compat_actions[id];
    if (action >= EV_DIGAMMA_SYS0 && action <= EV_DIGAMMA_SYS5) {
        if (phone.page == HOME) focused_system = action - EV_DIGAMMA_SYS0;
        return;
    }
    if (PHONE_EV_IS_LEFT(event)) {
        if (phone.page != SETTINGS) return;
        action |= PHONE_EV_LEFT;
    }
    app_event(action);
}
#endif

void app_event(int event)
{
    if (event == PHONE_EV_SHOWN && !digamma_classic) {
        if (launch.phase != IDLE) return;
        if (phone.page == HOME) begin_launch(phone_now());
        else {
            /* Reopening directly into a game should just resume it. */
            launch.phase = WAIT_HOME;
            launch.until = phone_now() + .25;
        }
        return;
    }
    if (event == PHONE_EV_HIDDEN || event == PHONE_EV_GAME) {
        end_launch();
        if (phone.page == PLAY) suspend_play();
        return;
    }
    if (event >= PHONE_EV_PAGE(0) && event < PHONE_EV_PAGE(PAGE_COUNT)) {
        enter_page(event - PHONE_EV_PAGE(0));
        return;
    }
    if (phone.page == PLAY) return;
    if (phone.page == SETTINGS) {
        int left = PHONE_EV_IS_LEFT(event);
        if (left) event &= ~PHONE_EV_LEFT;
        for (size_t i = 0; i < PREF_COUNT; ++i) {
            if (event != preferences[i].action) continue;
            change_preference((enum preference)i, left ? -1 : 1);
            show_settings();
            return;
        }
        return;
    }
    if (event == EV_DIGAMMA_REFRESH) {
        if (phone.page == HOME && launch.phase != IDLE) return;
        phone.focused_row = 0;
        scan_roms();
        if (phone.page == HOME) show_shelves();
        else show_cartridges();
        return;
    }
    if (phone.page == HOME) return;
    for (size_t row = 0; row < ROWS; ++row) {
        if (event != row_events[row]) continue;
        if (!*cartridge_at(row)) return;
        phone.focused_row = row;
        /* Compat17 sends this event on focus, then opens Play on Cross.
         * Upstream sends it on Cross and lets the app open Play. */
        if (!digamma_classic) phone_page(PLAY);
        return;
    }
    struct shelf *shelf = &phone.shelves[phone.section];
    if (event == EV_DIGAMMA_PREV && shelf->first >= ROWS) shelf->first -= ROWS;
    else if (event == EV_DIGAMMA_NEXT && shelf->first + ROWS < shelf->count) shelf->first += ROWS;
    else return;
    phone.focused_row = 0;
    set_notice("");
    show_cartridges();
}

static void shutdown_app(void)
{
    suspend_play();
    save_battery();
    ps5_state_close();
    digamma_close();
    digamma_audio_shutdown();
    digamma_present_shutdown();
}

void app_init(void)
{
    phone_log("Digamma %s, phone interface %s", APP_VERSION,
              digamma_hd_wallpaper ? "compat17 HD + wallpaper" :
              digamma_hd ? "compat17 HD" : digamma_classic ? "compat17" : "upstream");
    if (!make_path(phone.rom_dir, phone_dir(), "roms")) phone.rom_dir[0] = '\0';
    if (!make_path(phone.save_dir, phone_dir(), "saves")) phone.save_dir[0] = '\0';
    mkdir_if_needed(phone.rom_dir);
    mkdir_if_needed(phone.save_dir);
    if (phone.rom_dir[0]) digamma_rom_create_folders(phone.rom_dir);
    phone.settings[SPEAKERS] = SPEAKERS_BOTH - 1;
    phone.settings[VOLUME] = VOLUME_STEPS;
    for (size_t i = 0; i < PREF_COUNT; ++i) read_preference((enum preference)i);
    digamma_audio_volume(volume());
    if (FIXED_SKINS) apply_skin();
    else {
        ps5_skins_init(phone_dir());
        refresh_skins(1);
    }
    set_wallpaper();
    atexit(shutdown_app);
    scan_roms();
    show_shelves();
    if (digamma_classic)
        phone_log("Compat17 library ready, %zu cartridges", phone.library.count);
}
