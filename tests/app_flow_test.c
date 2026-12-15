#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "app_gen.h"
#include "audio.h"
#include "frame.h"
#include "phone.h"
#include "proto.h"
#include "ps5_art.h"
#include "ps5_states.h"

static const char *directory;
static double now;
static int requested = -1;
int digamma_classic, digamma_hd, digamma_hd_wallpaper;
void classic_event(int event);
void phone_page(int n) { assert(!digamma_classic); requested = n; }
static int shown, pad_available, audio_enabled, audio_ticks, pictures, pcm_batches;
static enum digamma_output output;
static enum digamma_speakers speakers;
static uint32_t capabilities;
static unsigned volume, wallpaper_updates, thumbnails, shell_tiles;
static int skin_ready, wallpaper_ready;
static uint8_t last_wallpaper[16384];
static uint16_t buttons, edges, accelerator;
static int32_t values[PHONE_INTS];
static char texts[PHONE_TEXTS][256];
static uint8_t last_frame[DIGAMMA_FRAME_BYTES], baseline[DIGAMMA_FRAME_BYTES];

/* Keep different styles in the two test libraries to verify both directions
 * of the shared menu-style preference after a process restart. */
enum { GOLDEN_HOUR_DARK = 6, VICE_PINK_DARK = 7, MENU_STYLES = 8 };
_Static_assert(PIC_WALLPAPER == 10 && sizeof wallpapers == MENU_STYLES * sizeof last_wallpaper,
               "Upstream and compat17 HDW share the same BC7 wallpapers");
static const char *const style_labels[MENU_STYLES] = {
    "Menu style · iPhone", "Menu style · iPhone Dark",
    "Menu style · Liquid Glass", "Menu style · Liquid Glass Dark",
    "Menu style · Golden Hour", "Menu style · Vice Pink",
    "Menu style · Golden Hour Dark", "Menu style · Vice Pink Dark",
};

const char *phone_dir(void) { return directory; }
double phone_now(void) { return now; }
uint32_t phone_host_caps(void) { return capabilities; }
int phone_live_picture_supported(void) { return !!(capabilities & PH_CAP_LIVE_PAGE); }
int phone_live_picture_visible(void) { return shown; }
int phone_pad_state(uint16_t *held, uint16_t *pressed)
{
    *held = pad_available && shown ? buttons | accelerator : 0;
    *pressed = pad_available && shown ? edges : 0;
    edges = 0;
    return pad_available && shown;
}
void phone_int(int i, int32_t value) { values[i] = value; }
void phone_text(int i, const char *value) { snprintf(texts[i], sizeof texts[i], "%s", value); }
void phone_log(const char *format, ...) { (void)format; }
static int record_picture(int i, const void *bc7, uint32_t size)
{
    if (i != PIC_DISPLAY) {
        assert(i >= PIC_SHELL0 && i <= PIC_THUMBNAIL);
        assert(bc7 && size == 16384);
        if (i < PIC_WALLPAPER) shell_tiles |= 1u << (i - PIC_SHELL0);
        if (i == PIC_WALLPAPER) {
            memcpy(last_wallpaper, bc7, sizeof last_wallpaper);
            ++wallpaper_updates;
            wallpaper_ready = 0; /* The host has not yet painted this upload. */
        }
        thumbnails += i == PIC_THUMBNAIL;
        return 0;
    }
    assert(i == PIC_DISPLAY && (!bc7 || size == sizeof last_frame));
    if (bc7) {
        assert(shown);
        memcpy(last_frame, bc7, size);
        ++pictures;
    }
    return 0;
}
int phone_picture(int i, const void *bc7, uint32_t size)
{
    assert(!digamma_classic || i == PIC_DISPLAY);
    return record_picture(i, bc7, size);
}

/* Feed raw compat17 bits through the actual dual-client dispatcher in app.c.
 * The SDK exposes no dynamic wallpaper, thumbnail or page request here. */
const char *classic_dir(void) { assert(digamma_classic && !digamma_hd); return directory; }
double classic_now(void) { return now; }
void classic_log(const char *format, ...) { (void)format; }
void classic_int(int i, int32_t value) { assert((unsigned)i < 4); phone_int(i, value); }
void classic_text(int i, const char *s) { assert((unsigned)i < 6); phone_text(i, s); }
int classic_picture(int i, const void *bc7, uint32_t size)
{
    assert(digamma_classic && !digamma_hd && i == 0);
    return phone_picture(i, bc7, size);
}
int classic_video_supported(void) { return phone_live_picture_supported(); }
int classic_video_visible(void) { return shown && classic_video_supported(); }
int classic_pad_extended(void) { return !!(capabilities & PH_CAP_PAD); }
int classic_pad_state_extended(uint16_t *held, uint16_t *pressed)
{
    assert(digamma_classic && !digamma_hd);
    return phone_pad_state(held, pressed);
}
int classic_digamma_skin_ready(void) { assert(!digamma_hd); return skin_ready && classic_video_visible(); }

/* Original compat17 HD adds nine 128x128 tiles after the live display. */
const char *hd_dir(void) { assert(digamma_classic && digamma_hd && !digamma_hd_wallpaper); return directory; }
double hd_now(void) { return now; }
void hd_log(const char *format, ...) { (void)format; }
void hd_int(int i, int32_t value) { assert(digamma_hd && (unsigned)i < 4); phone_int(i, value); }
void hd_text(int i, const char *s) { assert(digamma_hd && (unsigned)i < 6); phone_text(i, s); }
int hd_picture(int i, const void *bc7, uint32_t size)
{
    assert(digamma_classic && digamma_hd && !digamma_hd_wallpaper);
    if (!i) return phone_picture(i, bc7, size);
    assert(i >= 1 && i <= 9 && bc7 && size == 16384);
    shell_tiles |= 1u << (i - 1);
    return 0;
}
int hd_video_supported(void) { return phone_live_picture_supported(); }
int hd_video_visible(void) { return shown && hd_video_supported(); }
int hd_pad_extended(void) { return !!(capabilities & PH_CAP_PAD); }
int hd_pad_state_extended(uint16_t *held, uint16_t *pressed)
{
    assert(digamma_classic && digamma_hd);
    return phone_pad_state(held, pressed);
}
int hd_digamma_skin_ready(void) { return skin_ready && hd_video_visible(); }

/* The newer HD host also supports a menu wallpaper, independently of
 * live video visibility. Slot 11 (save thumbnail) is upstream-only. */
const char *hdw_dir(void) { assert(digamma_classic && digamma_hd && digamma_hd_wallpaper); return directory; }
double hdw_now(void) { return now; }
void hdw_log(const char *format, ...) { (void)format; }
void hdw_int(int i, int32_t value) { assert(digamma_hd_wallpaper && (unsigned)i < 4); phone_int(i, value); }
void hdw_text(int i, const char *s) { assert(digamma_hd_wallpaper && (unsigned)i < 6); phone_text(i, s); }
int hdw_picture(int i, const void *bc7, uint32_t size)
{
    assert(digamma_hd_wallpaper && (unsigned)i <= PIC_WALLPAPER);
    return record_picture(i, bc7, size);
}
int hdw_video_supported(void) { return phone_live_picture_supported(); }
int hdw_video_visible(void) { return shown && hdw_video_supported(); }
int hdw_pad_extended(void) { return !!(capabilities & PH_CAP_PAD); }
int hdw_pad_state_extended(uint16_t *held, uint16_t *pressed)
{
    assert(digamma_hd_wallpaper);
    return phone_pad_state(held, pressed);
}
int hdw_digamma_skin_ready(void) { return skin_ready && hdw_video_visible(); }
int hdw_digamma_wallpaper_ready(void) { assert(digamma_hd_wallpaper); return wallpaper_ready; }

void digamma_audio_volume(unsigned value) { assert(value <= 100); volume = value; }
int digamma_audio_active(int active)
{
    if (active && (capabilities & (PH_CAP_OPTIONS | PH_CAP_AUDIO)))
        assert((capabilities & PH_CAP_AUDIO) && output == OUTPUT_PHONE);
    audio_enabled = active;
    return 0;
}
void digamma_audio_tick(double time)
{
    assert(time == now);
    if (audio_enabled) ++audio_ticks;
}
int digamma_audio_set_output(enum digamma_output route, enum digamma_speakers where)
{
    assert(!audio_enabled);
    assert((route == OUTPUT_PS5 && where == SPEAKERS_TV) ||
           (route == OUTPUT_PHONE && where >= SPEAKERS_TV && where <= SPEAKERS_BOTH));
    output = route;
    speakers = where;
    return 0;
}
const char *digamma_audio_status(void) { return "Test output"; }
void digamma_audio_stats(struct digamma_audio_stats *out) { *out = (struct digamma_audio_stats){0}; }
void digamma_audio_shutdown(void) { assert(!audio_enabled); }
void digamma_audio_feed(const int16_t *samples, size_t frames, unsigned rate, unsigned channels)
{
    assert(audio_enabled && samples && frames && rate && channels);
    ++pcm_batches;
}

static void advance(unsigned ticks)
{
    for (unsigned i = 0; i < ticks; ++i) app_tick(now += 0.004);
}

static void tap(uint16_t b)
{
    buttons = edges = b;
    advance(2);
    buttons = 0;
    advance(3);
}

static void tools_test(void)
{
    tap(PHONE_PAD_R3);
    assert(values[6] == 2 && values[0] == 1 && !audio_enabled);
    int frozen = pictures;
    advance(80);
    assert(pictures == frozen);
    for (int i = 1; i <= 3; ++i) {
        if (i > 1) tap(PHONE_PAD_DOWN);
        assert(values[0] == i);
        tap(PHONE_PAD_SQUARE);
        assert(ps5_state_exists(i) && strstr(texts[1], "Saved"));
        tap(PHONE_PAD_SQUARE);
        assert(strstr(texts[1], "again"));
        tap(PHONE_PAD_TRIANGLE);
        assert(values[6] == 2 && !strstr(texts[1], "again"));
    }
    assert(thumbnails && pictures == frozen);
    tap(PHONE_PAD_DOWN);
    tap(PHONE_PAD_LEFT);
    assert(values[5] == 95 && volume == 95 && !audio_enabled);
    tap(PHONE_PAD_CROSS);
    assert(!volume && !values[5]);
    tap(PHONE_PAD_CROSS);
    assert(volume == 95);
    tap(PHONE_PAD_DOWN);
    assert(strstr(texts[3], "2x"));
    tap(PHONE_PAD_RIGHT);
    assert(strstr(texts[3], "3x"));
    tap(PHONE_PAD_RIGHT);
    assert(strstr(texts[3], "4x"));
    tap(PHONE_PAD_TRIANGLE);
    assert(audio_enabled && !values[6]);
    buttons = edges = PHONE_PAD_L3;
    advance(90);
    assert(!audio_enabled && !values[6] && strstr(texts[5], "4x"));
    buttons = 0;
    advance(4);
    assert(audio_enabled && !values[6] && !values[4]);
    tap(PHONE_PAD_R3);
    tap(PHONE_PAD_CROSS);
    assert(strstr(texts[1], "again"));
    buttons = edges = PHONE_PAD_CROSS;
    advance(40);
    assert(!values[6] && !audio_enabled);
    buttons = 0;
    advance(20);
    assert(audio_enabled);
    now += 31;
    advance(2);
    assert(ps5_state_exists(0));
}

enum {
    RAW_RIGHT = 1, RAW_LEFT = 2, RAW_DOWN = 8, RAW_CROSS = 16, RAW_SQUARE = 32,
    RAW_L1 = 64, RAW_R1 = 128, RAW_TRIANGLE = 256, RAW_L2 = 512, RAW_R2 = 1024
};

/* Raw compat17 page notifications and button IDs from compat/app_gen.h.
 * Exercise the translation to upstream events in classic_event(). */
enum {
    C17_HOME = PHONE_EV_PAGE(0), C17_PLAY = PHONE_EV_PAGE(1),
    C17_LIBRARY = PHONE_EV_PAGE(2), C17_SETTINGS = PHONE_EV_PAGE(3)
};
enum {
    C17_SYS0, C17_SYS1, C17_SYS2, C17_SYS3, C17_SYS4, C17_SYS5,
    C17_REFRESH, C17_PREV, C17_NEXT,
    C17_CART0, C17_CART1, C17_CART2, C17_CART3, C17_CART4,
    C17_STYLE, C17_THEME, C17_SCALING, C17_OUTPUT, C17_BUTTONS, C17_SPEED, C17_VOLUME,
    C17_AUDIO
};

/* Check the actual values consumed by the HUD. Loading mode 120 is shared
 * by every skin, so its value cannot identify the intended geometry. */
enum { HUD_CLASSIC = 0, HUD_PLAIN = 0, HUD_PANEL = 12, HUD_SP = -3 };

static void classic_guide(uint16_t select, int idle)
{
    assert(values[1] == idle);
    buttons = edges = select;
    advance(80);
    assert(values[1] == idle);
    advance(16);
    assert(values[1] == idle + 1 && strstr(texts[2], "Triangle") && strstr(texts[4], "Circle Back"));
}

static void classic_release_guide(int idle)
{
    buttons = 0;
    advance(1);
    assert(values[1] == idle);
}

static void classic_tools(uint16_t select, int idle)
{
    classic_guide(select, idle);
    buttons |= RAW_TRIANGLE;
    edges = RAW_TRIANGLE;
    advance(3);
    buttons = 0;
    advance(5);
    assert(values[1] == idle + 2 && !audio_enabled && strstr(texts[2], "Save slot 1"));
}

static void classic_style(int style)
{
    assert(!thumbnails && !!wallpaper_updates == digamma_hd_wallpaper);
    if (digamma_hd_wallpaper)
        assert(!memcmp(last_wallpaper, wallpapers[style], sizeof last_wallpaper));
    assert(values[2] == style + (wallpaper_ready ? MENU_STYLES : 0));
}

/* Changing paint readiness must not clobber the notice, browser count,
 * system, Quick Resume or packed Settings flags in slots 0 and 1. */
static void check_wallpaper_transition(int style)
{
    if (!digamma_hd_wallpaper) return;
    int first = values[0], second = values[1];
    unsigned before = wallpaper_updates;
    static const int states[] = {1, 0, 1};
    for (unsigned i = 0; i < sizeof states / sizeof *states; ++i) {
        wallpaper_ready = states[i];
        advance(2);
        classic_style(style);
        assert(values[0] == first && values[1] == second && wallpaper_updates == before);
    }
}

static void classic_menu(int style)
{
    assert(values[0] == style);
    classic_style(style);
}

static void classic_shelves(int style)
{
    static const char *const suffix[] = {".gb", ".gbc", ".gba", ".nes", ".sfc", ".md"};
    for (int i = 0; i < 6; ++i) {
        classic_event(C17_SYS0 + i);
        classic_event(C17_LIBRARY);
        classic_style(style);
        assert(values[0] == (i ? 1 : 5));
        assert(values[1] == i);
        assert(strstr(texts[0], suffix[i]) && strncmp(texts[0], "> ", 2) && !audio_enabled);
        classic_event(C17_HOME);
        classic_menu(style);
    }
}

/* Compat17 emits the cartridge event on focus. Upstream emits it on
 * activation and must wait for the host page event before starting Play. */
static void browser_event(int row)
{
    assert(row >= 0 && row < 5 && !audio_enabled && requested == -1);
    int valid = row < values[0];
    int frames = pictures;
    int32_t fields[PHONE_INTS];
    char labels[sizeof texts];
    memcpy(fields, values, sizeof fields);
    memcpy(labels, texts, sizeof labels);
    if (digamma_classic) classic_event(C17_CART0 + row);
    else app_event(EV_DIGAMMA_CART0 + row);
    assert(requested == (!digamma_classic && valid ? 1 : -1));
    assert(!audio_enabled && pictures == frames);
    assert(!memcmp(fields, values, sizeof fields) && !memcmp(labels, texts, sizeof labels));
}

static void upstream_start(int row)
{
    assert(!digamma_classic && row < values[0] && !values[1]);
    char expected[sizeof texts[0]];
    strcpy(expected, texts[row]);
    assert(expected[0] && strncmp(expected, "> ", 2));
    browser_event(row);
    assert(requested == 1);
    requested = -1;
    app_event(PHONE_EV_PAGE(1));
    assert(!strcmp(texts[0], expected) && !values[1] && !values[6]);
}

static void classic_open_row(int row)
{
    /* The GB fixtures span two pages. Cross alone must launch the focused
     * row, including the default first row before a focus callback arrives. */
    assert(row < values[0] && !values[1]);
    char expected[sizeof texts[0]];
    strcpy(expected, texts[row]);
    assert(strstr(expected, ".gb") && strncmp(expected, "> ", 2));
    classic_event(C17_PLAY);
    assert(!strcmp(texts[0], expected) && values[2] == 120);
    assert(values[1] == (digamma_hd ? HUD_PANEL : HUD_CLASSIC));
    classic_event(C17_LIBRARY);
    assert(!values[1] && !strcmp(texts[row], expected));
}

static void classic_browser(void)
{
    classic_event(C17_SYS0);
    classic_event(C17_LIBRARY);
    assert(values[0] == 5 && !values[1] && strstr(texts[5], "of 6"));
    classic_style(GOLDEN_HOUR_DARK);
    classic_open_row(0);
    for (int row = 0; row < 5; ++row) browser_event(row);
    browser_event(2);
    classic_open_row(2);
    classic_open_row(2);  /* A direct return from Play retains focus. */

    browser_event(4);
    classic_event(C17_NEXT);
    assert(values[0] == 1 && strstr(texts[5], "6–6 of 6"));
    browser_event(4);  /* Ignore a stale event for an absent row. */
    classic_open_row(0);
    browser_event(0);
    classic_open_row(0);
    classic_event(C17_PREV);
    assert(values[0] == 5 && strstr(texts[5], "1–5 of 6"));
    classic_open_row(0);
    browser_event(3);
    classic_event(C17_REFRESH);
    classic_open_row(0);
    browser_event(1);
    classic_event(C17_HOME);
    classic_event(C17_SYS0);
    classic_event(C17_LIBRARY);
    classic_open_row(0);
    classic_event(C17_HOME);
    assert(!pictures && !audio_enabled);
}

static void classic_settings(void)
{
    classic_event(C17_THEME); /* A hidden Settings row cannot change the skin. */
    classic_event(C17_STYLE);
    classic_event(C17_SETTINGS);
    classic_menu(0);
    assert(!values[1]);
    assert(!strcmp(texts[0], "Pocket Black") && !strcmp(texts[1], "Scale · Integer"));
    assert(!strcmp(texts[2], "Video · 30 FPS") && !strcmp(texts[3], "Buttons · Standard"));
    assert(!strcmp(texts[4], "Volume · 100%"));

    shell_tiles = 0;
    for (int step = 1; step <= MENU_STYLES; ++step) {
        unsigned before = wallpaper_updates;
        classic_event(C17_STYLE);
        assert(wallpaper_updates == before + digamma_hd_wallpaper && !wallpaper_ready);
        advance(2);
        classic_menu(step % MENU_STYLES);
        check_wallpaper_transition(step % MENU_STYLES);
        assert(!values[1] && !strcmp(texts[0], "Pocket Black") && !shell_tiles);
    }
    classic_event(PHONE_EV_LEFT | C17_STYLE);
    advance(2);
    classic_menu(VICE_PINK_DARK);
    classic_event(PHONE_EV_LEFT | C17_STYLE);
    advance(2);
    classic_menu(GOLDEN_HOUR_DARK);

    classic_event(C17_THEME);
    classic_event(C17_SCALING);
    classic_event(C17_OUTPUT);
    classic_event(C17_BUTTONS);
    assert(!strcmp(texts[0], "Atomic Pink") && !strcmp(texts[1], "Scale · Fit"));
    assert(!strcmp(texts[2], "Video · Native") && !strcmp(texts[3], "Buttons · Square/Triangle"));
    classic_event(C17_BUTTONS);
    assert(!strcmp(texts[3], "Buttons · Standard"));
    classic_event(PHONE_EV_LEFT | C17_BUTTONS);
    assert(!strcmp(texts[3], "Buttons · Square/Triangle"));
    for (int i = 1; i <= 6; ++i) {
        classic_event(C17_SPEED);
        assert(values[1] == 2 * (i % 5));
    }
    classic_event(PHONE_EV_LEFT | C17_VOLUME);
    assert(volume == 95 && !strcmp(texts[4], "Volume · 95%"));
    classic_event(C17_AUDIO);
    assert(values[1] == 3 && !volume);
    classic_menu(GOLDEN_HOUR_DARK);
    check_wallpaper_transition(GOLDEN_HOUR_DARK);

    /* Circle returns to Home. Reopening must repopulate the standalone page. */
    classic_event(C17_HOME);
    classic_menu(GOLDEN_HOUR_DARK);
    assert(!values[1]);
    classic_event(C17_SETTINGS);
    classic_menu(GOLDEN_HOUR_DARK);
    assert(values[1] == 3 && !strcmp(texts[0], "Atomic Pink"));
    classic_event(PHONE_EV_LEFT | C17_AUDIO);
    assert(values[1] == 2 && volume == 95);
    classic_event(C17_VOLUME);
    classic_event(PHONE_EV_LEFT | C17_SPEED);
    classic_event(PHONE_EV_LEFT | C17_BUTTONS);
    classic_event(PHONE_EV_LEFT | C17_OUTPUT);
    classic_event(PHONE_EV_LEFT | C17_SCALING);
    classic_menu(GOLDEN_HOUR_DARK);
    assert(!values[1] && volume == 100);
    assert(!strcmp(texts[0], "Atomic Pink") && !strcmp(texts[1], "Scale · Integer"));
    assert(!strcmp(texts[2], "Video · 30 FPS") && !strcmp(texts[3], "Buttons · Standard"));
    assert(!strcmp(texts[4], "Volume · 100%"));
    classic_event(C17_HOME);
    classic_menu(GOLDEN_HOUR_DARK);
}

static void hd_skins(void)
{
    static const char *const names[] = {
        "Pocket Black", "Atomic Pink", "Plain", "Pikachu", "Bulbasaur", "Charmander",
        "Squirtle", "Rayquaza SP", "Atomic Purple", "GB Horror", "GBC Berry", "GBC Crystal",
        "GBC Dandelion", "GBC Grape", "GBC Kiwi", "Pocket White", "Pokémon Yellow",
        "Custom panel", "Custom SP",
    };
    classic_event(C17_SETTINGS);
    assert(!strcmp(texts[0], "Atomic Pink"));
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) {
        shell_tiles = 0;
        classic_event(i == 0 ? PHONE_EV_LEFT | C17_THEME : C17_THEME);
        classic_menu(GOLDEN_HOUR_DARK);
        assert(!strcmp(texts[0], names[i]) && shell_tiles == 0x1ff);
        if (i != 2 && i != 7 && i < 17) continue;
        int before = pictures;
        classic_event(C17_HOME);
        classic_menu(GOLDEN_HOUR_DARK);
        assert(values[1] && strstr(texts[0], "Quick Resume"));
        int shape = i == 2 ? 2 : i == 17 ? 0 : 1;
        int idle = shape == 2 ? HUD_PLAIN : shape == 1 ? HUD_SP : HUD_PANEL;
        classic_event(C17_PLAY);
        assert(values[2] == 120 && values[1] == idle);
        advance(40);
        int scale = shape == 1 ? 3 : 4;
        assert(pictures > before && audio_enabled && values[2] == 121 + 2 * shape + 6 * scale + 36);
        classic_guide(RAW_L1, idle);
        classic_release_guide(idle);
        classic_event(C17_HOME);
        classic_event(C17_SETTINGS);
        classic_menu(GOLDEN_HOUR_DARK);
        assert(!audio_enabled && !strcmp(texts[0], names[i]));
    }
    classic_event(C17_HOME);
    /* Leave the custom SP selected for the restart and cross-host checks. */
    classic_menu(GOLDEN_HOUR_DARK);
    assert(requested == -1);
}

static void check_launch(void)
{
    int resume = values[1], style = values[digamma_classic ? 2 : 6];
    assert(!audio_enabled && !pictures && !values[4]);
    /* The host starts the app in the background, long before the first open. */
    advance(300);
    if (digamma_classic) {
        classic_event(C17_HOME);
        if (!digamma_hd_wallpaper) {
            assert(!wallpaper_updates && values[2] == style);
            return;
        }
        assert(!memcmp(last_wallpaper, launch_wallpaper, sizeof last_wallpaper));
        advance(25);
        assert(values[0] == -1 && values[2] == style); /* Wait for a confirmed image. */
        wallpaper_ready = 1;
        advance(1);
        assert(values[2] == 16);
        advance(249);
        assert(values[0] == -1 && values[2] == 16 && !audio_enabled && !pictures);
        advance(2);
        assert(values[0] == style);
        classic_style(style);
        classic_event(C17_HOME);
        advance(130); /* No acknowledgement. Fall back to the menu. */
        classic_style(style);
        classic_event(C17_HOME);
        wallpaper_ready = 1;
        advance(1);
        assert(values[2] == 16);
        classic_event(C17_LIBRARY);
        classic_event(C17_HOME);
        classic_style(style);
    } else {
        app_event(PHONE_EV_PAGE(0));
        assert(!values[4]);
        app_event(PHONE_EV_SHOWN);
        advance(125);
        app_event(PHONE_EV_PAGE(0)); /* A late page event cannot reset the timer. */
        advance(124);
        assert(values[4] == 2 && !audio_enabled && !pictures);
        advance(2);
        assert(!values[4]);
        app_event(PHONE_EV_PAGE(3));
        app_event(PHONE_EV_PAGE(0));
        assert(!values[4]); /* Back from a shelf is not a launch. */
        app_event(PHONE_EV_HIDDEN);
        app_event(PHONE_EV_SHOWN);
        assert(values[4] == 2);
        app_event(PHONE_EV_HIDDEN);
        assert(!values[4]);
        app_event(PHONE_EV_PAGE(3));
        app_event(PHONE_EV_HIDDEN);
        app_event(PHONE_EV_SHOWN);
        app_event(PHONE_EV_PAGE(0));
        assert(values[4] == 2);
        app_event(PHONE_EV_GAME);
        assert(!values[4] && values[6] == style);
    }
    assert(values[1] == resume && !pictures && !audio_enabled);
    puts("Launch timing, menu restoration and Quick Resume availability passed.");
}

static void classic_flow(void)
{
    assert(shell_tiles == (digamma_hd ? 0x1ffu : 0u) && !values[1] && volume == 100);
    classic_menu(0);
    check_wallpaper_transition(0);
    assert(!pictures);
    classic_event(C17_REFRESH);
    classic_shelves(0);
    classic_settings();
    classic_browser();
    classic_event(C17_SYS1);
    classic_event(C17_LIBRARY);
    browser_event(0);
    assert(values[1] == 1 && strstr(texts[0], ".gbc") && strncmp(texts[0], "> ", 2));
    classic_style(GOLDEN_HOUR_DARK);
    check_wallpaper_transition(GOLDEN_HOUR_DARK);
    int idle = digamma_hd ? HUD_PANEL : HUD_CLASSIC;
    classic_event(C17_PLAY);
    assert(values[0] == 1 && values[1] == idle && values[2] == 120);
    capabilities = PH_CAP_LIVE_PAGE | PH_CAP_PAD;
    pad_available = 1;
    advance(10);
    assert(!audio_enabled && !pictures);
    shown = 1;
    buttons = edges = RAW_CROSS | RAW_L1;
    advance(96);
    assert(values[2] == 120 && values[1] == idle && !audio_enabled && !pictures && strstr(texts[5], "Release"));
    buttons = 0;
    accelerator = edges = RAW_R2;
    advance(60);
    assert(pictures > 2 && audio_enabled && pcm_batches > 0);
    assert(output == OUTPUT_PS5 && speakers == SPEAKERS_TV);
    int unpainted = 121 + (digamma_hd ? 0 : 2) + 6 * 4;  /* HD panel or legacy Atomic Pink, 4x GBC */
    assert(values[2] == unpainted && values[1] == idle);
    skin_ready = 1;
    advance(2);
    assert(values[2] == unpainted + 36 && values[1] == idle);
    skin_ready = 0;
    advance(2);
    assert(values[2] == unpainted);
    skin_ready = 1;
    memcpy(baseline, last_frame, sizeof baseline);
    buttons = edges = RAW_CROSS | RAW_RIGHT;
    advance(40);
    assert(memcmp(baseline, last_frame, sizeof baseline));
    buttons = 0;
    advance(5);

    classic_guide(RAW_L1, idle);
    classic_release_guide(idle);
    classic_guide(RAW_L1, idle);
    for (int mute = 1; mute >= 0; --mute) {
        buttons = RAW_L1 | RAW_R1;
        edges = RAW_R1;
        advance(3);
        assert(audio_enabled == !mute && values[1] == idle + 1);
        buttons = RAW_L1;
        advance(3);
    }
    buttons |= RAW_TRIANGLE;
    edges = RAW_TRIANGLE;
    advance(3);
    buttons = RAW_TRIANGLE; /* Releasing Select first must not press B. */
    advance(85);
    assert(!audio_enabled && values[1] == idle && strstr(texts[5], "2x"));
    buttons = 0;
    advance(5);
    assert(audio_enabled && !values[0] && values[1] == idle);
    classic_tools(RAW_L1, idle);
    int frozen = pictures;
    tap(RAW_SQUARE);
    assert(ps5_state_exists(1) && strstr(texts[3], "Saved"));
    tap(RAW_CROSS);
    assert(strstr(texts[3], "again"));
    tap(RAW_TRIANGLE);
    assert(values[1] == idle + 2 && !strstr(texts[3], "again"));
    for (int i = 0; i < 3; ++i) tap(RAW_DOWN);
    tap(RAW_LEFT);
    assert(volume == 95 && strstr(texts[1], "95%") && !audio_enabled);
    tap(RAW_DOWN);
    tap(RAW_RIGHT);
    assert(strstr(texts[1], "4x") && frozen == pictures && !thumbnails);
    tap(RAW_TRIANGLE);
    assert(values[1] == idle && audio_enabled);
    classic_tools(RAW_L1, idle);
    tap(RAW_CROSS);
    tap(RAW_CROSS);
    advance(40);
    assert(values[1] == idle && audio_enabled && pictures > frozen);
    shown = 0;
    advance(3);
    assert(!audio_enabled && !values[2] && ps5_state_exists(0));
    shown = 1;
    advance(40);
    assert(audio_enabled && values[2] == unpainted + 36 && values[1] == idle);
    classic_event(C17_LIBRARY); /* Circle returns to the GBC browser. */
    assert(!audio_enabled && values[0] == 1 && values[1] == 1 && requested == -1);
    classic_style(GOLDEN_HOUR_DARK);
    assert(strncmp(texts[0], "> ", 2) && strstr(texts[0], ".gbc"));
    classic_event(C17_HOME);
    classic_menu(GOLDEN_HOUR_DARK);
    assert(values[1] && strstr(texts[0], "Quick Resume"));
    check_wallpaper_transition(GOLDEN_HOUR_DARK);
    classic_shelves(GOLDEN_HOUR_DARK);
    if (digamma_hd) hd_skins();
    printf("Compat17%s navigation, settings, pad, skin readiness, tools and save states passed.\n",
           digamma_hd_wallpaper ? " HDW (8 wallpapers, 17 built-ins and two PNGs)" :
           digamma_hd ? " HD (17 built-ins and two PNGs)" : "");
}

static void resume_classic(int from_upstream)
{
    int style = from_upstream ? VICE_PINK_DARK : GOLDEN_HOUR_DARK;
    assert(shell_tiles == (digamma_hd ? 0x1ffu : 0u));
    classic_menu(style);
    check_wallpaper_transition(style);
    assert(values[1] && strstr(texts[0], "Quick Resume"));
    assert(strstr(texts[0], ".gbc") && volume == (from_upstream ? 90u : 95u));
    const char *skin = digamma_hd ? (from_upstream ? "Rayquaza SP" : "Custom SP")
                                  : (from_upstream ? "Pocket Black" : "Atomic Pink");
    classic_event(C17_SETTINGS);
    classic_menu(style);
    assert(!strcmp(texts[0], skin) && values[1] == 2);
    assert(!strcmp(texts[3], "Buttons · Standard"));
    assert(!strcmp(texts[4], from_upstream ? "Volume · 90%" : "Volume · 95%"));
    classic_event(C17_HOME);
    classic_menu(style);
    assert(values[1] && strstr(texts[0], "Quick Resume") && strstr(texts[0], ".gbc"));
    capabilities = PH_CAP_LIVE_PAGE | PH_CAP_PAD;
    skin_ready = shown = pad_available = 1;
    int idle = digamma_hd ? HUD_SP : HUD_CLASSIC;
    classic_event(C17_PLAY);
    assert(values[2] == 120 && values[1] == idle);
    buttons = edges = RAW_L1;
    advance(100);  /* A shoulder held across Quick Resume cannot open Help. */
    assert(!pictures && !audio_enabled && values[1] == idle && values[2] == 120);
    buttons = 0;
    advance(100);
    assert(pictures && audio_enabled && ps5_state_exists(from_upstream ? 3 : 1));
    int scale = from_upstream ? 5 : digamma_hd ? 3 : 4;
    int shape = digamma_hd || !from_upstream; /* SP on HD, Atomic Pink on legacy restart. */
    assert(values[2] == 121 + 2 * shape + 6 * scale + 36);
    classic_guide(RAW_L1, idle);
    classic_release_guide(idle);
    classic_tools(RAW_L1, idle);
    tap(RAW_CROSS);
    assert(strstr(texts[3], "again"));
    tap(RAW_CROSS);
    advance(40);
    assert(values[1] == idle && audio_enabled);
    puts(from_upstream ? "Upstream saves resumed on compat17." : "Compat17 saved settings and resumed after restart.");
}

static void upstream_styles(void)
{
    unsigned before = wallpaper_updates;
    assert(!values[6] && !strcmp(texts[7], style_labels[0]));
    shell_tiles = 0;
    for (int step = 1; step <= MENU_STYLES; ++step) {
        app_event(EV_DIGAMMA_STYLE);
        int style = step % MENU_STYLES;
        assert(values[6] == style && !strcmp(texts[7], style_labels[style]));
        assert(wallpaper_updates == before + step && !shell_tiles);
        assert(!memcmp(last_wallpaper, wallpapers[style], sizeof last_wallpaper));
        assert(strstr(texts[0], "Atomic Pink") && values[2] == 1);
    }
    app_event(PHONE_EV_LEFT | EV_DIGAMMA_STYLE);
    assert(values[6] == VICE_PINK_DARK && !strcmp(texts[7], style_labels[VICE_PINK_DARK]));
    assert(wallpaper_updates == before + MENU_STYLES + 1 && !shell_tiles);
}

static void upstream_audio_ready(void)
{
    /* Options identifies a newer host even before the app audio service
     * is ready. Gameplay continues without opening the legacy output. */
    assert(pictures > 2 && !audio_enabled && !pcm_batches);
    capabilities |= PH_CAP_AUDIO;
    advance(60);
    assert(output == OUTPUT_PHONE && speakers == SPEAKERS_BOTH);
    assert(audio_enabled && audio_ticks && pcm_batches);

    capabilities &= ~PH_CAP_AUDIO;
    advance(2);
    assert(!audio_enabled);
    int before = pcm_batches, video = pictures;
    advance(50);
    assert(!audio_enabled && pcm_batches == before && pictures > video);
    capabilities |= PH_CAP_AUDIO;
    advance(60);
    assert(audio_enabled && pcm_batches > before && output == OUTPUT_PHONE && speakers == SPEAKERS_BOTH);
}

static void upstream_exit(int destination)
{
    /* Neither part of the exit chord may leak to the calling menu. */
    assert(requested == -1);
    buttons = edges = PHONE_PAD_L1;
    advance(8);
    buttons |= PHONE_PAD_R3;
    edges = PHONE_PAD_R3;
    advance(10);
    assert(requested == -1 && !audio_enabled);
    buttons = PHONE_PAD_R3;
    advance(4);
    assert(requested == -1);
    buttons = 0;
    advance(4);
    assert(requested == destination && !audio_enabled);
    app_event(PHONE_EV_PAGE(destination));
    requested = -1;
}

static void upstream_sound_settings(void)
{
    static const char *const labels[] = {"Sound · TV", "Sound · Controller", "Sound · Both", "Sound · None"};
    static const int steps[] = {0, 1, 2, 3, 2, 1, 0, 3, 0, 1, 2};
    /* The guide muted the game. Cycle in both directions, including wrap. */
    int last = 3;
    assert(!strcmp(texts[4], labels[last]));
    for (unsigned i = 0; i < sizeof steps / sizeof *steps; ++i) {
        int index = steps[i];
        app_event(EV_DIGAMMA_AUDIO | (index == (last + 1) % 4 ? 0 : PHONE_EV_LEFT));
        assert(!strcmp(texts[4], labels[index]) && !audio_enabled);
        assert(volume == (index == 3 ? 0u : 95u));
        if (index != 3) assert(output == OUTPUT_PHONE && speakers == (enum digamma_speakers)(index + 1));
        last = index;
    }
}

static void upstream_speed_settings(void)
{
    /* Start at the 4x target selected in Game tools. */
    static const char *const next[] = {"8x", "1.5x", "2x", "3x", "4x"};
    assert(strstr(texts[8], "4x") && strstr(texts[6], "L3") && strstr(texts[6], "Hold"));
    for (unsigned i = 0; i < sizeof next / sizeof *next; ++i) {
        app_event(EV_DIGAMMA_SPEED);
        assert(strstr(texts[8], next[i]));
    }
    app_event(EV_DIGAMMA_FAST_KEY);
    assert(strstr(texts[6], "Toggle"));
    app_event(PHONE_EV_LEFT | EV_DIGAMMA_FAST_KEY);
    assert(strstr(texts[6], "Hold"));
    app_event(EV_DIGAMMA_FAST_KEY);
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    directory = argv[1];
    const char *mode = argc == 3 ? argv[2] : "";
    digamma_classic = !strncmp(mode, "compat17", 8);
    digamma_hd = !strncmp(mode, "compat17-hd", 11);
    digamma_hd_wallpaper = !strncmp(mode, "compat17-hdw", 12);
    if (digamma_classic) values[2] = 120; /* A stale Play overlay must not cover the library. */
    else values[6] = 2;
    app_init();
    check_launch();
    if (digamma_classic) {
        if (!strcmp(mode, "compat17") || !strcmp(mode, "compat17-hd") || !strcmp(mode, "compat17-hdw"))
            classic_flow();
        else resume_classic(strstr(mode, "-from-upstream") != NULL);
        return 0;
    }
    assert(wallpaper_updates && shell_tiles == (1u << (PIC_WALLPAPER - PIC_SHELL0)) - 1);
    if (!strcmp(mode, "upstream-from-compat17") || !strcmp(mode, "upstream-from-compat17-hd") ||
        !strcmp(mode, "upstream-from-compat17-hdw")) {
        int hd_save = !strcmp(mode, "upstream-from-compat17-hd") || !strcmp(mode, "upstream-from-compat17-hdw");
        assert(values[6] == GOLDEN_HOUR_DARK);
        assert(values[1] && volume == 95 && strstr(texts[7], ".gbc"));
        capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE | PH_CAP_PAD;
        shown = pad_available = 1;
        app_event(PHONE_EV_PAGE(1));
        advance(100);
        assert(pictures && audio_enabled && ps5_state_exists(1));
        assert(output == OUTPUT_PS5 && speakers == SPEAKERS_TV && strstr(texts[3], "R1 Start"));
        tap(PHONE_PAD_R3);
        tap(PHONE_PAD_CROSS);
        assert(strstr(texts[1], "again"));
        tap(PHONE_PAD_CROSS);
        advance(40);
        assert(audio_enabled && !values[6]);
        app_event(PHONE_EV_PAGE(0));
        assert(values[6] == GOLDEN_HOUR_DARK);
        app_event(PHONE_EV_PAGE(8));
        assert(values[6] == GOLDEN_HOUR_DARK && !strcmp(texts[7], style_labels[GOLDEN_HOUR_DARK]));
        assert(strstr(texts[0], hd_save ? "Custom SP" : "Pocket Black") && strstr(texts[8], "4x"));
        assert(values[2] == (hd_save ? 2 : 1));
        assert(!strcmp(texts[4], "Sound · TV"));
        app_event(EV_DIGAMMA_AUDIO);
        assert(!strcmp(texts[4], "Sound · None") && !volume);
        app_event(EV_DIGAMMA_AUDIO);
        assert(!strcmp(texts[4], "Sound · TV") && volume == 95);
        puts("Compat17 saves resumed on upstream.");
        return 0;
    }
    if (!strncmp(mode, "upgrade-", 8)) {
        /* 0.2.8 offers the mixer before Options capture was introduced.
         * Old FruityMusic preferences must not change the selected route. */
        capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE | PH_CAP_PAD | PH_CAP_AUDIO;
        shown = pad_available = 1;
        app_event(PHONE_EV_PAGE(8));
        assert(strstr(texts[3], mode[8] == '2' ? "Standard" : "Square/Triangle"));
        assert(!strcmp(texts[4], "Sound · Both") && output == OUTPUT_PHONE);
        app_event(PHONE_EV_LEFT | EV_DIGAMMA_AUDIO);
        app_event(PHONE_EV_PAGE(0));
        app_event(PHONE_EV_PAGE(3));
        upstream_start(0);
        advance(40);
        assert(audio_enabled && speakers == SPEAKERS_CONTROLLER && strstr(texts[3], "R1 Start"));
        capabilities &= ~PH_CAP_AUDIO;
        advance(4);
        assert(!audio_enabled && output == OUTPUT_PHONE);
        capabilities |= PH_CAP_AUDIO;
        advance(8);
        assert(audio_enabled && output == OUTPUT_PHONE);
        pad_available = 0;
        advance(8);
        assert(!audio_enabled);
        pad_available = 1;
        advance(8);
        assert(audio_enabled);
        puts("Old sound and shoulder settings migrated, mixer and pad recovery passed.");
        return 0;
    }
    if (argc == 3) {
        /* Cold start, after a separate process exits with a live game. */
        assert(values[6] == VICE_PINK_DARK);
        assert(values[1] && volume == 90 && strstr(texts[7], "Quick Resume") && strstr(texts[7], ".gbc"));
        capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE | PH_CAP_PAD | PH_CAP_AUDIO | PH_CAP_OPTIONS;
        shown = pad_available = 1;
        accelerator = edges = PHONE_PAD_R2;
        app_event(PHONE_EV_PAGE(1));
        advance(100);
        assert(pictures && audio_enabled && strstr(texts[0], ".gbc"));
        assert(values[2] == 115 && !values[6] && ps5_state_exists(3));
        app_event(PHONE_EV_PAGE(0));
        assert(values[6] == VICE_PINK_DARK);
        app_event(PHONE_EV_PAGE(8));
        assert(values[6] == VICE_PINK_DARK && !strcmp(texts[7], style_labels[VICE_PINK_DARK]));
        assert(strstr(texts[8], "4x"));
        assert(strstr(texts[3], "X/O swapped") && strstr(texts[6], "Toggle"));
        assert(!strcmp(texts[4], "Sound · Both") && output == OUTPUT_PHONE && speakers == SPEAKERS_BOTH);
        assert(strstr(texts[0], "Rayquaza SP") && values[2] == 2 && strstr(texts[9], "90%"));
        puts("Quick Resume and settings survived a process restart.");
        return 0;
    }
    assert(!values[6] && !strcmp(texts[1], "1") && !values[1]);  // GBC shelf and no loaded game
    app_event(PHONE_EV_PAGE(3));
    assert(values[0] == 1 && strstr(texts[0], ".gbc") && !strcmp(texts[7], "Game Boy Color"));
    for (int row = 1; row < 5; ++row) browser_event(row);
    upstream_start(0);

    capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE;
    advance(2);
    assert(strstr(texts[5], "FruitBasket 0.2.5") && !pictures && !audio_enabled);
    assert(requested == 3);
    app_event(PHONE_EV_PAGE(3));
    assert(strstr(texts[5], "FruitBasket 0.2.5"));
    requested = -1;
    capabilities |= PH_CAP_PAD | PH_CAP_OPTIONS;
    upstream_start(0);
    shown = pad_available = 1;
    /* Keep R2 down across startup, the exit chord, the tools
     * overlay, fast-forward, a restore and a controller reconnect. */
    accelerator = PHONE_PAD_R2;
    buttons = PHONE_PAD_CROSS;
    edges = buttons | accelerator;
    advance(4);
    assert(strstr(texts[5], "Release the controller") && !audio_enabled && !values[6]);
    buttons = 0;
    advance(60);
    upstream_audio_ready();
    memcpy(baseline, last_frame, sizeof baseline);
    buttons = edges = PHONE_PAD_RIGHT | PHONE_PAD_CROSS;
    advance(40);
    assert(memcmp(baseline, last_frame, sizeof baseline));

    assert(strstr(texts[3], "D-pad") && strstr(texts[3], "Options Start"));
    assert(strstr(texts[4], "Cross A") && strstr(texts[4], "Circle B"));
    assert(strstr(texts[9], "Tap L1 Select") && strstr(texts[9], "L3"));
    assert(strstr(texts[7], "R3") && strstr(texts[7], "Tools") && strstr(texts[7], "L1 + R3 Exit"));
    tap(PHONE_PAD_CIRCLE);
    assert(requested == -1 && audio_enabled);
    tap(PHONE_PAD_OPTIONS);
    assert(requested == -1 && audio_enabled && !values[6]);
    upstream_exit(3);
    assert(values[0] == 1 && !values[1] && !strcmp(texts[7], "Game Boy Color"));
    browser_event(4);
    upstream_start(0);
    advance(30);
    assert(strstr(texts[4], "Circle B") && audio_enabled);
    tap(PHONE_PAD_R3);
    tap(PHONE_PAD_CIRCLE);
    assert(requested == 3 && !audio_enabled);
    app_event(PHONE_EV_PAGE(3));
    requested = -1;
    app_event(PHONE_EV_PAGE(0));
    app_event(PHONE_EV_PAGE(3));
    upstream_start(0);
    advance(30);
    tap(PHONE_PAD_R3);
    assert(values[6] == 2 && !audio_enabled);
    upstream_exit(3);
    upstream_start(0);
    advance(30);
    tools_test();
    accelerator = 0;
    advance(4);
    assert(audio_enabled && !values[6] && requested == -1);
    accelerator = edges = PHONE_PAD_R2;
    const int pictures_before_hide = pictures;
    const int pcm_before_hide = pcm_batches;
    shown = 0;
    app_event(PHONE_EV_HIDDEN);
    assert(!audio_enabled);
    advance(60);
    assert(pictures == pictures_before_hide && pcm_batches == pcm_before_hide);

    shown = 1;
    pad_available = 0;
    advance(20);
    assert(!audio_enabled && pictures == pictures_before_hide);
    buttons = 0;
    pad_available = 1;
    advance(40);
    assert(audio_enabled && pictures > pictures_before_hide);

    buttons = edges = PHONE_PAD_L1;
    advance(96);
    assert(values[6] == 1 && strstr(texts[9], "Tap L1 Select") && strstr(texts[7], "L1 + R3 Exit"));
    buttons |= PHONE_PAD_OPTIONS;
    edges = PHONE_PAD_OPTIONS;
    advance(4);
    assert(audio_enabled && values[6] == 1);  /* Options cannot invoke the R1 mute shortcut. */
    buttons = PHONE_PAD_L1 | PHONE_PAD_R1;
    edges = PHONE_PAD_R1;
    advance(1);
    assert(!audio_enabled && strstr(texts[2], "Unmute"));
    buttons = 0;
    advance(1);
    assert(!values[6]);

    app_event(PHONE_EV_PAGE(0));
    assert(values[1] == 1);
    app_event(PHONE_EV_PAGE(8));
    assert(strstr(texts[0], "Pocket Black") && values[2] == 1);
    assert(strstr(texts[1], "Integer") && !strcmp(texts[4], "Sound · None"));
    app_event(EV_DIGAMMA_THEME);
    assert(strstr(texts[0], "Atomic Pink") && !strcmp(texts[4], "Sound · None"));
    upstream_sound_settings();
    upstream_speed_settings();
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "Square/Triangle"));
    app_event(PHONE_EV_PAGE(0));
    assert(!strcmp(texts[1], "1") && values[1] == 1);
    app_event(PHONE_EV_PAGE(1));  // Resume from the start screen
    assert(values[1] && !values[6]);
    advance(30);
    assert(audio_enabled && output == OUTPUT_PHONE && speakers == SPEAKERS_BOTH && strstr(texts[0], ".gbc") && !values[6]);
    assert(strstr(texts[4], "Square A") && strstr(texts[4], "Triangle B"));
    tap(PHONE_PAD_L3);
    advance(90);
    assert(!audio_enabled && !values[6] && strstr(texts[5], "4x"));
    tap(PHONE_PAD_L3);
    assert(audio_enabled && !values[6]);

    buttons = edges = PHONE_PAD_L1;
    advance(96);
    assert(values[6] == 1);
    shown = 0;
    app_event(PHONE_EV_HIDDEN);
    assert(!audio_enabled && !values[6]);
    shown = 1;
    advance(100);
    assert(!audio_enabled && !values[6]);  // A held L1 from the last view cannot reopen it.
    buttons = 0;
    advance(30);
    assert(audio_enabled && !values[6]);
    app_event(PHONE_EV_PAGE(0));
    assert(!audio_enabled);
    app_event(PHONE_EV_PAGE(8));
    assert(strstr(texts[6], "Toggle") && !strcmp(texts[4], "Sound · Both"));
    upstream_styles();
    app_event(PHONE_EV_LEFT | EV_DIGAMMA_VOLUME);
    assert(volume == 90 && values[5] == 90);
    app_event(EV_DIGAMMA_THEME);
    assert(strstr(texts[0], "Plain") && !values[2]);
    for (int i = 0; i < 6; ++i) app_event(EV_DIGAMMA_THEME);
    assert(strstr(texts[0], "Atomic Purple") && values[2] == 1);
    shell_tiles = 0;
    app_event(PHONE_EV_LEFT | EV_DIGAMMA_THEME);
    app_event(EV_DIGAMMA_SCALING);
    assert(strstr(texts[0], "Rayquaza SP") && values[2] == 2 && shell_tiles == 0x1ff);
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "X/O swapped"));
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "Standard"));
    app_event(PHONE_EV_LEFT | EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "X/O swapped"));
    assert(values[6] == VICE_PINK_DARK && !strcmp(texts[7], style_labels[VICE_PINK_DARK]));
    app_event(PHONE_EV_PAGE(0));
    assert(values[6] == VICE_PINK_DARK && strstr(texts[7], "Quick Resume"));
    app_event(PHONE_EV_PAGE(3));
    assert(values[6] == VICE_PINK_DARK && values[0] == 1 && !strcmp(texts[7], "Game Boy Color"));
    app_event(PHONE_EV_PAGE(0));
    assert(values[6] == VICE_PINK_DARK);
    app_event(PHONE_EV_PAGE(1));
    advance(50);
    assert(values[2] == 115 && !values[6] && audio_enabled);
    buttons = edges = PHONE_PAD_L1;
    advance(94);
    assert(values[6] == 1 && strstr(texts[4], "Circle A") && strstr(texts[4], "Cross B"));
    assert(strstr(texts[2], "L1 + R1") && strstr(texts[9], "L3"));
    accelerator = 0;
    advance(5);
    accelerator = edges = PHONE_PAD_R2;
    advance(6);
    assert(audio_enabled && volume == 90 && values[6] == 1);
    for (int mute = 1; mute >= 0; --mute) {
        buttons = PHONE_PAD_L1 | PHONE_PAD_R1;
        edges = PHONE_PAD_R1;
        advance(3);
        assert(audio_enabled == !mute);
        buttons = PHONE_PAD_L1;
        advance(3);
    }
    buttons = 0;
    advance(6);
    assert(audio_enabled && !values[6]);
    tap(PHONE_PAD_CIRCLE);
    assert(requested == -1 && audio_enabled);
    upstream_exit(0);
    app_event(PHONE_EV_PAGE(1));
    advance(30);
    assert(audio_enabled && !values[6]);
    puts("PS5 app flow passed with R2 held across launch, controls, mute, tools and fast-forward.");
}
