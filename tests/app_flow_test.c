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
void phone_page(int n) { requested = n; }
static int shown, pad_available, audio_enabled, audio_ticks, pictures, pcm_batches;
static enum digamma_output output;
static enum digamma_speakers speakers;
static uint32_t capabilities;
static unsigned volume, wallpaper_updates, thumbnails, shell_tiles;
static uint8_t last_wallpaper[16384];
static int lid_active, lid_changes;
static uint8_t last_tiles[9][16384];
static uint16_t buttons, edges, accelerator;
static int32_t values[PHONE_INTS];
static char texts[PHONE_TEXTS][256];
static uint8_t last_frame[DIGAMMA_FRAME_BYTES], baseline[DIGAMMA_FRAME_BYTES];

enum { VICE_PINK_DARK = 7, MENU_STYLES = 8 };
_Static_assert(PIC_WALLPAPER == 10 && sizeof wallpapers == MENU_STYLES * sizeof last_wallpaper,
               "Expected one BC7 wallpaper per menu style");
static const char *const style_labels[MENU_STYLES] = {
    "iPhone", "iPhone Dark",
    "Liquid Glass", "Liquid Glass Dark",
    "Golden Hour", "Vice Pink",
    "Golden Hour Dark", "Vice Pink Dark",
};

static int home_icon = -1, home_splash = -1;
static int art_index(const uint8_t *pixels, const uint8_t art[][65536])
{
    for (int i = 0; i < MENU_STYLES; ++i)
        if (!memcmp(pixels, art[i], sizeof art[i])) return i;
    assert(0 && "unknown launch artwork");
    return -1;
}

void digamma_startup_art(const uint8_t *icon, const uint8_t *splash)
{
    assert(home_icon == -1 && home_splash == -1);
    home_icon = art_index(icon, launcher_icons);
    home_splash = art_index(splash, launch_displays);
}

void digamma_confirm_tiles(void) { assert(shown); }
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
int phone_picture(int i, const void *bc7, uint32_t size)
{
    if (i == PIC_LID) {
        assert((!bc7 && !size) || (size == sizeof sp_lid && !memcmp(bc7, sp_lid, size)));
        lid_active = bc7 != NULL;
        ++lid_changes;
        return 0;
    }
    if (i != PIC_DISPLAY) {
        assert(i >= PIC_SHELL0 && i <= PIC_THUMBNAIL);
        assert(bc7 && size == 16384);
        if (i < PIC_WALLPAPER) {
            shell_tiles |= 1u << (i - PIC_SHELL0);
            memcpy(last_tiles[i - PIC_SHELL0], bc7, size);
        }
        if (i == PIC_WALLPAPER) {
            memcpy(last_wallpaper, bc7, sizeof last_wallpaper);
            ++wallpaper_updates;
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
    assert(route == OUTPUT_PHONE && where >= SPEAKERS_TV && where <= SPEAKERS_BOTH);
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
    assert(values[5] == 45 && volume == 45 && !audio_enabled);
    tap(PHONE_PAD_CROSS);
    assert(!volume && !values[5]);
    tap(PHONE_PAD_CROSS);
    assert(volume == 45);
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
    assert(audio_enabled && !values[6] && values[4] == 3 && !strcmp(texts[5], " "));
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

/* Activating a cartridge requests the player page. Playback waits until
 * the host confirms that the page has opened. */
static void browser_event(int row)
{
    assert(row >= 0 && row < 5 && !audio_enabled && requested == -1);
    int valid = row < values[0];
    int frames = pictures;
    int32_t fields[PHONE_INTS];
    char labels[sizeof texts];
    memcpy(fields, values, sizeof fields);
    memcpy(labels, texts, sizeof labels);
    app_event(EV_DIGAMMA_CART0 + row);
    assert(requested == (valid ? 1 : -1));
    assert(!audio_enabled && pictures == frames);
    assert(!memcmp(fields, values, sizeof fields) && !memcmp(labels, texts, sizeof labels));
}

static void upstream_start(int row)
{
    assert(row < values[0] && !values[1]);
    char expected[sizeof texts[0]];
    strcpy(expected, texts[row]);
    assert(expected[0] && strncmp(expected, "> ", 2));
    browser_event(row);
    assert(requested == 1);
    requested = -1;
    app_event(PHONE_EV_PAGE(1));
    assert(!strcmp(texts[0], expected) && !values[1] && !values[6]);
}

static void check_launch(void)
{
    int resume = values[1], style = values[6];
    assert(!audio_enabled && !pictures && !values[4]);
    assert(home_splash == style);
    /* The host starts the app in the background, long before the first open. */
    advance(300);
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
    assert(values[1] == resume && !pictures && !audio_enabled);
    puts("Launch timing, menu restoration and Quick Resume availability passed.");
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
    assert(requested == destination && !audio_enabled && values[4] != 3);
    app_event(PHONE_EV_PAGE(destination));
    requested = -1;
}

static void check_control_lock(int initial)
{
    capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE | PH_CAP_PAD | PH_CAP_AUDIO | PH_CAP_OPTIONS;
    shown = pad_available = 1;
    app_event(PHONE_EV_PAGE(8));
    assert((values[2] < 4) == initial && values[4] == 0);
    app_event(initial ? EV_DIGAMMA_LOCK : PHONE_EV_LEFT | EV_DIGAMMA_LOCK);
    const int locked = !initial;
    assert((values[2] < 4) == locked && volume == 50 && !audio_enabled);
    app_event(PHONE_EV_PAGE(0));
    app_event(PHONE_EV_PAGE(4));
    upstream_start(0);
    advance(24);
    assert((values[4] == 3) == locked && audio_enabled && pictures && pcm_batches);
    for (int i = 0; i < 4; ++i) {
        tap(PHONE_PAD_UP << i);
        tap(PHONE_PAD_TRIANGLE << i);
        assert((values[4] == 3) == locked && requested == -1 && audio_enabled);
    }
    app_event(EV_DIGAMMA_LOCK); /* A stale menu event can't change the preference. */
    buttons = edges = PHONE_PAD_L3;
    advance(5);
    assert(!audio_enabled && (values[4] == 3) == locked && strstr(texts[5], "x"));
    buttons = 0;
    advance(5);
    tap(PHONE_PAD_R3);
    assert(values[6] == 2 && (values[4] == 3) == locked);
    tap(PHONE_PAD_DOWN);
    assert(values[0] == 2 && (values[4] == 3) == locked);
    tap(PHONE_PAD_TRIANGLE);
    assert(audio_enabled && (values[4] == 3) == locked);
    shown = 0;
    app_event(PHONE_EV_HIDDEN);
    assert(values[4] != 3 && !audio_enabled);
    shown = 1;
    advance(12);
    assert(audio_enabled && (values[4] == 3) == locked);
    upstream_exit(4);
    app_event(PHONE_EV_PAGE(8));
    assert((values[2] < 4) == locked && values[4] == 0);
    printf("Control lock %s, gameplay, Game tools, hide, return and exit passed.\n", locked ? "on" : "off");
}

static void upstream_sound_settings(void)
{
    static const char *const labels[] = {"TV", "Controller", "Both", "None"};
    static const int steps[] = {0, 1, 2, 3, 2, 1, 0, 3, 0, 1, 2};
    /* The guide muted the game. Cycle in both directions, including wrap. */
    int last = 3;
    assert(!strcmp(texts[4], labels[last]));
    for (unsigned i = 0; i < sizeof steps / sizeof *steps; ++i) {
        int index = steps[i];
        app_event(EV_DIGAMMA_AUDIO | (index == (last + 1) % 4 ? 0 : PHONE_EV_LEFT));
        assert(!strcmp(texts[4], labels[index]) && !audio_enabled);
        assert(volume == (index == 3 ? 0u : 45u));
        if (index != 3) assert(output == OUTPUT_PHONE && speakers == (enum digamma_speakers)(index + 1));
        last = index;
    }
}

static void upstream_speed_settings(void)
{
    /* Start at the 4x target selected in Game tools. */
    static const char *const next[] = {"8x", "1.5x", "2x", "3x", "4x"};
    assert(strstr(texts[8], "4x") && !strcmp(texts[6], "Hold"));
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
    values[6] = 2;
    app_init();
    if (!strncmp(mode, "cold-art-", 9)) {
        int style, choice;
        assert(sscanf(mode, "cold-art-%d-%d", &style, &choice) == 2);
        int expected = choice ? choice - 1 : style;
        assert(home_icon == expected);
        assert(home_splash == style && volume == 100);
        if (!choice) check_launch();
        app_event(PHONE_EV_PAGE(8));
        assert(values[0] == choice);
        app_event(PHONE_EV_LEFT | EV_DIGAMMA_ICON);
        assert(values[0] == (choice + 8) % 9);
        app_event(EV_DIGAMMA_ICON);
        assert(values[0] == choice);
        app_event(EV_DIGAMMA_ICON);
        assert(values[0] == (choice + 1) % 9);
        app_event(EV_DIGAMMA_STYLE);
        assert(values[6] == (style + 1) % MENU_STYLES && values[0] == (choice + 1) % 9);
        app_event(PHONE_EV_HIDDEN);
        app_event(PHONE_EV_GAME);
        assert(home_icon == expected && home_splash == style && !pictures && !audio_enabled);
        return 0;
    }
    check_launch();
    assert(wallpaper_updates && shell_tiles == (1u << (PIC_WALLPAPER - PIC_SHELL0)) - 1);
    if (!strcmp(mode, "lock-on") || !strcmp(mode, "lock-off")) {
        check_control_lock(!strcmp(mode, "lock-on"));
        return 0;
    }
    if (!strncmp(mode, "upgrade-", 8)) {
        /* 0.2.8 offers the mixer before Options capture was introduced.
         * Old FruityMusic preferences must not change the selected route. */
        capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE | PH_CAP_PAD | PH_CAP_AUDIO;
        shown = pad_available = 1;
        app_event(PHONE_EV_PAGE(8));
        assert(strstr(texts[3], mode[8] == '2' ? "Standard" : "Square/Triangle"));
        assert(!strcmp(texts[4], "Both") && output == OUTPUT_PHONE);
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
    if (!strcmp(mode, "restart")) {
        /* Cold start, after a separate process exits with a live game. */
        assert(values[6] == VICE_PINK_DARK);
        assert(lid_active && !memcmp(last_tiles, shells[7], sizeof last_tiles));
        assert(values[1] && volume == 40 && !strstr(texts[7], "Quick Resume") && strstr(texts[7], ".gbc"));
        capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE | PH_CAP_PAD | PH_CAP_AUDIO | PH_CAP_OPTIONS;
        shown = pad_available = 1;
        accelerator = edges = PHONE_PAD_R2;
        app_event(PHONE_EV_PAGE(1));
        advance(100);
        assert(pictures && audio_enabled && strstr(texts[0], ".gbc") && values[4] == 3);
        assert(values[2] == 115 && !values[6] && ps5_state_exists(3));
        app_event(PHONE_EV_PAGE(0));
        assert(values[6] == VICE_PINK_DARK);
        app_event(PHONE_EV_PAGE(8));
        assert(values[6] == VICE_PINK_DARK && !strcmp(texts[7], style_labels[VICE_PINK_DARK]));
        assert(strstr(texts[8], "4x"));
        assert(strstr(texts[3], "X/O swapped") && strstr(texts[6], "Toggle"));
        assert(!strcmp(texts[4], "Both") && output == OUTPUT_PHONE && speakers == SPEAKERS_BOTH);
        assert(strstr(texts[0], "Rayquaza SP") && values[2] == 2 && strstr(texts[9], "40%"));
        puts("Quick Resume and settings survived a process restart.");
        return 0;
    }
    assert(!*mode && volume == 50);
    assert(!values[6] && !strcmp(texts[1], "1 game") && !values[1]);  // GBC shelf and no loaded game
    app_event(PHONE_EV_PAGE(3));
    assert(values[0] == 1 && strstr(texts[0], ".gbc") && !strcmp(texts[7], "Game Boy Color"));
    assert(!strcmp(texts[5], "1 game"));
    for (int row = 1; row < 5; ++row) browser_event(row);
    upstream_start(0);

    capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE;
    advance(2);
    assert(strstr(texts[5], "FruitBasket 0.2.9") && !pictures && !audio_enabled);
    assert(requested == 3);
    app_event(PHONE_EV_PAGE(3));
    assert(strstr(texts[5], "FruitBasket 0.2.9"));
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
    /* Reproduce the reported SP -> panel failure in both directions, including
     * Plain. All nine positions must belong to one skin on every selection. */
    int lid_before = lid_changes;
    for (int pass = 0; pass < 2; ++pass) {
        for (int step = 1; step <= 17; ++step) {
            int skin = (pass ? 17 - step : step) % 17;
            shell_tiles = 0;
            app_event(EV_DIGAMMA_THEME | (pass ? PHONE_EV_LEFT : 0));
            assert(!strcmp(texts[0], skin_names[skin]) && shell_tiles == 0x1ff);
            assert(!memcmp(last_tiles, shells[skin], sizeof last_tiles));
            assert(lid_active == (skin == 7));
        }
    }
    assert(lid_changes == lid_before + 34);
    puts("All controller skins round-trip with a single lower grid and independent lid.");
    assert(strstr(texts[1], "Integer") && !strcmp(texts[4], "None"));
    app_event(EV_DIGAMMA_THEME);
    assert(strstr(texts[0], "Atomic Pink") && !strcmp(texts[4], "None"));
    upstream_sound_settings();
    upstream_speed_settings();
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "Square/Triangle"));
    app_event(PHONE_EV_PAGE(0));
    assert(!strcmp(texts[1], "1 game") && values[1] == 1);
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
    assert(strstr(texts[6], "Toggle") && !strcmp(texts[4], "Both"));
    upstream_styles();
    app_event(PHONE_EV_LEFT | EV_DIGAMMA_VOLUME);
    assert(volume == 40 && values[5] == 40);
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
    assert(values[6] == VICE_PINK_DARK && strstr(texts[7], ".gbc"));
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
    assert(audio_enabled && volume == 40 && values[6] == 1);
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
