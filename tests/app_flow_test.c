#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "app_gen.h"
#include "audio.h"
#include "frame.h"
#include "phone.h"
#include "proto.h"

static const char *directory;
static double now;
static int shown, pad_available, audio_enabled, output, speakers, pictures, pcm_batches;
static uint32_t capabilities;
static uint16_t buttons, edges;
static int32_t values[PHONE_INTS];
static char texts[PHONE_TEXTS][256];
static uint8_t last_frame[DIGAMMA_FRAME_BYTES], baseline[DIGAMMA_FRAME_BYTES];

const char *phone_dir(void) { return directory; }
double phone_now(void) { return now; }
uint32_t phone_host_caps(void) { return capabilities; }
int phone_live_picture_supported(void) { return !!(capabilities & PH_CAP_LIVE_PAGE); }
int phone_live_picture_visible(void) { return shown; }
int phone_pad_state(uint16_t *held, uint16_t *pressed)
{
    *held = pad_available && shown ? buttons : 0;
    *pressed = pad_available && shown ? edges : 0;
    edges = 0;
    return pad_available && shown;
}
static int requested_page = -1;
void phone_page(int n) { requested_page = n; }
void phone_int(int i, int32_t value) { values[i] = value; }
void phone_text(int i, const char *value) { snprintf(texts[i], sizeof texts[i], "%s", value); }
void phone_log(const char *format, ...) { (void)format; }
int phone_picture(int i, const void *bc7, uint32_t size)
{
    assert(i == PIC_DISPLAY && (!bc7 || size == sizeof last_frame));
    if (bc7) {
        assert(shown);
        memcpy(last_frame, bc7, size);
        ++pictures;
    }
    return 0;
}
int digamma_audio_active(int active) { audio_enabled = active; return 0; }
void digamma_audio_tick(double time) { assert(time == now); }
int digamma_audio_set_output(enum digamma_output route, enum digamma_speakers where)
{
    assert(!audio_enabled);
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

int main(int argc, char **argv)
{
    assert(argc == 2);
    directory = argv[1];
    app_init();
    assert(!strcmp(texts[1], "1") && !values[1]);  // GBC shelf and no loaded game
    app_event(PHONE_EV_PAGE(3));
    assert(values[0] == 1 && strstr(texts[0], ".gbc") && !strcmp(texts[7], "Game Boy Color"));
    app_event(EV_DIGAMMA_CART0);
    assert(values[1]);
    app_event(PHONE_EV_PAGE(1));
    assert(values[1] && !values[6]);  // The selected row cannot open Play's hints.

    capabilities = PH_CAP_EXT | PH_CAP_SHOWN | PH_CAP_LIVE_PAGE;
    advance(2);
    assert(strstr(texts[5], "FruitBasket 0.2.5") && !pictures && !audio_enabled);
#ifdef PH_CAP_AUDIO
    capabilities |= PH_CAP_AUDIO;
    advance(1);
    assert(output == OUTPUT_PHONE && speakers == SPEAKERS_BOTH);  // Both by default
    capabilities &= ~PH_CAP_AUDIO;
    advance(1);
    assert(output == OUTPUT_PS5 && speakers == SPEAKERS_TV);
#endif
    capabilities |= PH_CAP_PAD;
    shown = pad_available = 1;
    buttons = edges = PHONE_PAD_CROSS;
    advance(4);
    assert(strstr(texts[5], "Release the controller") && !audio_enabled);
    buttons = 0;
    advance(60);
    assert(pictures > 2 && audio_enabled && pcm_batches > 0);
    memcpy(baseline, last_frame, sizeof baseline);
    buttons = edges = PHONE_PAD_RIGHT | PHONE_PAD_CROSS;
    advance(40);
    assert(memcmp(baseline, last_frame, sizeof baseline));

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
    assert(values[6] == 1);
    buttons = PHONE_PAD_L1 | PHONE_PAD_R1;
    edges = PHONE_PAD_R1;
    advance(1);
    assert(!audio_enabled && strstr(texts[2], "Unmute"));
    buttons = 0;
    advance(1);
    assert(!values[6]);

    // Circle is a game button; L1 + R3 asks the host for the page that opened the game.
    buttons = edges = PHONE_PAD_CIRCLE;
    advance(1);
    assert(requested_page < 0);
    buttons = PHONE_PAD_L1 | PHONE_PAD_R3;
    edges = PHONE_PAD_R3;
    advance(1);
    assert(requested_page >= 0 && requested_page != 1);
    buttons = 0;

    app_event(PHONE_EV_PAGE(0));
    assert(values[1] == 1);
    app_event(PHONE_EV_PAGE(8));
    assert(strstr(texts[0], "Pocket Black") && strstr(texts[1], "Integer") && !strcmp(texts[4], "Sound · None"));
    assert(!strcmp(texts[6], "Fast forward · 200%"));
    app_event(EV_DIGAMMA_THEME);
    assert(strstr(texts[0], "Atomic Purple") && strstr(texts[4], "None"));
    app_event(EV_DIGAMMA_AUDIO);  // no app sound on this host: None -> TV, played by Digamma itself
    assert(!strcmp(texts[4], "Sound · TV") && output == OUTPUT_PS5);
    app_event(EV_DIGAMMA_SPEED);
    assert(!strcmp(texts[6], "Fast forward · 300%"));
    assert(strstr(texts[7], "Hold"));
    app_event(EV_DIGAMMA_FAST_KEY);
    assert(strstr(texts[7], "Toggle"));
    app_event(EV_DIGAMMA_FAST_KEY);
    assert(strstr(texts[7], "Hold"));
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "Square/Triangle"));
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "X/O swapped"));
    app_event(EV_DIGAMMA_BUTTONS);
    assert(strstr(texts[3], "Standard"));
    app_event(PHONE_EV_PAGE(0));
    assert(!strcmp(texts[1], "1") && values[1] == 1);
    app_event(PHONE_EV_PAGE(1));  // Resume from the start screen
    assert(values[1] && !values[6]);
    advance(30);
    assert(audio_enabled && output == OUTPUT_PS5 && strstr(texts[0], ".gbc") && !values[6]);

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
    app_event(EV_DIGAMMA_AUDIO);  // TV -> None (no Controller on this host)
    assert(!strcmp(texts[4], "Sound · None"));
#ifdef PH_CAP_AUDIO
    capabilities |= PH_CAP_AUDIO;
    advance(1);
    assert(strstr(texts[4], "None"));  // Keep an explicit choice.
    app_event(EV_DIGAMMA_AUDIO);
    assert(!strcmp(texts[4], "Sound · TV") && output == OUTPUT_PHONE && speakers == SPEAKERS_TV);
    app_event(EV_DIGAMMA_AUDIO);
    assert(!strcmp(texts[4], "Sound · Controller") && speakers == SPEAKERS_CONTROLLER);
    app_event(EV_DIGAMMA_AUDIO);
    assert(!strcmp(texts[4], "Sound · Both") && speakers == SPEAKERS_BOTH);
    app_event(EV_DIGAMMA_AUDIO);
    assert(!strcmp(texts[4], "Sound · None"));
    app_event(EV_DIGAMMA_AUDIO);
    app_event(EV_DIGAMMA_AUDIO);
    capabilities &= ~PH_CAP_AUDIO;
    advance(1);
    assert(!strcmp(texts[4], "Sound · TV") && output == OUTPUT_PS5 && speakers == SPEAKERS_TV);
#endif
    puts("Stock Digamma app flow passed controller, playback, mute, sound and fast forward settings, and clean L1 hints.");
}
