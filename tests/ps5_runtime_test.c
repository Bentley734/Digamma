/* Standalone, with only the upstream sdk/runtime include path.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "phone.h"
#include "proto.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Simulate the version file appearing while the app starts. No real host
 * files, controller or wall-clock delays are needed. */
static const char *version_line;
static int wait_count, available_after, started;
static FILE *open_version(const char *path, const char *mode)
{
    assert(!strcmp(path, FB_ROOT "/phoned/version") && !strcmp(mode, "r"));
    return version_line && wait_count >= available_after ? stdin : NULL;
}

static char *read_version(char *line, int size, FILE *file)
{
    assert(file == stdin);
    if (!*version_line) return NULL;
    snprintf(line, size, "%s", version_line);
    return line;
}

#define fopen open_version
#define fgets read_version
#define fclose(file) assert((file) == stdin)
#define usleep(us) do { assert((us) == 50000); ++wait_count; } while (0)
#define main start_client
#include "../ps5_runtime.c"
#undef main
#undef usleep
#undef fclose
#undef fgets
#undef fopen

int digamma_modern_main(void) { assert(!digamma_classic && !digamma_hd && !digamma_hd_wallpaper); ++started; return 29; }
int digamma_classic_main(void) { assert(digamma_classic && !digamma_hd && !digamma_hd_wallpaper); ++started; return 17; }
int digamma_hd_main(void) { assert(digamma_classic && digamma_hd && !digamma_hd_wallpaper); ++started; return 117; }
int digamma_hdw_main(void) { assert(digamma_classic && digamma_hd && digamma_hd_wallpaper); ++started; return 217; }

static void check_start(const char *line, int delay, int expected, int waits)
{
    started = wait_count = 0;
    available_after = delay;
    version_line = line;
    assert(start_client() == expected && started == 1 && wait_count == waits);
}

static int supported, shown, extended, fresh, calls, painted;
static uint16_t raw, pressed;
const char *phone_dir(void) { return "upstream"; }
double phone_now(void) { return 29; }
void phone_log(const char *fmt, ...) { assert(!strcmp(fmt, "new")); ++calls; }
void phone_page(int n) { assert(n == 2); ++calls; }
void phone_int(int i, int32_t value) { assert(i == 6 && value == 42); ++calls; }
void phone_text(int i, const char *s) { assert(i == 9 && !strcmp(s, "new")); ++calls; }
int phone_picture(int i, const void *data, uint32_t size) { assert(!i && !data && !size); return 29; }
int phone_live_picture_supported(void) { return 1; }
int phone_live_picture_visible(void) { return 1; }
uint32_t phone_host_caps(void) { return 0xabcd; }
int phone_pad_state(uint16_t *held, uint16_t *edges)
{
    *held = PHONE_PAD_R3;
    *edges = PHONE_PAD_CIRCLE;
    return 1;
}

/* Define the functions wrapped by the app's macros before including them. */
int classic_digamma_skin_ready(void) { return 0; }
#define DIGAMMA_DUAL 1
#include "../ps5_runtime.h"

const char *classic_dir(void) { return "compat17"; }
double classic_now(void) { return 17; }
void classic_log(const char *fmt, ...) { assert(!strcmp(fmt, "old")); ++calls; }
void classic_int(int i, int32_t value) { assert(i == 3 && value == 11); ++calls; }
void classic_text(int i, const char *s) { assert(i == 5 && !strcmp(s, "old")); ++calls; }
int classic_picture(int i, const void *data, uint32_t size) { assert(!i && !data && !size); return 17; }
int classic_video_supported(void) { assert(!digamma_hd); return supported; }
int classic_video_visible(void) { assert(!digamma_hd); return shown; }
int classic_pad_extended(void) { assert(!digamma_hd); return extended; }

static int read_pad(uint16_t *held, uint16_t *edges)
{
    *held = raw;
    *edges = pressed;
    pressed = 0;
    return fresh;
}

int classic_pad_state_extended(uint16_t *held, uint16_t *edges)
{
    assert(!digamma_hd);
    return read_pad(held, edges);
}

const char *hd_dir(void) { return "compat17-hd"; }
double hd_now(void) { return 117; }
void hd_log(const char *fmt, ...) { assert(!strcmp(fmt, "hd")); ++calls; }
void hd_int(int i, int32_t value) { assert(i == 2 && value == 31); ++calls; }
void hd_text(int i, const char *s) { assert(i == 4 && !strcmp(s, "hd")); ++calls; }
int hd_picture(int i, const void *data, uint32_t size)
{
    assert(i == 9 && data && size == 16384);
    return 117;
}
int hd_digamma_skin_ready(void) { assert(!digamma_hd_wallpaper); return shown; }
int hd_video_supported(void) { assert(digamma_hd && !digamma_hd_wallpaper); return supported; }
int hd_video_visible(void) { assert(digamma_hd && !digamma_hd_wallpaper); return shown; }
int hd_pad_extended(void) { assert(digamma_hd && !digamma_hd_wallpaper); return extended; }
int hd_pad_state_extended(uint16_t *held, uint16_t *edges)
{
    assert(digamma_hd && !digamma_hd_wallpaper);
    return read_pad(held, edges);
}

const char *hdw_dir(void) { return "compat17-hdw"; }
double hdw_now(void) { return 217; }
void hdw_log(const char *fmt, ...) { assert(!strcmp(fmt, "hdw")); ++calls; }
void hdw_int(int i, int32_t value) { assert(i == 2 && value == 15); ++calls; }
void hdw_text(int i, const char *s) { assert(i == 5 && !strcmp(s, "hdw")); ++calls; }
int hdw_picture(int i, const void *data, uint32_t size)
{
    assert(i == 10 && data && size == 16384);
    return 217;
}
int hdw_digamma_skin_ready(void) { assert(digamma_hd_wallpaper); return shown; }
int hdw_digamma_wallpaper_ready(void) { assert(digamma_hd_wallpaper); return painted; }
int hdw_video_supported(void) { assert(digamma_hd_wallpaper); return supported; }
int hdw_video_visible(void) { assert(digamma_hd_wallpaper); return shown; }
int hdw_pad_extended(void) { assert(digamma_hd_wallpaper); return extended; }
int hdw_pad_state_extended(uint16_t *held, uint16_t *edges)
{
    assert(digamma_hd_wallpaper);
    return read_pad(held, edges);
}

static void check_buttons(void)
{
    static const uint16_t masks[16] = {
        PHONE_PAD_RIGHT, PHONE_PAD_LEFT, PHONE_PAD_UP, PHONE_PAD_DOWN,
        PHONE_PAD_CROSS, PHONE_PAD_SQUARE, PHONE_PAD_L1, PHONE_PAD_R1,
        PHONE_PAD_TRIANGLE, PHONE_PAD_L2, 0, PHONE_PAD_L3, 0, 0, 0, 0
    };
    uint16_t down, edges;
    fresh = 1;
    for (int bit = 0; bit < 16; ++bit) {
        raw = pressed = (uint16_t)(1u << bit);
        assert(phone_pad_state(&down, &edges) && down == masks[bit] && edges == masks[bit]);
        assert(phone_pad_state(&down, &edges) && down == masks[bit] && !edges);
    }
    raw = 0x641;    /* Right + L1 + L2 + R2 */
    pressed = 0xc00; /* L3 + R2 */
    assert(phone_pad_state(&down, &edges));
    assert(down == (PHONE_PAD_RIGHT | PHONE_PAD_L1 | PHONE_PAD_L2) && edges == PHONE_PAD_L3);
    fresh = 0;
    pressed = raw;
    assert(!phone_pad_state(&down, &edges) && !down && !edges);
}

int main(void)
{
    check_start(NULL, 0, 29, 4);
    check_start("", 0, 29, 4);
    check_start(" \t\r\n", 0, 29, 4);
    check_start("0.1-compat170\n", 0, 29, 0);
    check_start("0.1-compat17a\n", 0, 29, 0);
    check_start("0.2.9 hot apps nc code data live\n", 0, 29, 0);
    assert(!strcmp(phone_dir(), "upstream") && phone_now() == 29);
    assert(phone_live_picture_supported() && phone_live_picture_visible() && phone_host_caps() == 0xabcd);
    uint16_t down, edges;
    assert(phone_pad_state(&down, &edges) && down == PHONE_PAD_R3 && edges == PHONE_PAD_CIRCLE);
    assert(phone_picture(0, NULL, 0) == 29);
    phone_page(2);
    phone_int(6, 42);
    phone_text(9, "new");
    phone_log("new");
    assert(calls == 4);

    check_start("0.1-compat17", 0, 17, 0);
    check_start("0.1-compat17\r\n", 0, 17, 0);
    check_start("0.1-compat17 tagged\n", 0, 17, 0);
    check_start("0.1-compat17-hd2\n", 0, 17, 0);
    check_start("0.1-compat17-live-hd-preview\n", 0, 17, 0);
    check_start("0.1-compat17-live\n", 3, 17, 3);
    assert(!strcmp(phone_dir(), "compat17") && phone_now() == 17);
    assert(!phone_live_picture_supported() && !phone_live_picture_visible() && !phone_host_caps());
    supported = extended = 1;
    assert(phone_host_caps() == (PH_CAP_LIVE_PAGE | PH_CAP_PAD));
    shown = 1;
    assert(phone_live_picture_supported() && phone_live_picture_visible());
    assert(phone_host_caps() == (PH_CAP_LIVE_PAGE | PH_CAP_LIVE_VISIBLE | PH_CAP_PAD));
    assert(phone_picture(0, NULL, 0) == 17);
    assert(!classic_digamma_skin_ready());
    phone_page(1);
    phone_int(4, 42);
    phone_text(6, "new");
    assert(calls == 4);
    phone_int(3, 11);
    phone_text(5, "old");
    phone_log("old");
    assert(calls == 7);
    check_buttons();

    check_start("0.1-compat17-hd", 0, 117, 0);
    check_start("  0.1-compat17-live-hd\r\n", 4, 117, 4);
    check_start("0.1-compat17-live-hd hot apps\n", 0, 117, 0);
    assert(!strcmp(phone_dir(), "compat17-hd") && phone_now() == 117);
    assert(phone_host_caps() == (PH_CAP_LIVE_PAGE | PH_CAP_LIVE_VISIBLE | PH_CAP_PAD));
    assert(phone_live_picture_supported() && phone_live_picture_visible() && classic_digamma_skin_ready());
    shown = 0;
    assert(!phone_live_picture_visible() && !classic_digamma_skin_ready());
    static const uint8_t tile[16384];
    assert(phone_picture(9, tile, sizeof tile) == 117);
    phone_page(1);
    phone_int(4, 42);
    phone_text(6, "new");
    assert(calls == 7);
    phone_int(2, 31);
    phone_text(4, "hd");
    phone_log("hd");
    assert(calls == 10);
    check_buttons();

    /* Only an explicit capability on the live HD host permits slot 10. */
    check_start("0.2.9 hot digamma-wallpaper\n", 0, 29, 0);
    check_start("0.1-compat17-live digamma-wallpaper\n", 0, 17, 0);
    check_start("0.1-compat17-live-hd-preview digamma-wallpaper\n", 0, 17, 0);
    check_start("0.1-compat17-hd digamma-wallpaper\n", 0, 117, 0);
    check_start("0.1-compat17-live-hd no-digamma-wallpaper\n", 0, 117, 0);
    check_start("0.1-compat17-live-hd digamma-wallpaper2\n", 0, 117, 0);
    check_start("0.1-compat17-live-hd apps,digamma-wallpaper,hot\n", 0, 117, 0);
    /* A 96-byte fgets buffer cuts this token immediately before the X. */
    char long_line[128];
    snprintf(long_line, sizeof long_line, "%-78sdigamma-wallpaperX\n", "0.1-compat17-live-hd");
    assert(long_line[95] == 'X');
    check_start(long_line, 0, 117, 0);
    check_start("0.1-compat17-live-hd digamma-wallpaper", 0, 217, 0);
    check_start("\t0.1-compat17-live-hd  hot\tdigamma-wallpaper  apps\r\n", 2, 217, 2);
    check_start("0.1-compat17-live-hd apps digamma-wallpaper\r\n", 0, 217, 0);
    assert(!strcmp(phone_dir(), "compat17-hdw") && phone_now() == 217);
    assert(phone_host_caps() == (PH_CAP_LIVE_PAGE | PH_CAP_PAD));
    assert(phone_live_picture_supported() && !phone_live_picture_visible());
    assert(!classic_digamma_skin_ready() && !hdw_digamma_wallpaper_ready());
    painted = 1;
    assert(!classic_digamma_skin_ready() && hdw_digamma_wallpaper_ready());
    shown = 1;
    assert(phone_live_picture_visible() && classic_digamma_skin_ready());
    assert(phone_picture(10, tile, sizeof tile) == 217);
    phone_page(1);
    phone_int(4, 42);
    phone_text(6, "new");
    assert(calls == 10);
    phone_int(2, 15);
    phone_text(5, "hdw");
    phone_log("hdw");
    assert(calls == 13);
    check_buttons();
    check_start("0.1-compat17-live-hd hot\n", 0, 117, 0);
    check_start("0.1-compat17-live-hd digamma-wallpaper\n", 0, 217, 0);
    check_start("0.1-compat17-live\n", 0, 17, 0);
    check_start("0.2.9 hot apps nc code data live\n", 0, 29, 0);
    puts("FruitBasket app dispatch and controller masks passed");
    return 0;
}
