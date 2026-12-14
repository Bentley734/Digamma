/* Windows Digamma application. SPDX-License-Identifier: GPL-3.0-or-later */
#define DIGAMMA_PLAYER
#include "ui.h"
#include "digamma_controls.h"
#include "retro.h"
#include "save_file.h"
#include "sound.h"
#include "states.h"
#include "skins.h"
#include "vodka/quiet_pad.h"

#include <windows.h>
#include <xinput.h>
#include <direct.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

enum {
    CONFIRM = 1 << 16, BACK = 1 << 17, REFRESH = 1 << 18, HELP = 1 << 19,
    TOGGLE_AUDIO = 1 << 20, EXIT_APP = 1 << 21,
    PAD_L3 = 1 << 22, PAD_R3 = 1 << 23, PAD_LT = 1 << 24,
    PAD_X = 1 << 25, PAD_Y = 1 << 26, PAD_LB = 1 << 27, PAD_RB = 1 << 28,
    PAD_PROFILE = PAD_X | PAD_Y | PAD_LB | PAD_RB | PAD_LT,
    OPEN_TOOLS = 1u << 30, FAST_FORWARD = 1u << 31
};

static struct ui ui;
static struct digamma_rom_library library;
static char root[DIGAMMA_PATH_CAP], roms[DIGAMMA_PATH_CAP], saves[DIGAMMA_PATH_CAP];
static char settings[DIGAMMA_PATH_CAP];
static HANDLE lock;
static int initialized, visible, armed, dirty, audio, previous_page;
static unsigned previous, edges;
static double next_frame, next_save, next_video, repeat;
static int pad_chord, genesis_pad;
static enum { R3_IDLE, R3_PENDING, R3_FAST } r3;
static double r3_down;
static unsigned pad_wait_release;
static double hint_until;
static const uint8_t choices[PREF_COUNT] = {SKIN_COUNT, 2, 2, 2, 2, 2, MENU_STYLES, 2, 3, VOLUME_STEPS+1};
static double next_resume, feedback_until, tools_repeat;
static int state_dirty;
static double next_skin_scan;
static double next_pad_scan;
/* Keep the legacy byte profile for built-ins. The sorted position of a PNG
 * is transient, so custom profiles store the filename stem in UTF-16. */
struct custom_profile_v1 {
    uint8_t prefs[7], version;
    wchar_t name[MAX_PATH];
};
struct custom_profile_v2 {
    uint8_t prefs[8], version;
    wchar_t name[MAX_PATH];
};
struct custom_profile {
    uint8_t prefs[PREF_COUNT], version;
    wchar_t name[MAX_PATH];
};
static wchar_t preferred_skin[MAX_PATH];

static void refresh_skins(double now, int force)
{
    if (pc_skins_scan(force)) dirty = 1;
    if (preferred_skin[0]) ui.prefs[THEME] = pc_skin_find(preferred_skin);
    next_skin_scan = now + 0.8;
}

static void notice(const char *message)
{
    snprintf(ui.notice, sizeof ui.notice, "%s", message);
    dirty = 1;
}

static void scan(void)
{
    memset(ui.counts, 0, sizeof ui.counts);
    ui.recent[0] = 0;
    if (digamma_rom_scan(&library, roms)) {
        library.count = 0;
        notice("Can't read the roms folder.");
        return;
    }
    char key[DIGAMMA_ROM_KEY_MAX+1] = {0};
    int recent = !pc_state_recent(root,key,sizeof key,&ui.recent_retro);
    for (size_t i = 0; i < library.count; ++i) {
        ++ui.counts[digamma_rom_section(library.names[i])];
        if (recent && !strcmp(key,library.names[i])) strcpy(ui.recent,library.names[i]);
    }
    if (ui.page == HOME && !ui.loaded[0] && !ui.recent[0] && ui.cursor > SYSTEMS) ui.cursor = SYSTEMS;
    if (library.omitted) notice("Library full. Only the first 256 cartridges are listed.");
}

static void open_shelf(int section)
{
    ui.page = LIBRARY;
    ui.section = section;
    ui.cursor = ui.first = 0;
    int n = 0;
    for (size_t i = 0; i < library.count; ++i)
        if ((int)digamma_rom_section(library.names[i]) == section) ui.games[n++] = library.names[i];
}

static void load_preferences(void)
{
    /* Read once. Old custom profiles place the version byte immediately
     * after their last option. Never interpret that byte as a new setting. */
    ui.prefs[VOLUME] = VOLUME_STEPS;
    FILE *file = fopen(settings,"rb");
    if (!file) return;
    union {
        struct custom_profile_v1 v1;
        struct custom_profile_v2 v2;
        struct custom_profile v3;
        uint8_t bytes[sizeof(struct custom_profile)+1];
    } data = {0};
    size_t size = fread(data.bytes,1,sizeof data.bytes,file);
    int failed = ferror(file);
    fclose(file);
    if (failed) return;
    const wchar_t *name = NULL;
    if (size == sizeof data.v1 && data.v1.version == 1) {
        size = sizeof data.v1.prefs;
        name = data.v1.name;
    } else if (size == sizeof data.v2 && data.v2.version == 2) {
        size = sizeof data.v2.prefs;
        name = data.v2.name;
    } else if (size == sizeof data.v3 && data.v3.version == 3) {
        size = sizeof data.v3.prefs;
        name = data.v3.name;
    } else if (size != 6 && size != 7 && size != 8 && size != PREF_COUNT) return;
    if (name && !name[MAX_PATH-1]) wcscpy(preferred_skin,name);
    for (size_t i = 0; i < size; ++i)
        if (data.bytes[i] < choices[i]) ui.prefs[i] = data.bytes[i];
    if (!ui.prefs[VOLUME]) ui.prefs[VOLUME] = VOLUME_STEPS;
    if (preferred_skin[0]) refresh_skins(0,0);
}

static int init(void)
{
    extern IMAGE_DOS_HEADER __ImageBase;
    DWORD n = GetModuleFileNameA((HMODULE)&__ImageBase, root, sizeof root);
    if (!n || n >= sizeof root - 32) return 0;
    char *slash = strrchr(root, '\\');
    if (!slash) return 0;
    *slash = 0;
    snprintf(roms, sizeof roms, "%s\\roms", root);
    snprintf(saves, sizeof saves, "%s\\saves", root);
    snprintf(settings, sizeof settings, "%s\\preferences.bin", root);
    _mkdir(roms);
    digamma_rom_create_folders(roms);
    _mkdir(saves);
    char file[DIGAMMA_PATH_CAP];
    snprintf(file, sizeof file, "%s\\system", root);
    _mkdir(file);
    if (!view_init()) return 0;
    preferred_skin[0] = 0;
    next_skin_scan = 0;
    ui.phone_host = GetModuleHandleW(L"Digamma.dll") != NULL;
    next_pad_scan = 0;

    /* The desktop player and VODKA can share a library, never a save writer. */
    snprintf(file, sizeof file, "%s\\player.lock", saves);
    lock = CreateFileA(file, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (lock == INVALID_HANDLE_VALUE) {
        notice("Close the other Digamma player and check the saves folder.");
    } else {
        load_preferences();
        pc_sound_volume(volume_level(&ui));
        scan();
    }
    initialized = 1;
    return 1;
}

static int save(void)
{
    if (ui.loaded[0] && (ui.retro ? pc_retro_save() : digamma_save())) {
        notice("Save failed. Check the saves folder before switching games.");
        return 0;
    }
    return 1;
}

static void sound(int on)
{
    if (on == audio) return;
    if (on && !pc_sound_start()) {
        notice("Windows audio unavailable. Playing silently.");
        return;
    }
    audio = on;
    digamma_audio_sink sink = on ? pc_sound_feed : NULL;
    if (ui.retro) pc_retro_set_audio(sink);
    else digamma_set_audio_sink(sink);
    if (!on) pc_sound_stop();
}

static void unload(void)
{
    sound(0);
    pc_state_close();
    state_dirty = 0;
    if (ui.retro) pc_retro_close();
    else digamma_close();
    ui.loaded[0] = 0;
    ui.retro = 0;
}

static int load(const char *key, int resume)
{
    if (!strcmp(key, ui.loaded)) return 1;
    char rom[DIGAMMA_PATH_CAP], battery[DIGAMMA_PATH_CAP];
    const char *name = digamma_rom_basename(key);
    if (digamma_rom_path(rom, roms, key, "") || digamma_rom_path(battery, saves, name, ".srm")) {
        notice("Cartridge path too long.");
        return 0;
    }
    if (!save()) return 0;
    unload();
    int result = -1;
    if (resume ? ui.recent_retro : !ui.prefs[BACKEND])
        result = pc_retro_load(root, rom, battery, digamma_rom_section(key));
    if (resume && ui.recent_retro && result < 0) {
        notice("Quick Resume needs the original core. You can still open the game from its library.");
        return 0;
    }
    if (result > 0) {
        notice(pc_retro_error());
        pc_retro_close();
        return 0;
    }
    if (result < 0) {
        /* Different backends may have incompatible battery formats. */
        if (digamma_rom_path(battery, saves, name, ".sav")) return 0;
        enum digamma_system system = digamma_rom_system(key);
        result = digamma_load(system, rom, battery);
        if (result) {
            notice(digamma_load_message(system, result));
            return 0;
        }
        if (!resume && !ui.prefs[BACKEND]) notice("Preferred core unavailable. Using the built-in core.");
    } else ui.retro = 1;
    int status = pc_state_open(root,key,rom,ui.retro);
    if (resume && (status || pc_state_load(0))) {
        notice(pc_state_error());
        unload();
        return 0;
    }
    strcpy(ui.loaded, key);
    return 1;
}

static void focus_play(double now)
{
    armed = ui.help = edges = 0;
    ui.tools = ui.confirm = ui.fast = 0;
    ui.feedback[0] = 0;
    ui.pad_shortcuts = pad_chord = 0;
    r3 = R3_IDLE;
    pad_wait_release = 0;
    /* Resume can follow browsing a different system's shelf. */
    genesis_pad = digamma_rom_section(ui.loaded) == DIGAMMA_SECTION_GENESIS;
    ui.pad_hint = ui.pad;
    hint_until = ui.pad ? now + 3.0 : 0;
    next_frame = next_video = now;
    next_save = now + 5;
    next_resume = now + 30;
    dirty = 1;
}

static void checkpoint(void)
{
    if (!state_dirty || !pc_state_available()) return;
    if (pc_state_save(0)) notice(pc_state_error());
    else state_dirty = 0;
}

static void pause_game(void)
{
    sound(0);
    checkpoint();
    if (!ui.retro) save();
    else if (pc_retro_suspend()) notice("Could not save this cartridge on pause.");
}

static void suspend(void)
{
    quiet_pad(PAD_NORMAL,0);
    next_pad_scan = 0;
    if (ui.page == PLAY && visible) pause_game();
    armed = ui.help = edges = 0;
    visible = 0;
}

void digamma_shutdown(void)
{
    if (!initialized) return;
    suspend();
    if (ui.page != PLAY) save();
    unload();
    if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
    view_destroy();
    initialized = previous = 0;
    ui = (struct ui){0};
}

static void store_preferences(void)
{
    struct custom_profile profile = {.version = 3};
    memcpy(profile.prefs,ui.prefs,PREF_COUNT);
    if (preferred_skin[0]) {
        profile.prefs[THEME] = SKIN_BLACK;
        wcscpy(profile.name,preferred_skin);
    }
    if (digamma_replace_save(settings,(const uint8_t *)&profile,
                             preferred_skin[0] ? sizeof profile : sizeof ui.prefs))
        notice("Could not save preferences.");
}

static void adjust_volume(int step)
{
    int level = max(0,min(VOLUME_STEPS,(ui.prefs[MUTE] ? 0 : ui.prefs[VOLUME])+step));
    if (level) ui.prefs[VOLUME] = (uint8_t)level;
    ui.prefs[MUTE] = !level;
    pc_sound_volume(volume_level(&ui));
    store_preferences();
}

static void change(int option, int step)
{
    if (option == BACKEND && ui.loaded[0]) {
        if (!save()) return;
        unload();
        ui.recent[0] = 0;
    }
    int count = option == THEME ? pc_skin_count() : choices[option];
    ui.prefs[option] = (ui.prefs[option] + count + step) % count;
    if (option == THEME) {
        int index = ui.prefs[THEME];
        wcscpy(preferred_skin,index < SKIN_COUNT ? L"" : pc_skin_get(index)->name);
    }
    if (option == MUTE) pc_sound_volume(volume_level(&ui));
    store_preferences();
}

static int menu(unsigned pressed, double now)
{
    if (!pressed) return 0;
    dirty = 1;
    notice("");
    if (pressed & BACK) {
        if (ui.page == HOME) return -1;
        ui.cursor = ui.page == SETTINGS ? SYSTEMS : ui.section;
        ui.page = HOME;
        return 0;
    }
    if (pressed & REFRESH) {
        refresh_skins(now,ui.page == SETTINGS);
        if (ui.page != SETTINGS) scan();
        if (ui.page == LIBRARY) open_shelf(ui.section);
        return 0;
    }
    int count = ui.page == HOME ? SYSTEMS + 1 + (ui.loaded[0] || ui.recent[0]) :
                ui.page == SETTINGS ? OPTIONS : ui.counts[ui.section];
    if (!count) return 0;
    int dy = !!(pressed & DIGAMMA_DOWN) - !!(pressed & DIGAMMA_UP);
    int dx = !!(pressed & DIGAMMA_RIGHT) - !!(pressed & DIGAMMA_LEFT);
    if (ui.page == SETTINGS) {
        for (int row = 0; row < count; ++row) {
            if ((int)option_at_row(row) != ui.cursor) continue;
            ui.cursor = option_at_row((row + count + dy) % count);
            break;
        }
        if (dx && ui.cursor == MUTE) adjust_volume(dx);
        else if (dx || (pressed & CONFIRM)) change(ui.cursor, dx ? dx : 1);
        return 0;
    }
    ui.cursor = (ui.cursor + count + dy) % count;
    if (ui.page == LIBRARY) {
        ui.cursor += dx * ROWS;
        if (ui.cursor < 0) ui.cursor = 0;
        if (ui.cursor >= count) ui.cursor = count - 1;
        ui.first = ui.cursor / ROWS * ROWS;
    }
    if (pressed & CONFIRM) {
        if (ui.page == HOME && ui.cursor < SYSTEMS) open_shelf(ui.cursor);
        else if (ui.page == HOME && ui.cursor == SYSTEMS) {
            refresh_skins(now,0);
            ui.page = SETTINGS;
            ui.cursor = option_at_row(0);
        } else if (ui.page == HOME ? (ui.loaded[0] || (ui.recent[0] && load(ui.recent,1))) :
                                    load(ui.games[ui.cursor],0)) {
            previous_page = ui.page;
            ui.page = PLAY;
            focus_play(now);
        }
    }
    return 0;
}

/* Resolve physical buttons only after handling the shortcut chord. Keyboard
 * bindings and Start / Select arrive as cartridge bits in either profile. */
static unsigned cartridge_input(unsigned keys, int shortcuts, int genesis)
{
    unsigned input = keys & 0xffff;
    if (genesis && !shortcuts) {
        /* Keep the four matching letters and put C and Z on the bumpers. */
        if (keys & PAD_X)  input |= FB_DIGAMMA_L2;
        if (keys & PAD_Y)  input |= FB_DIGAMMA_R2;
        if (keys & PAD_RB) input |= FB_DIGAMMA_TRIANGLE;
        if (keys & PAD_LB) input |= FB_DIGAMMA_L3;
    } else {
        if (keys & PAD_X)  input |= FB_DIGAMMA_TRIANGLE;
        if (keys & PAD_Y)  input |= FB_DIGAMMA_L3;
        if (keys & PAD_LB) input |= FB_DIGAMMA_L2;
        if (keys & PAD_RB) input |= shortcuts ? DIGAMMA_START : FB_DIGAMMA_R2;
        if (shortcuts && (keys & PAD_LT)) input |= FB_DIGAMMA_R2;
    }
    return input;
}

/* The game panel runs under controller lock. Its inputs never reach the
 * cartridge. Wait for every mapped key to come up after closing it. */
static void leave_tools(double now)
{
    ui.tools = ui.confirm = ui.fast = ui.pad_hint = 0;
    ui.feedback[0] = 0;
    armed = previous = edges = 0;
    dirty = 1;
    next_frame = next_video = now;
}

static void game_tools(double now, unsigned keys, unsigned pressed)
{
    unsigned arrows = keys & (DIGAMMA_UP | DIGAMMA_DOWN | DIGAMMA_LEFT | DIGAMMA_RIGHT);
    if (pressed & arrows) tools_repeat = now + .36;
    else if (arrows && now >= tools_repeat) {
        pressed |= arrows;
        tools_repeat = now + .10;
    }
    if (!pressed) return;
    ui.notice[0] = ui.feedback[0] = 0;
    dirty = 1;
    if ((pressed & (OPEN_TOOLS | BACK | DIGAMMA_B)) ||
        (!ui.pad_shortcuts && (pressed & PAD_LT))) {
        if (ui.confirm) ui.confirm = 0;
        else leave_tools(now);
        return;
    }
    int dy = !!(pressed & DIGAMMA_DOWN) - !!(pressed & DIGAMMA_UP);
    int dx = !!(pressed & DIGAMMA_RIGHT) - !!(pressed & DIGAMMA_LEFT);
    if (dy || dx) ui.confirm = 0;
    if (dy) {
        ui.tool = (ui.tool + TOOL_COUNT + dy) % TOOL_COUNT;
        return;
    }
    int select = !!(pressed & (DIGAMMA_A | CONFIRM));
    if (ui.tool == TOOL_VOLUME) {
        if (dx) adjust_volume(dx);
        else if (select || (pressed & TOGGLE_AUDIO)) change(MUTE,1);
        return;
    }
    if (ui.tool == TOOL_SPEED) {
        if (dx || select) change(SPEED,dx ? dx : 1);
        return;
    }
    int write = !!(pressed & (PAD_X | FB_DIGAMMA_L3));
    if (!select && !write) return;
    if (!pc_state_available()) {
        notice(pc_state_error());
        return;
    }
    if (write && ui.tool == SLOT_AUTO) {
        notice("Quick Resume saves automatically. Choose slot 1, 2 or 3 to save by hand.");
        return;
    }
    int exists = pc_state_exists(ui.tool);
    if (!write && !exists) {
        notice("This slot is empty.");
        return;
    }
    int action = write ? 1 : 2;
    if (exists && ui.confirm != action) {
        ui.confirm = action;
        return;
    }
    ui.confirm = 0;
    if (write) {
        if (pc_state_save(ui.tool)) notice(pc_state_error());
        else snprintf(ui.feedback,sizeof ui.feedback,"Saved to slot %d",ui.tool);
    } else {
        if (pc_state_load(ui.tool)) {
            notice(pc_state_error());
            return;
        }
        state_dirty = 0;
        leave_tools(now);
        strcpy(ui.feedback,"State restored");
        feedback_until = now + 1.6;
        next_resume = now + 30;
    }
}

static void play(double now, unsigned keys, unsigned pressed)
{
    /* Keep physical stick clicks distinct from keyboard shortcuts. Both
     * clicks must be released before either can act on its own again. */
    unsigned sticks = keys & (PAD_L3 | PAD_R3);
    pad_wait_release &= keys;
    if (sticks == (PAD_L3 | PAD_R3) && !pad_chord) {
        /* A held R must not turn into Start when the profile changes. */
        unsigned changed = genesis_pad ? PAD_PROFILE : PAD_RB | PAD_LT;
        pad_wait_release = keys & changed;
        edges &= ~changed;
        pad_chord = 1;
        r3 = R3_IDLE;
        ui.pad_shortcuts = !ui.pad_shortcuts;
        hint_until = 0;
        if (ui.tools) {
            leave_tools(now);
            return;
        }
    }
    /* Also teach the shortcut when a keyboard player picks up a pad. */
    if (!hint_until && (ui.pad || pad_chord)) {
        dirty = ui.pad_hint = 1;
        hint_until = now + 3.0;
    }
    if (pad_chord) {
        if (!sticks) pad_chord = 0;
    } else if (!ui.tools) {
        /* Give L3 + R3 priority. Only a short, released click can mean Back. */
        if (pressed & PAD_R3) {
            r3 = R3_PENDING;
            r3_down = now;
        }
        if (r3 == R3_PENDING && now - r3_down >= .28) r3 = R3_FAST;
        if (!(sticks & PAD_R3)) {
            if (r3 == R3_PENDING && ui.pad_shortcuts) pressed |= BACK;
            r3 = R3_IDLE;
        }
        if (ui.pad_shortcuts && (sticks & PAD_L3)) {
            keys |= HELP;
            if (pressed & PAD_LT) {
                pressed |= TOGGLE_AUDIO;
                pad_wait_release |= PAD_LT;
                edges &= ~PAD_LT;
            }
        }
    }
    if (ui.pad_hint && now >= hint_until) {
        ui.pad_hint = 0;
        dirty = 1;
    }
    if (ui.tools) {
        game_tools(now, keys, pressed);
        return;
    }
    if (ui.feedback[0] && now >= feedback_until) {
        ui.feedback[0] = 0;
        dirty = 1;
    }
    if ((pressed & OPEN_TOOLS) || (!ui.pad_shortcuts && !pad_chord && (pressed & PAD_LT))) {
        sound(0);
        r3 = R3_IDLE;
        ui.tools = dirty = 1;
        ui.confirm = ui.help = ui.pad_hint = ui.fast = edges = 0;
        if (ui.tool < SLOT_ONE || ui.tool > SLOT_THREE) ui.tool = SLOT_ONE;
        ui.feedback[0] = ui.notice[0] = 0;
        tools_repeat = now + .36;
        return;
    }
    if (pressed & BACK) {
        notice("");
        pause_game();
        ui.page = previous_page;
        /* A held emulator B must never become a second Back in the library. */
        armed = previous = edges = 0;
        ui.help = ui.pad_hint = ui.pad_shortcuts = 0;
        return;
    }
    int help = !!(keys & HELP);
    int fast = !help && ((keys & FAST_FORWARD) || r3 == R3_FAST);
    if (pressed & TOGGLE_AUDIO) change(MUTE, 1);
    if (ui.help != help || ui.fast != fast || (pressed & TOGGLE_AUDIO)) {
        ui.help = help;
        ui.fast = fast;
        sound(!help && !fast && !ui.prefs[MUTE]);
        edges = 0;
        dirty = 1;
        next_frame = next_video = now;
    }
    if (ui.help) return;
    edges |= pressed & (0xffff | PAD_PROFILE) & ~pad_wait_release;
    if (now - next_frame > 0.15) next_frame = now;
    if (now >= next_frame) {
        unsigned input = cartridge_input((keys | edges) & ~pad_wait_release, ui.pad_shortcuts, genesis_pad);
        if (ui.prefs[SWAP]) {
            unsigned a = input & DIGAMMA_A, b = input & DIGAMMA_B;
            input = (input & ~(DIGAMMA_A | DIGAMMA_B)) | (a ? DIGAMMA_B : 0) | (b ? DIGAMMA_A : 0);
        }
        edges = 0;
        /* Advance a bounded batch per normal frame. Avoid queuing sped-up
         * audio, and let native cores skip rendering intermediate frames. */
        unsigned frames = ui.fast ? fast_factor(&ui) : 1;
        for (unsigned i = 0; i < frames; ++i) {
            if (ui.retro) pc_retro_frame((uint16_t)input);
            else digamma_frame_with_video((uint16_t)input,i+1 == frames);
        }
        state_dirty = 1;
        next_frame += ui.retro ? pc_retro_frame_seconds() : digamma_frame_seconds();
        if (!ui.prefs[VIDEO] || now >= next_video) {
            dirty = 1;
            next_video = now + 0.032;
        }
    }
    if (now >= next_save) {
        save();
        next_save = now + 5;
    }
    if (now >= next_resume) {
        checkpoint();
        next_resume = now + 30;
    }
}

static int down(int vk) { return GetAsyncKeyState(vk) < 0; }

static unsigned gamepad_input(const XINPUT_GAMEPAD *p, enum screen page)
{
    const WORD b = p->wButtons;
    unsigned pad = 0;
    /* Stick motion must not navigate, steer, or block the release gate. */
    if (b & XINPUT_GAMEPAD_DPAD_UP)    pad |= DIGAMMA_UP;
    if (b & XINPUT_GAMEPAD_DPAD_DOWN)  pad |= DIGAMMA_DOWN;
    if (b & XINPUT_GAMEPAD_DPAD_LEFT)  pad |= DIGAMMA_LEFT;
    if (b & XINPUT_GAMEPAD_DPAD_RIGHT) pad |= DIGAMMA_RIGHT;
    if (b & XINPUT_GAMEPAD_A) pad |= page == PLAY ? DIGAMMA_A : DIGAMMA_A | CONFIRM;
    if (b & XINPUT_GAMEPAD_B) pad |= page == PLAY ? DIGAMMA_B : BACK;
    if (b & XINPUT_GAMEPAD_X) pad |= page == PLAY ? PAD_X : FB_DIGAMMA_TRIANGLE;
    if (b & XINPUT_GAMEPAD_Y) pad |= page == PLAY ? PAD_Y : REFRESH;
    if (b & XINPUT_GAMEPAD_LEFT_SHOULDER) pad |= page == PLAY ? PAD_LB : FB_DIGAMMA_L2;
    if (b & XINPUT_GAMEPAD_RIGHT_SHOULDER) pad |= page == PLAY ? PAD_RB : DIGAMMA_START;
    if (b & XINPUT_GAMEPAD_START) pad |= DIGAMMA_START;
    if (b & XINPUT_GAMEPAD_BACK) pad |= DIGAMMA_SELECT;
    if (b & XINPUT_GAMEPAD_RIGHT_THUMB) pad |= page == PLAY ? PAD_R3 : BACK;
    if (b & XINPUT_GAMEPAD_LEFT_THUMB) pad |= page == PLAY ? PAD_L3 : HELP;
    if (p->bLeftTrigger >= 150) pad |= page == PLAY ? PAD_LT : TOGGLE_AUDIO;
    return pad;
}

/* Only inputs we blocked need to be released before restoring the phone.
 * RT belongs to GTA, even during menus, tools and controller handoff. */
static int buttons_held(const XINPUT_GAMEPAD *p)
{
    return p->wButtons != 0 || p->bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
}

static unsigned controls(int *pad_held)
{
    static const struct { int vk; unsigned action; } bindings[] = {
        {VK_UP, DIGAMMA_UP}, {VK_DOWN, DIGAMMA_DOWN}, {VK_LEFT, DIGAMMA_LEFT},
        {VK_RIGHT, DIGAMMA_RIGHT}, {'Z', DIGAMMA_A}, {'X', DIGAMMA_B},
        {'A', FB_DIGAMMA_TRIANGLE}, {'S', FB_DIGAMMA_L3}, {'Q', FB_DIGAMMA_L2},
        {'W', FB_DIGAMMA_R2}, {VK_RETURN, DIGAMMA_START | CONFIRM},
        {VK_SHIFT, DIGAMMA_SELECT}, {VK_BACK, BACK}, {'R', REFRESH},
        {VK_F1, HELP}, {'M', TOGGLE_AUDIO}, {VK_ESCAPE, EXIT_APP},
        {VK_F2, OPEN_TOOLS}, {VK_TAB, FAST_FORWARD}
    };
    unsigned keys = 0, pad = 0;
    for (size_t i = 0; i < sizeof bindings / sizeof *bindings; ++i)
        if (down(bindings[i].vk)) keys |= bindings[i].action;

    XINPUT_STATE state;
    *pad_held = 0;
    if (!XInputGetState(0, &state)) {
        pad = gamepad_input(&state.Gamepad, ui.page);
        *pad_held = buttons_held(&state.Gamepad);
    }
    if ((pad || keys) && ui.pad != !!pad) {
        ui.pad = !!pad;
        dirty = 1;
    }
    return keys | pad;
}

static int tick(double now, unsigned held, const uint8_t **frame)
{
    if (!visible) {
        visible = dirty = 1;
        armed = previous = 0;
        if (ui.page == PLAY) focus_play(now);
        if (ui.page == SETTINGS) next_skin_scan = 0;
    }
    if (ui.page == SETTINGS && now >= next_skin_scan) refresh_skins(now,0);
    if (!armed && !held) {
        armed = 1;
        if (ui.page == PLAY) {
            next_frame = next_video = now;
            sound(!ui.prefs[MUTE]);
        }
    }
    if (armed) {
        unsigned pressed = held & ~previous;
        previous = held;
        if ((pressed & EXIT_APP) || (lock == INVALID_HANDLE_VALUE && (pressed & BACK))) return -1;
        if (lock != INVALID_HANDLE_VALUE) {
            if (ui.page == PLAY) play(now, held, pressed);
            else {
                unsigned arrows = held & (DIGAMMA_UP | DIGAMMA_DOWN | DIGAMMA_LEFT | DIGAMMA_RIGHT);
                if (pressed & arrows) repeat = now + 0.36;
                else if (arrows && now >= repeat) {
                    pressed |= arrows;
                    repeat = now + 0.11;
                }
                if (menu(pressed, now) < 0) return -1;
            }
        }
    }
    if (!dirty) return 0;
    dirty = 0;
    struct digamma_video video = {0};
    if (ui.page == PLAY) video = ui.retro ? pc_retro_pixels() : digamma_pixels();
    *frame = view_draw(&ui, video);
    int result = ui.page == PLAY && (!ui.pad_shortcuts || ui.tools) ? FRAME_PAD_LOCKED : 1;
    return result;
}

static enum pad_route controller_route(void)
{
    if (ui.page != PLAY || (ui.pad_shortcuts && !ui.tools)) return PAD_NORMAL;
    if (ui.tools) return PAD_QUIET;
    return ui.prefs[GTA_STICKS] ? PAD_STICKS : PAD_QUIET;
}

int digamma_update(int show, const uint8_t **frame)
{
    if (!show || !frame) {
        if (visible) suspend();
        return 0;
    }
    if (!initialized && !init()) return -1;
    LARGE_INTEGER counter, frequency;
    QueryPerformanceCounter(&counter);
    QueryPerformanceFrequency(&frequency);
    double now = (double)counter.QuadPart / frequency.QuadPart;
    int pad_held;
    int result = tick(now, controls(&pad_held), frame);
    if (result < 0) suspend();
    else if (ui.phone_host) {
        /* Apply the profile even on polls without a frame. On unlock, wait
         * for release so a held button cannot click the phone underneath. */
        enum pad_route route = controller_route();
        if (route == PAD_NORMAL || now >= next_pad_scan) {
            quiet_pad(route,pad_held);
            next_pad_scan = route == PAD_NORMAL ? 0 : now+0.25;
        }
    }
    return result;
}
