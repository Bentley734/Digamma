#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_gen.h"
#include "frame.h"
#include "gb_core.h"
#include "phone.h"

static const char *data_directory;
static double clock_time;
static double video_interval = 0.48;
static int active = 1, pictures, resets, native_video, deadline_video;
static uint16_t pad_held, pad_pressed;
static int32_t values[PHONE_INTS];
static char text[PHONE_TEXTS][512];
static uint8_t first[DIGAMMA_FRAME_BYTES], current[DIGAMMA_FRAME_BYTES];

void phone_int(int i, int32_t value) { values[i] = value; }
void phone_text(int i, const char *value) { snprintf(text[i], sizeof text[i], "%s", value); }
int phone_live(void) { return active; }
double phone_video_interval(void) { return video_interval; }
int phone_video_native(void) { return native_video; }
int phone_video_deadline(void) { return deadline_video; }
double app_native_deadline(void);
int phone_pad_extended(void) { return 1; }
int phone_pad_state_extended(uint16_t *held, uint16_t *pressed)
{
    *held = active ? pad_held : 0;
    *pressed = active ? pad_pressed : 0;
    pad_pressed = 0;
    return active;
}
double phone_now(void) { return clock_time; }
const char *phone_dir(void) { return data_directory; }
void phone_log(const char *fmt, ...) { (void)fmt; }

int phone_picture(int slot, const void *bc7, uint32_t size)
{
    assert(slot == PIC_DISPLAY);
    if (!bc7) {
        assert(!size);
        resets++;
    } else {
        assert(size == DIGAMMA_FRAME_BYTES);
        const uint8_t *pixels = bc7;
        for (size_t i = 0; i < size; i += 16) assert((pixels[i] & 0x7f) == 0x40);
        memcpy(current, bc7, size);
        pictures++;
    }
    return 0;
}

static void tick(double at)
{
    clock_time = at;
    app_tick(at);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    data_directory = argv[1];
    app_init();
    assert(values[0] == 0 && values[1] == 0);
    const char *const first_rom[] = {
        "Digamma-GB-demo.gb", "Digamma-GBC-demo.gbc", "Digamma-GBA-demo.gba",
        "Digamma-NES-demo.nes", "Digamma-SNES-demo.sfc", "Digamma-Genesis-demo.md",
    };
    for (int system = 0; system < 6; system++) {
        assert(!strcmp(text[system], system == 1 ? "7" : "1"));
        app_event(PHONE_EV_PAGE(system + 2));
        assert(values[2] == system && values[0] == (system == 1 ? 5 : 1));
        assert(!strcmp(text[0], first_rom[system]) && !values[1]);
        app_event(PHONE_EV_PAGE(0));
    }
    assert(values[2] == 0);
    app_event(EV_DIGAMMA_THEME);
    assert(values[2] == 2);
    app_event(EV_DIGAMMA_THEME);
    assert(values[2] == 4);
    app_event(EV_DIGAMMA_THEME);
    assert(values[2] == 0);
    app_event(PHONE_EV_PAGE(3));
    app_event(EV_DIGAMMA_CART0);
    assert(values[1] == 1 && !strcmp(text[0], "> Digamma-GBC-demo.gbc"));
    app_event(PHONE_EV_PAGE(1));
    assert(!strcmp(text[0], "Digamma-GBC-demo.gbc"));
    tick(0.1);
    assert(pictures == 1);
    memcpy(first, current, sizeof first);
    pad_held = GB_CORE_RIGHT | GB_CORE_A;
    pad_pressed = pad_held;
    for (int i = 2; i <= 7; i++) tick(i / 10.0);
    assert(pictures == 2 && memcmp(first, current, sizeof first));
    pad_held = 0;
    active = 0;
    tick(2.0);
    assert(pictures == 2 && strstr(text[5], "Waiting for controller input"));
    active = 1;
    tick(2.1);
    assert(pictures == 3 && !strcmp(text[5], " "));
    video_interval = 0.040;
    tick(2.12);
    assert(pictures == 4);
    tick(2.14);
    assert(pictures == 4);
    tick(2.16);
    assert(pictures == 5);
    app_event(PHONE_EV_PAGE(2));
    assert(resets == 1 && values[0] == 5 && values[2] == 1);
    assert(!strcmp(text[0], "> Digamma-GBC-demo.gbc"));
    app_event(EV_DIGAMMA_REFRESH);
    assert(values[1] == 1);
    app_event(PHONE_EV_PAGE(0));
    app_event(EV_DIGAMMA_OUTPUT);
    assert(values[2] == 6);
    native_video = 1;
    app_event(PHONE_EV_PAGE(3));
    app_event(PHONE_EV_PAGE(1));
    tick(2.164);
    tick(2.168);
    tick(2.172);
    assert(pictures == 5 && values[2] == 6);
    tick(2.180);
    assert(pictures == 6 && values[2] == 7);
    tick(2.184);
    assert(pictures == 6);
    tick(2.197);
    assert(pictures == 7);
    deadline_video = 1;
    tick(2.2);
    assert(pictures == 7 && app_native_deadline() > 2.216 && app_native_deadline() < 2.217);
    tick(app_native_deadline());
    assert(pictures == 8);
    // A long pause in scheduling resyncs once. Neutral input continues to play.
    tick(34);
    assert(pictures == 9 && app_native_deadline() > 34);
    app_event(PHONE_EV_PAGE(2));
    app_event(PHONE_EV_PAGE(0));
    app_event(EV_DIGAMMA_THEME);
    char path[1024];
    snprintf(path, sizeof path, "%s/theme", data_directory);
    FILE *setting = fopen(path, "rb");
    assert(setting && fgetc(setting) == '1' && fgetc(setting) == EOF);
    fclose(setting);
    app_event(PHONE_EV_PAGE(3));
    app_event(PHONE_EV_PAGE(1));
    tick(34.001);
    tick(34.020);
    assert(pictures == 10 && values[2] == 9);
    app_event(PHONE_EV_PAGE(2));
    app_event(PHONE_EV_PAGE(0));
    app_event(EV_DIGAMMA_OUTPUT);
    assert(values[2] == 2);
    app_event(PHONE_EV_PAGE(3));
    app_event(PHONE_EV_PAGE(1));
    tick(34.024);
    for (int step = 1; step <= 10; step++) {
        tick(app_native_deadline());
        assert(pictures == 10 + (step + 1) / 2);
    }
    app_event(PHONE_EV_PAGE(2));
    app_event(EV_DIGAMMA_NEXT);
    assert(values[2] == 1 && values[0] == 2 && !strcmp(text[0], "Extra-5.gbc"));
    app_event(EV_DIGAMMA_CART0);
    app_event(PHONE_EV_PAGE(1));
    app_event(PHONE_EV_PAGE(2));
    assert(values[2] == 1 && values[0] == 2 && !strcmp(text[0], "> Extra-5.gbc"));
    app_event(PHONE_EV_PAGE(0));
    app_event(PHONE_EV_PAGE(4));
    assert(values[2] == 2 && values[0] == 1 && !values[1] && !strcmp(text[0], "Digamma-GBA-demo.gba"));
    puts("Digamma tested six sections, back navigation, pagination, video preferences, and frame timing");
    return 0;
}
