/* Headless UI test using a scratch copy of the generated cartridges.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "player.c"
#include "sunset.h"
#include <stdlib.h>
#include <wchar.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "player_test.c:%d: %s failed (page %d, row %d, %s)\n", \
            __LINE__, #test, ui.page, ui.cursor, ui.notice); \
    exit(1); \
} } while (0)

static const uint8_t *image;
static double now;

static void check_axes(XINPUT_GAMEPAD p, enum screen page, unsigned expected)
{
    CHECK(gamepad_input(&p, page) == expected);
    p.sThumbLX = p.sThumbRY = INT16_MIN;
    p.sThumbLY = p.sThumbRX = INT16_MAX;
    CHECK(gamepad_input(&p, page) == expected);
    p.sThumbLX = p.sThumbRY = INT16_MAX;
    p.sThumbLY = p.sThumbRX = INT16_MIN;
    CHECK(gamepad_input(&p, page) == expected);
}

static void check_gamepad(void)
{
    /* Every digital button and either trigger delay the return to VODKA.
     * Releasing the stick clicks alone is insufficient while a D-pad
     * direction is still down. Stick motion never delays that return. */
    XINPUT_GAMEPAD held = {.sThumbLX = INT16_MIN, .sThumbRY = INT16_MAX};
    CHECK(!buttons_held(&held));
    for (unsigned bit = 0; bit < 16; ++bit) {
        held.wButtons = (WORD)(1u << bit);
        CHECK(buttons_held(&held));
    }
    held.wButtons = XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_DPAD_UP |
                    XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    CHECK(buttons_held(&held));
    held.wButtons &= XINPUT_GAMEPAD_DPAD_UP;
    CHECK(buttons_held(&held));
    held.wButtons = 0;
    held.bLeftTrigger = held.bRightTrigger = XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
    CHECK(!buttons_held(&held));
    held.bLeftTrigger++;
    CHECK(buttons_held(&held));
    held.bLeftTrigger = 0;
    for (int level = 0; level <= 255; ++level) {
        held.bRightTrigger = (BYTE)level;
        CHECK(!buttons_held(&held));
    }

    static const struct { WORD buttons; unsigned expected; } cases[] = {
        {0, 0},
        {XINPUT_GAMEPAD_DPAD_UP, DIGAMMA_UP},
        {XINPUT_GAMEPAD_DPAD_DOWN, DIGAMMA_DOWN},
        {XINPUT_GAMEPAD_DPAD_LEFT, DIGAMMA_LEFT},
        {XINPUT_GAMEPAD_DPAD_RIGHT, DIGAMMA_RIGHT},
        {XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_LEFT, DIGAMMA_UP | DIGAMMA_LEFT},
        {XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_RIGHT, DIGAMMA_UP | DIGAMMA_RIGHT},
        {XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT, DIGAMMA_DOWN | DIGAMMA_LEFT},
        {XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_RIGHT, DIGAMMA_DOWN | DIGAMMA_RIGHT},
        {XINPUT_GAMEPAD_START, DIGAMMA_START},
        {XINPUT_GAMEPAD_BACK, DIGAMMA_SELECT},
    };
    static const struct {
        WORD button;
        unsigned play, menu, locked, genesis, shortcuts;
    } profiles[] = {
        {XINPUT_GAMEPAD_X, PAD_X, FB_DIGAMMA_TRIANGLE, FB_DIGAMMA_TRIANGLE, FB_DIGAMMA_L2, FB_DIGAMMA_TRIANGLE},
        {XINPUT_GAMEPAD_Y, PAD_Y, REFRESH, FB_DIGAMMA_L3, FB_DIGAMMA_R2, FB_DIGAMMA_L3},
        {XINPUT_GAMEPAD_LEFT_SHOULDER, PAD_LB, FB_DIGAMMA_L2, FB_DIGAMMA_L2, FB_DIGAMMA_L3, FB_DIGAMMA_L2},
        {XINPUT_GAMEPAD_RIGHT_SHOULDER, PAD_RB, DIGAMMA_START, FB_DIGAMMA_R2, FB_DIGAMMA_TRIANGLE, DIGAMMA_START},
        {0, PAD_LT, TOGGLE_AUDIO, 0, 0, FB_DIGAMMA_R2},
    };
    for (enum screen page = HOME; page <= PLAY; ++page) {
        for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
            XINPUT_GAMEPAD p = {.wButtons = cases[i].buttons};
            check_axes(p, page, cases[i].expected);
        }
        for (size_t i = 0; i < sizeof profiles / sizeof *profiles; ++i) {
            XINPUT_GAMEPAD p = {.wButtons = profiles[i].button, .bLeftTrigger = profiles[i].button ? 0 : 150, .bRightTrigger = 255};
            unsigned expected = page == PLAY ? profiles[i].play : profiles[i].menu;
            check_axes(p, page, expected);
            if (page != PLAY) continue;
            CHECK(cartridge_input(expected, 0, 0) == profiles[i].locked);
            CHECK(cartridge_input(expected, 0, 1) == profiles[i].genesis);
            CHECK(cartridge_input(expected, 1, 0) == profiles[i].shortcuts);
            CHECK(cartridge_input(expected, 1, 1) == profiles[i].shortcuts);
        }
        XINPUT_GAMEPAD p = {.wButtons = XINPUT_GAMEPAD_LEFT_THUMB};
        CHECK(gamepad_input(&p, page) == (page == PLAY ? PAD_L3 : HELP));
        p.wButtons = XINPUT_GAMEPAD_RIGHT_THUMB;
        CHECK(gamepad_input(&p, page) == (page == PLAY ? PAD_R3 : BACK));
        p.wButtons = XINPUT_GAMEPAD_A;
        CHECK(gamepad_input(&p, page) == (page == PLAY ? DIGAMMA_A : DIGAMMA_A | CONFIRM));
        p.wButtons = XINPUT_GAMEPAD_B;
        CHECK(gamepad_input(&p, page) == (page == PLAY ? DIGAMMA_B : BACK));
        unsigned lt = page == PLAY ? PAD_LT : TOGGLE_AUDIO;
        p = (XINPUT_GAMEPAD){.bLeftTrigger = 149, .bRightTrigger = 149};
        CHECK(gamepad_input(&p, page) == 0);
        p.bRightTrigger = 150;
        CHECK(gamepad_input(&p, page) == 0);
        p.bRightTrigger = 149;
        p.bLeftTrigger = 150;
        CHECK(gamepad_input(&p, page) == lt);
        p.bLeftTrigger = p.bRightTrigger = 255;
        CHECK(gamepad_input(&p, page) == lt);
    }
}

/* Drive the real state machine with a synthetic clock and no live devices. */
static int step(unsigned held)
{
    now += 0.02;
    image = NULL;
    int result = tick(now, held, &image);
    CHECK(!audio && (result <= 0 || image));
    int locked = ui.page == PLAY && (!ui.pad_shortcuts || ui.tools);
    CHECK(controller_route() == (!locked ? PAD_NORMAL :
          ui.prefs[GTA_STICKS] && !ui.tools ? PAD_STICKS : PAD_QUIET));
    if (result > 0) CHECK(result == (locked ? FRAME_PAD_LOCKED : 1));
    return result > 0 ? 1 : result;
}

static void press(unsigned keys)
{
    CHECK(step(0) >= 0);
    CHECK(step(keys) == 1);
}

static void open_test_settings(void)
{
    CHECK(ui.page == HOME && !ui.cursor);
    press(DIGAMMA_UP);
    if (ui.cursor == SYSTEMS+1) press(DIGAMMA_UP); /* Quick Resume */
    CHECK(ui.cursor == SYSTEMS);
    press(CONFIRM);
}

static void check_menu_preferences(void)
{
    /* Use the scratch settings path initialized by the preceding player run. */
    static const uint8_t old_style[] = {SKIN_PINK, 0, 1, 0, 1, 0, GOLDEN_HOUR_DARK};
    CHECK(!digamma_replace_save(settings, old_style, sizeof old_style));
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    CHECK(!memcmp(ui.prefs,old_style,sizeof old_style) && !ui.prefs[GTA_STICKS]);
    open_test_settings();
    for (int i = 0; i < 4; ++i) press(DIGAMMA_UP);
    CHECK(ui.page == SETTINGS && ui.cursor == GTA_STICKS);
    press(CONFIRM);
    CHECK(ui.prefs[GTA_STICKS] && controller_route() == PAD_NORMAL);
    digamma_shutdown();
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    CHECK(!memcmp(ui.prefs,old_style,sizeof old_style) && ui.prefs[GTA_STICKS]);
    digamma_shutdown();

    static const uint8_t legacy[] = {2, 1, 1, 1, 1, 1};
    CHECK(!digamma_replace_save(settings, legacy, sizeof legacy));
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    CHECK(!memcmp(ui.prefs, legacy, sizeof legacy) && ui.prefs[MENU_STYLE] == IPHONE && !ui.prefs[GTA_STICKS]);
    uint8_t original[sizeof legacy] = {0};
    CHECK(!digamma_read_save(settings, original, sizeof original));
    CHECK(!memcmp(original, legacy, sizeof legacy));

    CHECK(step(0) == 1);
    open_test_settings();
    CHECK(ui.page == SETTINGS);
    static const int order[] = {MENU_STYLE, THEME, SCALING, VIDEO, SWAP, GTA_STICKS, SPEED, MUTE, BACKEND};
    for (int i = 0; i < OPTIONS; ++i) {
        CHECK(ui.cursor == order[i] && (int)option_at_row(i) == order[i]);
        press(DIGAMMA_DOWN);
    }
    CHECK(ui.cursor == MENU_STYLE);
    static const uint8_t styles[] = {
        IPHONE, IPHONE_DARK, LIQUID_GLASS, LIQUID_GLASS_DARK,
        GOLDEN_HOUR, VICE_PINK, GOLDEN_HOUR_DARK, VICE_PINK_DARK
    };
    _Static_assert(MENU_STYLES == sizeof styles, "Test every menu style");
    for (int i = 1; i <= MENU_STYLES; ++i) {
        press(i == 1 ? CONFIRM : DIGAMMA_RIGHT);
        CHECK(ui.prefs[MENU_STYLE] == styles[i % MENU_STYLES]);
        digamma_shutdown();
        CHECK(init() && lock != INVALID_HANDLE_VALUE);
        CHECK(ui.prefs[MENU_STYLE] == styles[i % MENU_STYLES]);
        CHECK(!memcmp(ui.prefs, legacy, sizeof legacy));
        open_test_settings();
        CHECK(ui.page == SETTINGS && ui.cursor == MENU_STYLE);
    }
    for (int i = MENU_STYLES-1; i >= VICE_PINK; --i) {
        press(DIGAMMA_LEFT);
        CHECK(ui.prefs[MENU_STYLE] == styles[i]);
    }
    digamma_shutdown();

    /* Start at legacy Plain, restart after every edit, then cycle backwards. */
    static const uint8_t cycle[] = {
        SKIN_PLAIN, SKIN_PIKACHU, SKIN_BULBASAUR, SKIN_CHARMANDER, SKIN_SQUIRTLE,
        SKIN_RAYQUAZA_SP, SKIN_BLACK, SKIN_PINK
    };
    _Static_assert(SKIN_PLAIN == 2, "Keep legacy Plain profiles valid");
    _Static_assert(SKIN_COUNT == sizeof cycle, "Test every game skin");
    for (int i = 0; i <= SKIN_COUNT; ++i) {
        CHECK(init() && lock != INVALID_HANDLE_VALUE);
        CHECK(ui.prefs[THEME] == cycle[i % SKIN_COUNT] && ui.prefs[MENU_STYLE] == VICE_PINK);
        CHECK(!memcmp(ui.prefs+1, legacy+1, sizeof legacy-1));
        CHECK(step(0) == 1);
        open_test_settings();
        press(DIGAMMA_DOWN);
        CHECK(ui.page == SETTINGS && ui.cursor == THEME);
        if (i == SKIN_COUNT) break;
        press(DIGAMMA_RIGHT);
        digamma_shutdown();
    }
    for (int i = SKIN_COUNT-1; i >= 0; --i) {
        press(DIGAMMA_LEFT);
        CHECK(ui.prefs[THEME] == cycle[i] && ui.prefs[MENU_STYLE] == VICE_PINK);
    }
    digamma_shutdown();
}

/* Read the GBA guest's backdrop after the full controller-to-core path.
 * Return an RGB bit mask from the middle of the phone's BGRX display. */
static unsigned gba_sample(XINPUT_GAMEPAD p)
{
    CHECK(step(gamepad_input(&p, ui.page)) == 1);
    const uint8_t *pixel = image + 4 * (389 * PC_WIDTH + PC_WIDTH / 2);
    return (pixel[2] > 127) * 4 + (pixel[1] > 127) * 2 + (pixel[0] > 127);
}

static unsigned gba_color(XINPUT_GAMEPAD p)
{
    for (int i = 0; i < 3; ++i) gba_sample(p);
    return gba_sample(p);
}

static void check_gba_profile(int shortcuts)
{
    CHECK(ui.pad_shortcuts == shortcuts);
    XINPUT_GAMEPAD p = {.wButtons = XINPUT_GAMEPAD_START};
    CHECK(gba_color(p) == 6);               /* Yellow, Start. */
    p.wButtons = XINPUT_GAMEPAD_BACK;
    CHECK(gba_color(p) == 1);               /* Blue, Select. */
    p.wButtons = XINPUT_GAMEPAD_LEFT_SHOULDER;
    CHECK(gba_color(p) == 7);               /* White, L. */
    p = (XINPUT_GAMEPAD){.bRightTrigger = 255};
    CHECK(gba_color(p) == 4 && !ui.fast); /* GTA throttle only. */
    if (shortcuts) {
        p.bLeftTrigger = 255;
        CHECK(gba_color(p) == 2 && !ui.tools && !ui.fast); /* Green, R. */
    }
    p = (XINPUT_GAMEPAD){.wButtons = XINPUT_GAMEPAD_RIGHT_SHOULDER};
    CHECK(gba_color(p) == (shortcuts ? 6 : 2));

    /* Catch even a single phantom Start or R while the old frame clears. */
    p.wButtons |= XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    for (int i = 0; i < 3; ++i) CHECK(gba_sample(p) != (shortcuts ? 2 : 6));
    CHECK(gba_sample(p) == 4 && ui.pad_shortcuts != shortcuts);
    p.wButtons = XINPUT_GAMEPAD_RIGHT_SHOULDER;
    for (int i = 0; i < 4; ++i) CHECK(gba_sample(p) == 4);
    CHECK(step(0) == 1);
    CHECK(gba_color(p) == (shortcuts ? 2 : 6));
}

static void check_pad_shortcuts(void)
{
    static const unsigned locked[] = {0, PAD_L3, 0, PAD_R3, 0};
    for (size_t i = 0; i < sizeof locked / sizeof *locked; ++i) {
        CHECK(step(locked[i]) >= 0 && ui.page == PLAY && !ui.pad_shortcuts);
        CHECK(!ui.help && ui.prefs[MUTE]);
    }

    /* Stagger clicks, release one, then squeeze again before releasing both. */
    unsigned both = PAD_L3 | PAD_R3;
    ui.pad = 1;
    CHECK(step(PAD_R3) >= 0 && !ui.pad_shortcuts);
    CHECK(ui.pad_hint);
    for (int i = 0; i < 8; ++i) CHECK(step(both) >= 0 && ui.pad_shortcuts && !ui.help);
    now += 3.1;
    CHECK(step(both) == 1 && !ui.pad_hint && ui.pad_shortcuts);
    CHECK(step(PAD_L3) >= 0 && !ui.help);
    CHECK(step(both) >= 0 && ui.pad_shortcuts);
    CHECK(step(PAD_R3) >= 0 && step(0) >= 0 && ui.page == PLAY && ui.pad_shortcuts);
    XINPUT_GAMEPAD p = {.wButtons = XINPUT_GAMEPAD_B};
    CHECK(gba_color(p) == 5 && ui.page == PLAY);

    /* Hold Help for both sound toggles to keep the output device closed. */
    CHECK(step(PAD_L3) >= 0 && ui.help);
    CHECK(step(PAD_L3 | PAD_LT) >= 0 && ui.help && !ui.prefs[MUTE]);
    CHECK(step(PAD_L3 | PAD_LT) >= 0 && !ui.prefs[MUTE]);
    CHECK(step(PAD_L3) >= 0 && ui.help);
    CHECK(step(PAD_L3 | PAD_LT) >= 0 && ui.prefs[MUTE]);
    CHECK(step(0) >= 0 && !ui.help);

    CHECK(step(PAD_L3) >= 0 && ui.help);
    CHECK(step(both) >= 0 && !ui.pad_shortcuts && !ui.help);
    CHECK(step(PAD_R3) >= 0 && step(0) >= 0 && ui.page == PLAY);
    CHECK(step(both) >= 0 && ui.pad_shortcuts && step(0) >= 0);
    /* R3 first must cancel the pending Back when L3 joins the chord. */
    CHECK(step(PAD_R3) >= 0 && step(both) >= 0 && !ui.pad_shortcuts);
    CHECK(step(0) >= 0 && ui.page == PLAY);
    CHECK(step(both) >= 0 && ui.pad_shortcuts && step(0) >= 0);

    /* A long press must never become Back on release, even with the throttle down. */
    p.bRightTrigger = 255;
    XINPUT_GAMEPAD boost = {.wButtons=XINPUT_GAMEPAD_RIGHT_THUMB, .bRightTrigger=255};
    CHECK(step(gamepad_input(&boost, PLAY)) >= 0 && !ui.fast);
    now += .30;
    CHECK(step(gamepad_input(&boost, PLAY)) == 1 && ui.fast);
    CHECK(step(gamepad_input(&p, PLAY)) == 1 && ui.page == PLAY && !ui.fast);
    /* A short R3 acts on release. Held B must not fire a second Back. */
    p.wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
    CHECK(step(gamepad_input(&p,ui.page)) >= 0 && ui.page == PLAY);
    p.wButtons = XINPUT_GAMEPAD_B;
    CHECK(step(gamepad_input(&p,ui.page)) == 1 && ui.page == LIBRARY && !armed);
    for (int i = 0; i < 8; ++i)
        CHECK(step(gamepad_input(&p,ui.page)) >= 0 && ui.page == LIBRARY && !armed);
    CHECK(step(0) >= 0 && armed);
    press(CONFIRM);
    CHECK(ui.page == PLAY && !ui.pad_shortcuts && ui.pad_hint && step(0) >= 0 && armed);
    p.wButtons = XINPUT_GAMEPAD_RIGHT_SHOULDER;
    CHECK(gba_color(p) == 2);
    CHECK(step(both | PAD_RB) == 1 && ui.pad_shortcuts && !digamma_update(0, NULL));
    CHECK(step(both | PAD_RB) == 1 && !armed && !ui.pad_shortcuts);
    CHECK(step(PAD_RB) == 0 && !armed);
    CHECK(step(0) == 1 && armed && ui.page == PLAY);
    CHECK(gba_color(p) == 2);
    ui.pad = 0;
    CHECK(step(HELP) == 1 && ui.help);
    CHECK(step(HELP | TOGGLE_AUDIO) == 1 && !ui.prefs[MUTE]);
    CHECK(step(HELP) >= 0 && step(HELP | TOGGLE_AUDIO) == 1 && ui.prefs[MUTE]);
    CHECK(step(0) == 1 && !ui.help);
    press(BACK);
    CHECK(ui.page == LIBRARY && !armed);
}

static void check_gba_controls(int builtin)
{
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    ui.prefs[MUTE] = 1;
    ui.prefs[SWAP] = 0;
    ui.prefs[GTA_STICKS] = 0;
    ui.prefs[BACKEND] = builtin;
    CHECK(step(0) == 1);
    open_shelf(DIGAMMA_SECTION_GBA);
    press(CONFIRM);
    CHECK(ui.page == PLAY && !armed);
    XINPUT_GAMEPAD p = {.sThumbLX = INT16_MAX, .sThumbRY = INT16_MIN};
    CHECK(gba_color(p) == 4 && armed);  /* Red, idle even with sticks held. */
    CHECK(controller_route() == PAD_QUIET);
    ui.prefs[GTA_STICKS] = 1;
    CHECK(gba_color(p) == 4 && controller_route() == PAD_STICKS);
    p.wButtons = XINPUT_GAMEPAD_X;
    CHECK(gba_color(p) == 4 && ui.page == PLAY && !ui.help && ui.prefs[MUTE]);
    p.wButtons |= XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B;
    CHECK(cartridge_input(gamepad_input(&p,ui.page),0,0) ==
          (DIGAMMA_A | DIGAMMA_B | FB_DIGAMMA_TRIANGLE));
    p.wButtons = XINPUT_GAMEPAD_B;
    CHECK(!ui.pad_shortcuts && gba_color(p) == 5 && ui.page == PLAY); /* Magenta, B. */
    p.wButtons = XINPUT_GAMEPAD_DPAD_RIGHT;
    CHECK(gba_color(p) == 3);           /* Cyan, right. */
    check_gba_profile(0);
    check_gba_profile(1);
    check_pad_shortcuts();
    printf("B, D-pad, Start, Select, shoulders and shortcut lock passed in %s mGBA.\n", ui.retro ? "libretro" : "built-in");
    digamma_shutdown();
}

static void snapshot(const char *directory, const char *name)
{
    char path[DIGAMMA_PATH_CAP];
    int n = snprintf(path, sizeof path, "%s/%s.bgra", directory, name);
    CHECK(image && n > 0 && n < DIGAMMA_PATH_CAP);
    FILE *file = fopen(path, "wb");
    CHECK(file && fwrite(image, PC_WIDTH * PC_HEIGHT * 4, 1, file) == 1);
    CHECK(!fclose(file));
}

/* Capture equivalent screens with short and long labels in every style. */
static void style_snapshots(const char *directory, struct ui mock, const char *name)
{
    static const char *styles[] = {
        "iphone","iphone-dark","glass","glass-dark",
        "golden-hour","vice-pink","golden-hour-dark","vice-pink-dark"
    };
    _Static_assert(sizeof styles / sizeof *styles == MENU_STYLES, "Capture every menu style");
    uint32_t hashes[MENU_STYLES];
    for (int i = 0; i < MENU_STYLES; ++i) {
        mock.prefs[MENU_STYLE] = i;
        image = view_draw(&mock, (struct digamma_video){0});
        uint32_t hash = 0;
        for (int j = 0; j < PC_WIDTH * PC_HEIGHT; j += 127)
            hash = hash * 16777619u ^ image[4*j];
        CHECK(hash);
        for (int k = 0; k < i; ++k) CHECK(hash != hashes[k]);
        hashes[i] = hash;
        char file[64];
        snprintf(file,sizeof file,"%s-%s",styles[i],name);
        snapshot(directory,file);
    }
}

static uint32_t sample(int y0);

/* Check the LCD edges independently of the renderer. The entire image outside
 * the game must be identical to the unloaded skin, including the nameplate. */
static void check_sp_display(void)
{
    static const struct { int w, h, fit_w, fit_h, multiplier; } cases[] = {
        {240, 160, 660, 440, 2}, {160, 144, 489, 440, 3},
        {256, 240, 469, 440, 1}, {256, 224, 503, 440, 1}, {320, 224, 629, 440, 1}
    };
    static uint8_t frame[240][320][4], empty[PC_HEIGHT][PC_WIDTH][4];
    memset(frame,255,sizeof frame);
    struct ui mock = {.page = PLAY, .prefs = {[THEME] = SKIN_RAYQUAZA_SP}};
    memcpy(empty,view_draw(&mock,(struct digamma_video){0}),sizeof empty);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        for (int integer = 0; integer <= 1; ++integer) {
            mock.prefs[SCALING] = integer;
            int w = integer ? cases[i].w * cases[i].multiplier : cases[i].fit_w;
            int h = integer ? cases[i].h * cases[i].multiplier : cases[i].fit_h;
            int x0 = (PC_WIDTH-w)/2, y0 = 328-h/2;
            image = view_draw(&mock,(struct digamma_video){
                frame[0][0], cases[i].w, cases[i].h, sizeof frame[0]});
            for (int y = 0; y < PC_HEIGHT; ++y) for (int x = 0; x < PC_WIDTH; ++x) {
                const uint8_t *p = image + 4*(PC_WIDTH*y+x);
                if (x >= x0 && x < x0+w && y >= y0 && y < y0+h)
                    CHECK(!memcmp(p,frame[0][0],4));
                else
                    CHECK(!memcmp(p,empty[y][x],4));
            }
        }
    }
    puts("SP screen, borders and letterboxing passed for Fit and Integer.");
}

/* Original, ROM-free scene for checking pixel scaling and RGB order. */
static void draw_scene(uint8_t *frame, int width, int height)
{
    make_sunset();
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        int z = y - 59, d = abs(x-width/2);
        int sx = width > SKY_W ? x*SKY_W/width : x+SKY_W-width;
        uint32_t c = skyline[y < SKY_H ? y : SKY_H-1][sx];
        if (z > 0 && d < 10 + z*2) {
            int stripe = (640/(z+4))%2;
            c = mix(0x663771,0x19152d,z,66);
            if (d >= 6 + z*2) c = stripe ? 0xff7391 : 0xffecd3;
            else if (stripe && abs(d - z*2/3 - 2) <= z/27) c = 0xffeabe;
        }
        /* Rear view of a coupe. */
        int h = y-88;
        if (h >= 0 && h <= 31 && d < 21+h && d < 39) {
            c = 0x170f29;
            if (h < 26 && d < 19+h && d < 37) c = h < 16 ? 0xff5970 : 0xae2966;
            if (h >= 2 && h <= 10 && d < 16+h) c = h%3 ? 0x332555 : 0x684080;
            if (h == 12 && d < 33) c = 0xffcf90;
            if (h >= 16 && h < 23 && d < 35) c = 0x301633;
            if (h >= 17 && h < 21 && d > 12 && d < 33 && d%7) c = 0xff976a;
            if (h >= 19 && h < 24 && d < 6) c = 0xffefc5;
            if (h > 28 && d < 28) c = 0x241633;
        }
        uint8_t *p = frame + 4*(y*width+x);
        p[0] = c >> 16; p[1] = c >> 8; p[2] = c; p[3] = 255;
    }
}

static void theme_preview(const char *directory)
{
    static uint8_t frame[144][160][4], gba[160][240][4];
    static const char *const names[SKIN_COUNT] = {
        [SKIN_PINK] = "theme-preview", [SKIN_PIKACHU] = "pikachu",
        [SKIN_BULBASAUR] = "bulbasaur", [SKIN_CHARMANDER] = "charmander",
        [SKIN_SQUIRTLE] = "squirtle", [SKIN_RAYQUAZA_SP] = "rayquaza-sp"
    };
    draw_scene(frame[0][0],160,144);
    draw_scene(gba[0][0],240,160);
    uint32_t bezels[SKIN_COUNT];
    for (int skin = 0; skin < SKIN_COUNT; ++skin) {
        struct ui mock = {.page = PLAY, .prefs = {[THEME] = skin}};
        image = view_draw(&mock, (struct digamma_video){frame[0][0], 160, 144, sizeof frame[0]});
        if (skin == SKIN_RAYQUAZA_SP) {
            snapshot(directory, "sp-gb");
            image = view_draw(&mock,(struct digamma_video){gba[0][0], 240, 160, sizeof gba[0]});
            CHECK(image[4*(PC_WIDTH*108+102)] == gba[0][0][2]);
            CHECK(image[4*(PC_WIDTH*547+761)] == gba[159][239][2]);
        } else {
            int top = skin == SKIN_PLAIN ? (PC_HEIGHT-778)/2 : 0;
            const uint8_t *screen = image + 4*PC_WIDTH*top;
            CHECK(screen[0] == frame[0][0][2] && screen[2] == frame[0][0][0]);
            CHECK(screen[4*(778*PC_WIDTH-1)] == frame[143][159][2]);
        }
        bezels[skin] = sample(900);
        for (int i = 0; i < skin; ++i) CHECK(bezels[skin] != bezels[i]);
        if (names[skin]) snapshot(directory, names[skin]);
        if (skin < SKIN_PIKACHU) continue;
        mock.page = SETTINGS;
        mock.cursor = THEME;
        mock.prefs[MENU_STYLE] = (skin-SKIN_PIKACHU)%MENU_STYLES;
        image = view_draw(&mock, (struct digamma_video){0});
        char name[48];
        snprintf(name, sizeof name, "picker-%s", names[skin]);
        snapshot(directory, name);
    }
    struct ui mock = {.page = PLAY, .pad = 1, .pad_hint = 1, .prefs = {[THEME] = SKIN_RAYQUAZA_SP}};
    strcpy(mock.loaded,"GBA/Coastline.gba");
    for (int on = 0; on < 2; ++on) {
        mock.pad_shortcuts = on;
        image = view_draw(&mock,(struct digamma_video){gba[0][0], 240, 160, sizeof gba[0]});
        snapshot(directory, on ? "pad-unlocked" : "pad-locked");
    }
    mock.pad_shortcuts = 0;
    mock.phone_host = mock.prefs[GTA_STICKS] = 1;
    image = view_draw(&mock,(struct digamma_video){gba[0][0], 240, 160, sizeof gba[0]});
    snapshot(directory,"pad-sticks");
}

static void fixture_path(wchar_t *out, const wchar_t *folder, const wchar_t *file)
{
    wchar_t base[DIGAMMA_PATH_CAP];
    CHECK(MultiByteToWideChar(CP_ACP, 0, root, -1, base, DIGAMMA_PATH_CAP));
    int n = swprintf(out, DIGAMMA_PATH_CAP, L"%ls\\%ls\\%ls", base, folder, file);
    CHECK(n > 0 && n < DIGAMMA_PATH_CAP);
}

static void check_custom_skins(const char *directory)
{
    CHECK(init() && lock != INVALID_HANDLE_VALUE && step(0) == 1);
    CHECK(pc_skin_count() == SKIN_COUNT);
    wchar_t src[DIGAMMA_PATH_CAP], dst[DIGAMMA_PATH_CAP], sp[DIGAMMA_PATH_CAP];
    fixture_path(src, L".", L"preferences.bin");
    fixture_path(dst, L"skins", L"invalid.png");
    CHECK(CopyFileW(src, dst, TRUE)); /* Not an image. */
    fixture_path(src, L"incoming", L"*.png");
    WIN32_FIND_DATAW file;
    HANDLE search = FindFirstFileW(src, &file);
    CHECK(search != INVALID_HANDLE_VALUE);
    do {
        if (!_wcsicmp(file.cFileName, L"Surprise.PNG")) continue;
        fixture_path(src, L"incoming", file.cFileName);
        fixture_path(dst, L"skins", file.cFileName);
        CHECK(CopyFileW(src, dst, TRUE));
    } while (FindNextFileW(search, &file));
    CHECK(GetLastError() == ERROR_NO_MORE_FILES && FindClose(search));

    open_test_settings();
    press(DIGAMMA_DOWN);
    CHECK(ui.page == SETTINGS && ui.cursor == THEME && pc_skin_count() == SKIN_COUNT+9);
    CHECK(!wcscmp(pc_skin_get(1)->name,L"Atomic Pink"));
    CHECK(!wcscmp(pc_skin_get(SKIN_COUNT)->name,L"Atomic Purple"));
    CHECK(!wcscmp(pc_skin_get(SKIN_COUNT+8)->name,L"Pok\u00e9mon Yellow"));
    struct ui picker = {.page = SETTINGS, .cursor = THEME, .prefs = {[THEME] = SKIN_COUNT}};
    image = view_draw(&picker,(struct digamma_video){0});
    snapshot(directory,"picker-purple");
    picker.prefs[THEME] = SKIN_PINK;
    image = view_draw(&picker,(struct digamma_video){0});
    snapshot(directory,"picker-pink");
    picker.prefs[THEME] = SKIN_COUNT+8;
    picker.prefs[MENU_STYLE] = IPHONE_DARK;
    image = view_draw(&picker,(struct digamma_video){0});
    snapshot(directory,"picker-yellow");
    fixture_path(src, L"incoming", L"Surprise.PNG");
    fixture_path(sp, L"skins", L"Surprise.PNG");
    CHECK(CopyFileW(src, sp, TRUE));
    now += 1.2;
    CHECK(step(0) >= 0 && pc_skin_count() == SKIN_COUNT+10);
    for (int i = ui.prefs[THEME]; i < SKIN_COUNT; ++i) press(DIGAMMA_RIGHT);
    for (int i = 0; i < 10; ++i) {
        if (i) press(DIGAMMA_RIGHT);
        CHECK(ui.prefs[THEME] == SKIN_COUNT+i);
        const struct skin *skin = pc_skin_get(SKIN_COUNT+i);
        CHECK(skin && skin->name && skin->art && skin->layout);
        if (i) CHECK(CompareStringOrdinal(pc_skin_get(SKIN_COUNT+i-1)->name, -1,
                                         skin->name, -1, TRUE) == CSTR_LESS_THAN);
        if (i == 4) snapshot(directory, "picker-custom");
        const struct layout *a = skin->layout;
        if (i == 9) {
            CHECK(!wcscmp(skin->name, L"Surprise") && a->art_height == PC_HEIGHT);
            CHECK(a->x == 102 && a->y == 108 && a->w == 660 && a->h == 440);
        } else {
            CHECK(a->art_height == 758 && !a->x && !a->y && a->w == 864 && a->h == 778);
        }
        static uint8_t frame[240*160*4];
        int w = i == 9 ? 240 : 160, h = i == 9 ? 160 : 144;
        draw_scene(frame, w, h);
        struct ui mock = {.page = PLAY, .prefs = {[THEME] = SKIN_COUNT+i}};
        image = view_draw(&mock, (struct digamma_video){frame, w, h, 4*w});
        CHECK(image[4*(a->y*PC_WIDTH+a->x)] == frame[2]);
        CHECK(image[4*((a->y+a->h-1)*PC_WIDTH+a->x+a->w-1)] == frame[4*w*h-2]);
        for (int y = PC_HEIGHT-a->art_height; y < PC_HEIGHT; ++y) {
            const uint8_t *art = skin->art + 4*PC_WIDTH*(y-PC_HEIGHT+a->art_height);
            const uint8_t *row = image + 4*PC_WIDTH*y;
            if (y < a->y || y >= a->y+a->h) CHECK(!memcmp(row,art,4*PC_WIDTH));
            else {
                int right = 4*(a->x+a->w);
                CHECK(!memcmp(row,art,4*a->x));
                CHECK(!memcmp(row+right,art+right,4*PC_WIDTH-right));
            }
        }
        char name[24];
        snprintf(name, sizeof name, "custom-%d", i);
        snapshot(directory, i == 9 ? "custom-sp" : name);
    }
    press(DIGAMMA_RIGHT);
    CHECK(ui.prefs[THEME] == SKIN_BLACK);
    press(DIGAMMA_LEFT);
    CHECK(ui.prefs[THEME] == SKIN_COUNT+9);
    digamma_shutdown();

    /* v0.4.3 stored its version byte where the speed now lives. */
    struct custom_profile_v2 prev = {
        .prefs = {[GTA_STICKS] = 1, [MENU_STYLE] = VICE_PINK_DARK}, .version = 2, .name = L"Surprise"
    };
    CHECK(sizeof prev == 530 && !digamma_replace_save(settings,(const uint8_t *)&prev,sizeof prev));
    CHECK(init() && lock != INVALID_HANDLE_VALUE && step(0) == 1);
    CHECK(ui.prefs[THEME] == SKIN_COUNT+9 && ui.prefs[GTA_STICKS]);
    CHECK(ui.prefs[MENU_STYLE] == VICE_PINK_DARK && volume_level(&ui) == 100 && fast_factor(&ui) == 2);
    open_test_settings();
    press(DIGAMMA_UP);
    press(DIGAMMA_UP);
    CHECK(ui.cursor == MUTE);
    press(DIGAMMA_LEFT);
    CHECK(volume_level(&ui) == 95);
    press(DIGAMMA_UP);
    CHECK(ui.cursor == SPEED);
    press(DIGAMMA_LEFT);
    CHECK(fast_factor(&ui) == 8);
    digamma_shutdown();
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    CHECK(ui.prefs[THEME] == SKIN_COUNT+9 && ui.prefs[GTA_STICKS]);
    CHECK(ui.prefs[MENU_STYLE] == VICE_PINK_DARK && volume_level(&ui) == 95 && fast_factor(&ui) == 8);
    digamma_shutdown();

    /* Read a v1 PNG profile, toggle GTA sticks, then verify both survive
     * the next scan without treating the old version byte as an opt-in. */
    struct custom_profile_v1 old = {
        .prefs = {[MUTE] = 1, [MENU_STYLE] = LIQUID_GLASS}, .version = 1, .name = L"Surprise"
    };
    CHECK(sizeof old == 528 && !digamma_replace_save(settings,(const uint8_t *)&old,sizeof old));
    CHECK(init() && lock != INVALID_HANDLE_VALUE && step(0) == 1);
    CHECK(ui.prefs[THEME] == SKIN_COUNT+9 && !ui.prefs[GTA_STICKS]);
    CHECK(ui.prefs[MUTE] && ui.prefs[MENU_STYLE] == LIQUID_GLASS);
    open_test_settings();
    for (int i = 0; i < 5; ++i) press(DIGAMMA_DOWN);
    CHECK(ui.cursor == GTA_STICKS && !ui.prefs[GTA_STICKS]);
    press(DIGAMMA_RIGHT);
    CHECK(ui.prefs[GTA_STICKS]);
    snapshot(directory,"gta-sticks");
    press(DIGAMMA_LEFT);
    CHECK(!ui.prefs[GTA_STICKS]);
    press(CONFIRM);
    digamma_shutdown();

    /* Changing the sorted index must not change the saved filename. */
    fixture_path(dst, L"skins", L"00 Earlier.png");
    CHECK(CopyFileW(src, dst, TRUE));
    CHECK(init() && lock != INVALID_HANDLE_VALUE && step(0) == 1);
    CHECK(pc_skin_count() == SKIN_COUNT+11 && ui.prefs[THEME] == SKIN_COUNT+10);
    CHECK(ui.prefs[GTA_STICKS] && ui.prefs[MUTE] && ui.prefs[MENU_STYLE] == LIQUID_GLASS);
    CHECK(!wcscmp(pc_skin_get(ui.prefs[THEME])->name, L"Surprise"));
    /* A replacement under the same name can switch layouts without a restart. */
    fixture_path(src,L"incoming",L"Atomic Purple.png");
    CHECK(CopyFileW(src,sp,FALSE));
    press(REFRESH);
    CHECK(pc_skin_get(ui.prefs[THEME])->layout->h == 778);
    CHECK(DeleteFileW(sp));
    press(REFRESH);
    CHECK(pc_skin_count() == SKIN_COUNT+10 && ui.prefs[THEME] == SKIN_BLACK);
    digamma_shutdown();
    CHECK(init() && lock != INVALID_HANDLE_VALUE && ui.prefs[THEME] == SKIN_BLACK);
    digamma_shutdown();
    puts("Drop-in skins, SP layout, live discovery, replacement and filename persistence passed.");
}

/* Exercise dense and empty layouts without adding files to the ROM library. */
static void mock_views(const char *directory)
{
    struct ui mock = {
        .page = HOME, .cursor = SYSTEMS + 1, .pad = 1,
        .counts = {107, 9, 21, 16, 74, 23},
        .loaded = "SNES/Juniper Vale and the Clockwork Observatory (Moonrise Edition).sfc"
    };
    struct digamma_video blank = {0};
    style_snapshots(directory, mock, "resume");
    struct ui menu = {.page = HOME, .cursor = 2, .counts = {7,12,24,5,18,9}};
    style_snapshots(directory, menu, "home");
    menu.page = SETTINGS;
    menu.cursor = MENU_STYLE;
    style_snapshots(directory, menu, "settings");
    image = view_draw(&mock, blank);
    snapshot(directory, "resume");

    mock.page = LIBRARY;
    mock.section = DIGAMMA_SECTION_SNES;
    mock.first = ROWS;
    mock.cursor = mock.first + 3;
    const char *shelf[] = {
        "SNES/Harbor of Echoes.sfc", "SNES/Ice Lantern.sfc", "SNES/Jellyfish Regatta.sfc",
        mock.loaded, "SNES/Kitepost Express.sfc", "SNES/Lunar Orchard.sfc", "SNES/Mango Skies.sfc"
    };
    memcpy(mock.games + mock.first, shelf, sizeof shelf);
    style_snapshots(directory, mock, "shelf");
    image = view_draw(&mock, blank);
    snapshot(directory, "shelf");

    mock = (struct ui){.page = LIBRARY, .section = DIGAMMA_SECTION_GBA};
    style_snapshots(directory, mock, "empty");
    image = view_draw(&mock, blank);
    snapshot(directory, "empty");

    mock = (struct ui){.page = SETTINGS, .cursor = BACKEND, .prefs = {[BACKEND] = 1}};
    image = view_draw(&mock, blank);
    snapshot(directory, "cores");
    mock.cursor = THEME;
    mock.prefs[THEME] = mock.prefs[MUTE] = 1;
    style_snapshots(directory, mock, "skins");
    image = view_draw(&mock, blank);
    snapshot(directory, "purple");

    mock.page = PLAY;
    mock.pad = mock.help = mock.pad_shortcuts = 1;
    strcpy(mock.loaded, "Genesis/Copper Comet Rally - Midnight at the Mercury Speedway.md");
    style_snapshots(directory, mock, "pause");
    /* Synthetic color bars in the Genesis display area. */
    static const uint8_t bars[][4] = {
        {36, 35, 69, 255}, {86, 61, 132, 255}, {176, 87, 160, 255},
        {243, 134, 116, 255}, {255, 197, 131, 255}
    };
    uint8_t screen[7][10][4];
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 10; ++x) memcpy(screen[y][x], bars[x / 2], 4);
    image = view_draw(&mock, (struct digamma_video){screen[0][0], 10, 7, sizeof screen[0]});
    snapshot(directory, "pad-help");

    mock = (struct ui){
        .page = HOME, .cursor = DIGAMMA_SECTION_GBC, .counts = {14, 8, 5, 21, 7, 3},
        .notice = "Could not save cartridge progress. Check the saves folder for write access "
                  "and available space before switching games."
    };
    image = view_draw(&mock, blank);
    snapshot(directory, "notice");
}

/* Compare the glass and the bezel independently, ignoring the unused byte. */
static uint32_t sample(int y0)
{
    uint32_t hash = 0;
    for (int y = y0; y < y0 + 500; y += 7)
        for (int x = 80; x < PC_WIDTH - 80; x += 11) {
            const uint8_t *p = image + 4 * (PC_WIDTH * y + x);
            hash = hash * 16777619u ^ (p[0] | p[1] << 8 | p[2] << 16);
        }
    return hash;
}

static void check_game_tools(const char *directory, int builtin)
{
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    ui.prefs[BACKEND] = builtin;
    ui.prefs[MUTE] = 1;
    ui.prefs[GTA_STICKS] = 1;
    ui.prefs[VIDEO] = ui.prefs[SWAP] = ui.prefs[SPEED] = 0;
    ui.pad = 1;
    CHECK(step(0) == 1);
    open_shelf(DIGAMMA_SECTION_GBA);
    press(CONFIRM);
    CHECK(ui.page == PLAY && step(0) == 1 && armed);
    for (int i = 0; i < 12; ++i) CHECK(step(0) == 1);
    int retro = ui.retro;
    now += 31;
    CHECK(step(0) == 1 && pc_state_exists(0));
    CHECK(step(PAD_LT) == 1 && ui.tools && ui.tool == SLOT_ONE);
    double frozen = next_frame;
    for (int slot = SLOT_ONE; slot <= SLOT_THREE; ++slot) {
        if (slot > SLOT_ONE) press(DIGAMMA_DOWN);
        CHECK(ui.tool == slot);
        press(PAD_X);
        if (ui.confirm) press(PAD_X);
        CHECK(pc_state_exists(slot) && !ui.confirm && !ui.notice[0]);
        press(PAD_X);
        CHECK(ui.confirm == 1);
        press(DIGAMMA_B);
        CHECK(!ui.confirm && ui.tools && next_frame == frozen);
    }
    press(DIGAMMA_DOWN);
    CHECK(ui.tool == TOOL_VOLUME && !volume_level(&ui));
    for (int i = 0; i < 13; ++i) press(DIGAMMA_RIGHT);
    CHECK(volume_level(&ui) == 65);
    snapshot(directory,"game-tools");
    press(DIGAMMA_A);
    CHECK(!volume_level(&ui));
    press(CONFIRM);
    CHECK(volume_level(&ui) == 65);
    press(CONFIRM);
    press(DIGAMMA_DOWN);
    CHECK(ui.tool == TOOL_SPEED && fast_factor(&ui) == 2);
    press(DIGAMMA_RIGHT);
    CHECK(fast_factor(&ui) == 4);
    press(DIGAMMA_B);
    CHECK(ui.page == PLAY && !ui.tools && !armed);
    CHECK(step(DIGAMMA_B) == 0 && !armed);
    /* Full throttle does not obstruct the release gate or accelerate the game.
     * Hold R3 to advance four frames per call while still driving in GTA. */
    XINPUT_GAMEPAD driving = {.bRightTrigger=255};
    CHECK(step(gamepad_input(&driving, PLAY)) == 1 && armed);
    for (int i = 0; i < 20; ++i) CHECK(gba_sample(driving) == 4 && !ui.fast);
    driving.wButtons = XINPUT_GAMEPAD_RIGHT_THUMB;
    CHECK(gba_sample(driving) == 4 && !ui.fast);
    now += .30;
    driving.wButtons |= XINPUT_GAMEPAD_B;
    CHECK(gba_sample(driving) == 5 && ui.fast && !audio);
    driving.wButtons = XINPUT_GAMEPAD_RIGHT_THUMB;
    CHECK(gba_sample(driving) == 4 && ui.fast);
    driving.wButtons = 0;
    CHECK(gba_sample(driving) == 4 && !ui.fast && ui.page == PLAY);
    press(FAST_FORWARD);
    CHECK(ui.fast);
    press(OPEN_TOOLS);
    CHECK(ui.tools && !ui.fast && ui.tool == SLOT_ONE);
    press(FB_DIGAMMA_L3);
    CHECK(ui.confirm == 1);
    press(FB_DIGAMMA_L3);
    CHECK(!ui.confirm && !ui.notice[0]);
    press(DIGAMMA_A);
    CHECK(ui.confirm == 2 && ui.tools);
    press(CONFIRM);
    CHECK(!ui.tools && !ui.notice[0] && !armed);
    CHECK(step(0) == 1 && armed && !ui.fast);
    digamma_shutdown();

    CHECK(init() && lock != INVALID_HANDLE_VALUE && step(0) == 1);
    CHECK(ui.recent[0] && ui.recent_retro == retro && !ui.loaded[0]);
    CHECK(ui.prefs[MUTE] && ui.prefs[VOLUME] == 13 && fast_factor(&ui) == 4);
    press(DIGAMMA_UP);
    CHECK(ui.cursor == SYSTEMS+1);
    press(CONFIRM);
    CHECK(ui.page == PLAY && ui.retro == retro && !strcmp(ui.loaded,ui.recent));
    CHECK(step(0) == 1 && armed && pc_state_exists(3));
    digamma_shutdown();
    printf("Slots, quick resume, volume and fast-forward passed with %s GBA.\n",
           retro ? "preferred" : "built-in");
}

int main(int argc, char **argv)
{
    check_gamepad();
    CHECK(argc == 2 && init() && lock != INVALID_HANDLE_VALUE);
    CHECK(library.count == SYSTEMS && !ui.loaded[0]);
    for (int i = 0; i < SYSTEMS; ++i) CHECK(ui.counts[i] == 1);

    CHECK(step(CONFIRM) == 1 && !armed && ui.page == HOME && !ui.cursor);
    snapshot(argv[1], "home");
    CHECK(step(CONFIRM) == 0 && !armed);
    CHECK(step(0) == 0 && armed);
    press(DIGAMMA_UP);
    CHECK(ui.cursor == SYSTEMS);
    for (int i = 0; i < 15; ++i) CHECK(step(DIGAMMA_UP) == 0);
    for (int i = 0; i < 5; ++i) CHECK(step(DIGAMMA_UP) >= 0);
    CHECK(ui.cursor == SYSTEMS - 1);
    press(DIGAMMA_DOWN);
    press(CONFIRM);
    CHECK(ui.page == SETTINGS && ui.cursor == MENU_STYLE && ui.prefs[MENU_STYLE] == IPHONE);
    press(DIGAMMA_DOWN);
    CHECK(ui.page == SETTINGS && ui.cursor == THEME);
    snapshot(argv[1], "settings");

    /* Fix the backend for reproducible frames, even without optional DLLs. */
    press(DIGAMMA_UP);
    press(DIGAMMA_UP);
    press(CONFIRM);
    press(DIGAMMA_UP);
    press(CONFIRM);
    CHECK(ui.cursor == MUTE && ui.prefs[MUTE] && ui.prefs[BACKEND]);
    press(BACK);
    press(DIGAMMA_DOWN);
    press(CONFIRM);
    press(REFRESH);
    CHECK(ui.page == LIBRARY && ui.section == DIGAMMA_SECTION_GB && !ui.cursor);
    snapshot(argv[1], "library");
    /* One B press returns to the system selector. Holding it can't exit the app. */
    XINPUT_GAMEPAD pad = {.wButtons = XINPUT_GAMEPAD_B};
    press(gamepad_input(&pad,ui.page));
    CHECK(ui.page == HOME && ui.cursor == DIGAMMA_SECTION_GB);
    for (int i = 0; i < 30; ++i)
        CHECK(step(gamepad_input(&pad,ui.page)) == 0 && ui.page == HOME);
    CHECK(step(0) == 0 && step(gamepad_input(&pad,ui.page)) == -1);
    press(CONFIRM);
    CHECK(ui.page == LIBRARY && ui.section == DIGAMMA_SECTION_GB);
    press(CONFIRM | DIGAMMA_A);
    CHECK(ui.page == PLAY && !armed && !ui.retro && ui.loaded[0]);
    CHECK(step(DIGAMMA_A) == 0 && !armed);
    for (int i = 0; i < 16; ++i) CHECK(step(0) == 1 && armed);
    snapshot(argv[1], "pocket-black");
    uint32_t original = sample(100), black = sample(900);
    CHECK(step(HELP) == 1 && ui.help && sample(900) != black);
    snapshot(argv[1], "help");
    double paused = next_frame;
    CHECK(step(HELP) == 0 && next_frame == paused);
    CHECK(step(0) == 1 && !ui.help);

    /* The homebrew GB demo scrolls on A and writes 0x6d to battery RAM. */
    for (int i = 0; i < 8; ++i) CHECK(step(DIGAMMA_A) == 1);
    CHECK(sample(100) != original);
    CHECK(!digamma_update(0, NULL) && !visible && !armed);
    char path[DIGAMMA_PATH_CAP];
    CHECK(!digamma_rom_path(path, saves, digamma_rom_basename(ui.loaded), ".sav"));
    FILE *battery = fopen(path, "rb");
    CHECK(battery && fgetc(battery) == 0x6d);
    fclose(battery);
    CHECK(step(BACK) == 1 && !armed && ui.page == PLAY);
    press(BACK);
    CHECK(ui.page == LIBRARY);
    press(BACK);
    CHECK(ui.page == HOME && !ui.cursor);
    press(DIGAMMA_UP);
    CHECK(ui.cursor == SYSTEMS + 1);
    press(DIGAMMA_UP);
    press(CONFIRM);
    press(DIGAMMA_DOWN);
    press(DIGAMMA_RIGHT);
    CHECK(ui.prefs[THEME] == 1);
    press(BACK);
    press(DIGAMMA_DOWN);
    press(CONFIRM);
    CHECK(ui.page == PLAY && !armed && step(0) == 1);
    CHECK(sample(900) != black);
    snapshot(argv[1], "atomic-pink");
    press(BACK);
    CHECK(ui.page == HOME && ui.cursor == SYSTEMS + 1);

    /* Switching backends unloads the old game. Try preferred or fallback. */
    press(DIGAMMA_UP);
    press(CONFIRM);
    press(DIGAMMA_UP);
    press(CONFIRM);
    CHECK(!ui.prefs[BACKEND] && !ui.loaded[0]);
    press(BACK);
    press(DIGAMMA_DOWN);
    press(CONFIRM);
    press(CONFIRM);
    CHECK(ui.page == PLAY && step(0) == 1 && armed);
    digamma_shutdown();
    CHECK(init() && lock != INVALID_HANDLE_VALUE);
    CHECK(ui.prefs[MUTE] && ui.prefs[THEME] == 1 && !ui.prefs[BACKEND]);
    CHECK(step(0) == 1 && step(EXIT_APP) == -1);
    mock_views(argv[1]);
    check_sp_display();
    theme_preview(argv[1]);
    digamma_shutdown();
    check_gba_controls(1);
    check_gba_controls(0);
    check_game_tools(argv[1],1);
    check_game_tools(argv[1],0);
    check_menu_preferences();
    check_custom_skins(argv[1]);
    puts("Player menus, release gates, themes, gameplay, suspend, saves and resume passed.");
    return 0;
}
