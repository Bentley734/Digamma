#define _POSIX_C_SOURCE 200809L
#include "presentation.h"

#include <assert.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static unsigned entered, allowed;
static uint8_t frame[DIGAMMA_FRAME_BYTES];

static void wait_for_encoder(unsigned count)
{
    struct timespec deadline;
    assert(clock_gettime(CLOCK_REALTIME, &deadline) == 0);
    deadline.tv_sec += 3;
    pthread_mutex_lock(&gate);
    while (entered < count)
        assert(pthread_cond_timedwait(&changed, &gate, &deadline) == 0);
    pthread_mutex_unlock(&gate);
}

static void release_encoder(unsigned count)
{
    pthread_mutex_lock(&gate);
    allowed = count;
    pthread_cond_signal(&changed);
    pthread_mutex_unlock(&gate);
}

static int capture(struct digamma_video video, int fit, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    pthread_mutex_lock(&gate);
    unsigned job = ++entered;
    pthread_cond_signal(&changed);
    while (job > allowed) pthread_cond_wait(&changed, &gate);
    pthread_mutex_unlock(&gate);

    assert(video.width == 2 && video.height == 2 && video.pitch == 8);
    memset(out, 0, DIGAMMA_FRAME_BYTES);
    out[0] = video.rgba[0];
    out[1] = video.rgba[video.pitch];
    out[2] = fit;
    return 0;
}

int digamma_encode_video(struct digamma_video video, enum digamma_system system,
                         uint8_t out[DIGAMMA_FRAME_BYTES])
{
    assert(system == DIGAMMA_GB);
    return capture(video, 0, out);
}

int digamma_encode_fit_video(struct digamma_video video, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    return capture(video, 1, out);
}

int digamma_encode_sp_video(struct digamma_video video, uint8_t out[DIGAMMA_FRAME_BYTES])
{
    return capture(video, PRESENT_SP_FIT, out);
}

static void take_frame(unsigned expected_scale, uint8_t first, uint8_t second, int fit)
{
    const struct timespec delay = {0, 1000000};
    unsigned scale;
    for (unsigned tries = 0; tries < 1000; ++tries) {
        if (digamma_present_take(frame, &scale)) {
            assert(scale == expected_scale && frame[0] == first && frame[1] == second && frame[2] == fit);
            return;
        }
        nanosleep(&delay, NULL);
    }
    assert(0 && "timed out taking the presentation frame");
}

int main(void)
{
    uint8_t pixels[24] = {10};
    struct digamma_video video = {pixels, 2, 2, 12};
    unsigned scale;
    assert(!digamma_present_take(frame, &scale));
    assert(digamma_present_submit((struct digamma_video){pixels, 2, 2, 7}, DIGAMMA_GB, 0, 3) == -1);
    pixels[12] = 11;
    assert(!digamma_present_submit(video, DIGAMMA_GB, 0, 3));
    wait_for_encoder(1);

    pixels[0] = 20;
    assert(!digamma_present_submit(video, DIGAMMA_GB, 0, 3));
    pixels[0] = 30;
    pixels[12] = 31;
    assert(!digamma_present_submit(video, DIGAMMA_GB, 1, 4));
    memset(pixels, 0, sizeof pixels);

    release_encoder(1);
    wait_for_encoder(2);
    take_frame(3, 10, 11, 0);
    release_encoder(2);
    take_frame(4, 30, 31, 1);

    assert(!digamma_present_submit(video, DIGAMMA_GB, 0, 3));
    wait_for_encoder(3);
    digamma_present_reset();
    pixels[0] = 50;
    pixels[12] = 51;
    assert(!digamma_present_submit(video, DIGAMMA_GB, 0, 3));
    release_encoder(3);
    wait_for_encoder(4);
    assert(!digamma_present_take(frame, &scale));
    release_encoder(4);
    take_frame(3, 50, 51, 0);
    assert(!digamma_present_submit(video, DIGAMMA_GB, PRESENT_SP_FIT, 1));
    wait_for_encoder(5);
    release_encoder(5);
    take_frame(1, 50, 51, PRESENT_SP_FIT);

    digamma_present_shutdown();
    assert(!digamma_present_take(frame, &scale));
    assert(digamma_present_submit(video, DIGAMMA_GB, 0, 3) == -1);
    digamma_present_shutdown();
    return 0;
}
