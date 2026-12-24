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
enum { TOOL_VOLUME = 4, TOOL_SPEED, TOOLS, VOLUME_STEPS = 20 };
enum { PANEL, CLAMSHELL, PLAIN };
enum { BUILTINS = sizeof skin_names / sizeof *skin_names, STYLES = sizeof wallpapers / sizeof *wallpapers };
static const char *const styles[] = {"iPhone", "iPhone Dark", "Liquid Glass", "Liquid Glass Dark",
                                    "Golden Hour", "Vice Pink", "Golden Hour Dark", "Vice Pink Dark"};
_Static_assert(STYLES == sizeof styles / sizeof *styles && BUILTINS == 17, "PS5 artwork order");
enum preference { THEME, SCALE, VIDEO, BUTTONS, MUTE, SPEAKERS, STYLE, SPEED, FAST_KEY, VOLUME, ICON, CONTROL_LOCK, PREF_COUNT };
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
    [ICON] = {EV_DIGAMMA_ICON, "app-icon", STYLES + 1},
    [CONTROL_LOCK] = {EV_DIGAMMA_LOCK, "control-lock", 2},
};
static const int row_events[ROWS] = {
    EV_DIGAMMA_CART0, EV_DIGAMMA_CART1, EV_DIGAMMA_CART2, EV_DIGAMMA_CART3, EV_DIGAMMA_CART4,
};
static const char *const system_titles[DIGAMMA_SECTION_COUNT] = {
    "Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "Super Nintendo", "Sega Genesis",
};
static const char *const setting_labels[PREF_COUNT][4] = {
    [SCALE] = {"Integer", "Fit"},
    [VIDEO] = {"30 FPS", "Native"},
    [BUTTONS] = {"Standard", "Square/Triangle", "X/O swapped"},
    [SPEAKERS] = {"TV", "Controller", "Both", "None"},
    [FAST_KEY] = {"Hold", "Toggle"},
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
    int audio_ready, options;
    char recent[DIGAMMA_ROM_KEY_MAX + 1], custom[256];
    double next_scan;
    int shape;
    int page;
} phone;

/* The SDK can announce visibility before or after the home page. */
static struct {
    enum { IDLE, WAIT_HOME, SHOW_ART } phase;
    double until;
} launch;

static struct {
    enum digamma_system system;
    struct digamma_l1_input help;
    double next_core, next_send, next_save, next_audio_log, video_credit;
    unsigned capture_steps, scale;
    uint16_t edges;
    int armed, running, audio_requested, picture_shown, skin_shown, suppress_r1;
    int tools, tool, confirm, fast, wait_release, r3, dirty;
    int back_page, exiting, half_frame, shifted_l3;
    double repeat, next_resume, return_after, no_pad_since;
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

/* Slot 4 also gates the phone's navigation. Game messages use text 5
 * directly, so a fast-forward or save notice must not unlock the menu. */
static void publish_input_mode(void)
{
    int locked = phone.page == PLAY && play.running && phone.settings[CONTROL_LOCK];
    phone_int(4, locked ? 3 : launch.phase == SHOW_ART ? 2 : phone.notice[0] != 0);
}

static void set_notice(const char *message)
{
    snprintf(phone.notice, sizeof phone.notice, "%s", message);
    phone_text(5, message[0] ? phone.notice : " ");
    publish_input_mode();
}

static void show_name(int field, const char *name)
{
    char title[DIGAMMA_ROM_NAME_MAX + 32];
    size_t len = 0;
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

/* Slot 6 carries the guide or tools in Play and the menu style elsewhere. */
static void show_overlay(int overlay)
{
    phone_int(6, overlay);
}

static void update_layout(void)
{
    unsigned mode = play.skin_shown ? 100 + 10*phone.shape : 0;
    if (play.picture_shown) mode += phone.settings[SCALE] ? 5 : play.scale;
    phone_int(2, (int32_t)mode);
}

static void show_shelves(void)
{
    const char *resume = phone.loaded[0] ? phone.loaded : phone.recent;
    for (int i = 0; i < DIGAMMA_SECTION_COUNT; ++i) {
        char count[32];
        size_t games = phone.shelves[i].count + phone.library.omitted_by_section[i];
        snprintf(count, sizeof count, "%zu %s", games, games == 1 ? "game" : "games");
        phone_text(i == DIGAMMA_SECTION_GENESIS ? 6 : i, count);
    }
    if (*resume) show_name(7, resume);
    phone_int(1, *resume != 0);
}

static unsigned volume(void)
{
    return phone.settings[MUTE] ? 0 : 5 * phone.settings[VOLUME];
}

static const char *speed_label(void) { return speeds[phone.settings[SPEED]].label; }

static void menu_style(void)
{
    show_overlay((int)phone.settings[STYLE]);
}

static void set_wallpaper(void)
{
    phone_picture(PIC_WALLPAPER, wallpapers[phone.settings[STYLE]], sizeof wallpapers[0]);
    menu_style();
}

static void end_launch(void)
{
    if (launch.phase == IDLE) return;
    launch.phase = IDLE;
    publish_input_mode();
}

static void begin_launch(double now)
{
    launch.phase = SHOW_ART;
    launch.until = now + 1.0;
    publish_input_mode();
}

static int apply_skin(void)
{
    _Static_assert(PIC_SHELL8 - PIC_SHELL0 + 1 == PS5_SKIN_TILES &&
                   sizeof shells[0] == PS5_SKIN_TILES * 16384, "PS5 skin layout");
    static uint8_t custom[PS5_SKIN_TILES][16384], custom_lid[65536];
    const uint8_t *lid = NULL;
    unsigned i = phone.settings[THEME];
    const uint8_t (*tiles)[16384] = shells[0];
    int valid = 1;
    phone.shape = PANEL;
    if (i < BUILTINS) {
        tiles = shells[i];
        phone.shape = i == 7 ? CLAMSHELL : i == 2 ? PLAIN : PANEL;
        if (phone.shape == CLAMSHELL) lid = sp_lid;
    } else {
        int shape = ps5_skin_decode(i - BUILTINS, custom, custom_lid);
        if (shape < 0) {
            valid = 0;
            set_notice("Cannot display this PNG. Using Pocket Black.");
        } else {
            tiles = custom;
            phone.shape = shape;
            if (shape == CLAMSHELL) lid = custom_lid;
        }
    }
    /* Reset to the registered black bezel on every return from SP, including
     * a failed PNG decode. Neither deck nor lid needs a per-frame upload. */
    if (phone_picture(PIC_LID, lid, lid ? sizeof sp_lid : 0)) {
        set_notice("Skin unavailable. Gameplay is still available.");
        return 0;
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
    phone_text(0, name);
    for (int k = SCALE; k <= BUTTONS; ++k)
        phone_text(k, setting_labels[k][phone.settings[k]]);
    phone_text(4, setting_labels[SPEAKERS][phone.settings[MUTE] ? 3 : phone.settings[SPEAKERS]]);
    phone_text(6, setting_labels[FAST_KEY][phone.settings[FAST_KEY]]);
    phone_text(7, styles[phone.settings[STYLE]]);
    phone_text(8, speed_label());
    snprintf(text, sizeof text, "%u%%", volume());
    phone_text(9, text);
    phone_int(0, phone.settings[ICON]);
    phone_int(1, 100);
    /* Settings shares its preview shape slot with the control lock label.
     * Keep the existing 0..2 values for the default (locked) profile. */
    int shape = phone.shape == PLAIN ? 0 : phone.shape == CLAMSHELL ? 2 : 1;
    phone_int(2, shape + (phone.settings[CONTROL_LOCK] ? 0 : 4));
    phone_int(5, volume());
}

static void show_cartridges(void)
{
    struct shelf *shelf = &phone.shelves[phone.section];
    size_t rows = shelf->count - shelf->first;
    if (rows > ROWS) rows = ROWS;
    for (size_t i = 0; i < ROWS; ++i) {
        const char *name = i < rows ? phone.library.names[shelf->items[shelf->first + i]] : "";
        show_name((int)i, name);
    }
    phone_int(0, (int32_t)rows);
    phone_int(1, 0);
    phone_text(7, system_titles[phone.section]);
    if (phone.notice[0]) return;

    char text[96];
    const char *suffix = phone.library.omitted_by_section[phone.section] ? " indexed" : "";
    if (shelf->count == 1)
        snprintf(text, sizeof text, "1 game%s", suffix);
    else if (rows)
        snprintf(text, sizeof text, "Games %zu–%zu of %zu%s", shelf->first + 1, shelf->first + rows,
                 shelf->count, suffix);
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

/* Stay silent if the host mixer disappears. Never take the radio's port. */
static void select_output(void)
{
    enum digamma_output output = OUTPUT_PHONE;
    enum digamma_speakers speakers = SPEAKERS_TV + phone.settings[SPEAKERS];
    int ready = !!(phone_host_caps() & PH_CAP_AUDIO);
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
static int store(enum preference option)
{
    char path[DIGAMMA_PATH_CAP], value[264];
    if (!make_path(path, phone_dir(), preferences[option].file)) return -1;
    int n = option == THEME && phone.custom[0]
        ? snprintf(value, sizeof value, "png:%s", phone.custom)
        : snprintf(value, sizeof value, "%u", phone.settings[option]);
    return digamma_replace_save(path, (const uint8_t *)value, (size_t)n);
}

static void read_preference(enum preference option)
{
    char path[DIGAMMA_PATH_CAP], value[264];
    if (!make_path(path, phone_dir(), preferences[option].file)) return;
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
    if (option == THEME && n > 4 && n - 4 < sizeof phone.custom && !strncmp(value, "png:", 4)) {
        strcpy(phone.custom, value + 4);
        return;
    }
    if (n > 2 || strspn(value, "0123456789") != n) return;
    unsigned index = (unsigned)atoi(value);
    if (legacy_buttons && index < 4) index &= 1;
    if (index < preferences[option].choices && (option != VOLUME || index)) phone.settings[option] = index;
}

static void change_preference(enum preference setting, int step)
{
    int failed = 0;
    set_notice("");
    if (setting == MUTE && phone.page == SETTINGS) {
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
        if (setting == THEME) count += ps5_skins_count();
        int i = ((int)phone.settings[setting] + count + step) % count;
        if (setting == SPEED) {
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
    phone_text(2, phone.settings[MUTE] ? "L1 + R1 Unmute audio" : "L1 + R1 Mute audio");
}

static void show_controls(void)
{
    const int alt = phone.settings[BUTTONS] == 1, swap = phone.settings[BUTTONS] == 2;
    int genesis = play.system == DIGAMMA_GENESIS;
    int snes = play.system == DIGAMMA_SNES;
    char text[120];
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
    if (was_running) publish_input_mode();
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
    if (next == HOME) {
        show_shelves();
        if (launch.phase == WAIT_HOME && phone_now() < launch.until)
            begin_launch(phone_now());
    } else if (next == SETTINGS) {
        select_output();
        refresh_skins(1);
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
        show_name(0, key);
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

static void show_tools(const char *message)
{
    static uint8_t tile[128*128*4], preview[PS5_STATE_WIDTH*PS5_STATE_HEIGHT*4], packed[16384];
    char text[96], stamp[20];
    phone_int(0, play.tool);
    phone_int(1, 100);
    phone_int(5, volume());
    memset(tile, 0, sizeof tile);
    for (int i = 0; i <= 3; ++i) {
        int filled = !ps5_state_preview(i, i == play.tool ? preview : NULL, stamp, sizeof stamp);
        const char *value = filled ? stamp : ps5_state_available() ? "Empty" : "Unavailable";
        phone_text(6+i, value);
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
    snprintf(text, sizeof text, "%u%%", volume());
    phone_text(2, text);
    phone_text(3, speed_label());
    phone_text(4, play.confirm ?  "Triangle   Cancel~n~R3   Resume" :
                "D-pad   Navigate or adjust~n~Triangle or R3   Resume     Circle   Exit game");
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

/* R3 alone opens tools on release. */
static int handle_r3(uint16_t held, uint16_t edges)
{
    if (edges & PHONE_PAD_R3) play.r3 = 1;
    if (!play.r3 || (held & PHONE_PAD_R3)) return 0;
    play.r3 = 0;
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
    *held = digamma_game_buttons(*held, raw, play.system, phone.settings[BUTTONS], phone.options, play.shifted_l3);
    *edges = digamma_game_buttons(*edges, pressed, play.system, phone.settings[BUTTONS], phone.options, play.shifted_l3);
    if (!(raw & PHONE_PAD_L3)) play.shifted_l3 = 0;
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
    select_output();
    if (phone.page == SETTINGS && now >= phone.next_scan) {
        phone.next_scan = now + 1;
        if (refresh_skins(0)) show_settings();
    }
    if (phone.page != PLAY) return;
    /* keep_circle leaves Back to the app. Even an unreadable ROM or a host
     * with no pad feed must have a way out. Keep any error on the caller. */
    if (!play.armed) {
        if (now >= play.return_after) {
            phone_page(play.back_page);
            play.return_after = now + .5;
        }
        return;
    }
    if (!phone_live_picture_supported() || !(phone_host_caps() & PH_CAP_PAD)) {
        suspend_play();
        set_notice("Update to official FruitBasket 0.2.9 or later");
        play.armed = 0;
        return;
    }
    if (!phone_live_picture_visible()) {
        suspend_play();
        return;
    }
    digamma_confirm_tiles();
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
            set_notice("Release the controller buttons to play. L1 + R3 exits.");
            return;
        }
        edges = 0;
        play.running = 1;
        set_notice("");
        /* A host may restore the Play page without a new page event.
         * Rebuild any guide rows previously occupied by the tools menu. */
        show_controls();
        play.skin_shown = 1;
        play.next_core = play.next_send = now;
        play.next_save = now + 5.0;
        play.next_resume = now + 30;
        play.video_credit = 0;
        play.capture_steps = 0;
        play.audio_status = NULL;
        update_layout();
        update_audio();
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
    if ((((buttons | edges) & chord) == chord && (edges & chord)) ||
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
    if (handle_r3(buttons, edges)) return;
    handle_buttons(now, &buttons, &edges);
    play.edges |= edges;
    /* Keep the 30 s checkpoint off the 5 s battery save tick when
     * there's a quiet moment just before the usual deadline. */
    if (play.running && play.audio_requested &&
        play.next_resume > now && play.next_resume - now < 0.050 &&
        play.next_core - now > 0.008 && play.next_send - now > 0.005 &&
        play.next_save > now && play.next_audio_log > now)
        play.next_resume = now;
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

void app_event(int event)
{
    if (event == PHONE_EV_SHOWN) {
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
        phone_page(PLAY);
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
    phone_log("Digamma %s, phone interface upstream", APP_VERSION);
    if (!make_path(phone.rom_dir, phone_dir(), "roms")) phone.rom_dir[0] = '\0';
    if (!make_path(phone.save_dir, phone_dir(), "saves")) phone.save_dir[0] = '\0';
    mkdir_if_needed(phone.rom_dir);
    mkdir_if_needed(phone.save_dir);
    if (phone.rom_dir[0]) digamma_rom_create_folders(phone.rom_dir);
    phone.settings[SPEAKERS] = SPEAKERS_BOTH - 1;
    phone.settings[VOLUME] = VOLUME_STEPS / 2;
    phone.settings[CONTROL_LOCK] = 1;
    for (size_t i = 0; i < PREF_COUNT; ++i) read_preference((enum preference)i);
    _Static_assert(sizeof launcher_icons == STYLES * 65536 &&
                   sizeof launch_displays == STYLES * 65536, "One icon and splash per style");
    unsigned style = phone.settings[STYLE], pin = phone.settings[ICON];
    digamma_startup_art(launcher_icons[pin ? pin - 1 : style], launch_displays[style]);
    digamma_audio_volume(volume());
    ps5_skins_init(phone_dir());
    refresh_skins(1);
    set_wallpaper();
    atexit(shutdown_app);
    scan_roms();
    show_shelves();
}
