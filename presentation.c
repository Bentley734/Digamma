#include "presentation.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct snapshot {
    uint8_t *pixels;
    size_t capacity;
    struct digamma_video video;
    enum digamma_system system;
    unsigned scale;
    int fit;
    uint64_t epoch;
};

static struct {
    pthread_mutex_t lock;
    pthread_cond_t ready;
    pthread_t worker;
    struct snapshot pending;
    uint64_t epoch;
    int started, stopping, have_pending, have_frame;
    uint8_t frame[DIGAMMA_FRAME_BYTES];
    unsigned scale;
} presentation = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .ready = PTHREAD_COND_INITIALIZER,
};

static void *presentation_worker(void *unused)
{
    (void)unused;
    static uint8_t encoded[DIGAMMA_FRAME_BYTES];
    struct snapshot work = {0};

    pthread_mutex_lock(&presentation.lock);
    while (!presentation.stopping) {
        if (!presentation.have_pending) {
            pthread_cond_wait(&presentation.ready, &presentation.lock);
            continue;
        }

        // Exchange the two scratch buffers so the app can replace the pending
        // frame while the encoder reads its own snapshot without the lock.
        struct snapshot next = presentation.pending;
        presentation.pending = work;
        work = next;
        presentation.have_pending = 0;
        pthread_mutex_unlock(&presentation.lock);

        int result = work.fit == PRESENT_SP_FIT ? digamma_encode_sp_video(work.video, encoded) :
                     work.fit ? digamma_encode_fit_video(work.video, encoded) :
                               digamma_encode_video(work.video, work.system, encoded);

        pthread_mutex_lock(&presentation.lock);
        if (!result && !presentation.stopping && work.epoch == presentation.epoch) {
            memcpy(presentation.frame, encoded, sizeof encoded);
            presentation.scale = work.scale;
            presentation.have_frame = 1;
        }
    }
    pthread_mutex_unlock(&presentation.lock);
    free(work.pixels);
    return NULL;
}

int digamma_present_submit(struct digamma_video video, enum digamma_system system, int fit, unsigned scale)
{
    size_t pitch = video.width * (size_t)4;
    if (!video.rgba || !video.width || !video.height || video.width > 1024 || video.height > 1024 ||
        video.pitch < pitch || video.pitch > 4096)
        return -1;

    pthread_mutex_lock(&presentation.lock);
    if (presentation.stopping) {
        pthread_mutex_unlock(&presentation.lock);
        return -1;
    }

    struct snapshot *pending = &presentation.pending;
    size_t size = pitch * video.height;
    if (pending->capacity < size) {
        uint8_t *pixels = realloc(pending->pixels, size);
        if (!pixels) {
            pthread_mutex_unlock(&presentation.lock);
            return -1;
        }
        pending->pixels = pixels;
        pending->capacity = size;
    }
    if (!presentation.started) {
        if (pthread_create(&presentation.worker, NULL, presentation_worker, NULL)) {
            pthread_mutex_unlock(&presentation.lock);
            return -1;
        }
        presentation.started = 1;
    }

    if (video.pitch == pitch) {
        memcpy(pending->pixels, video.rgba, size);
    } else {
        for (unsigned row = 0; row < video.height; ++row)
            memcpy(pending->pixels + row * pitch, video.rgba + row * video.pitch, pitch);
    }
    pending->video = (struct digamma_video){pending->pixels, video.width, video.height, pitch};
    pending->system = system;
    pending->fit = fit;
    pending->scale = scale;
    pending->epoch = presentation.epoch;
    presentation.have_pending = 1;
    pthread_cond_signal(&presentation.ready);
    pthread_mutex_unlock(&presentation.lock);
    return 0;
}

int digamma_present_take(uint8_t out[DIGAMMA_FRAME_BYTES], unsigned *scale)
{
    pthread_mutex_lock(&presentation.lock);
    int available = presentation.have_frame;
    if (available) {
        memcpy(out, presentation.frame, sizeof presentation.frame);
        *scale = presentation.scale;
        presentation.have_frame = 0;
    }
    pthread_mutex_unlock(&presentation.lock);
    return available;
}

void digamma_present_reset(void)
{
    pthread_mutex_lock(&presentation.lock);
    ++presentation.epoch;
    presentation.have_pending = presentation.have_frame = 0;
    pthread_mutex_unlock(&presentation.lock);
}

void digamma_present_shutdown(void)
{
    pthread_mutex_lock(&presentation.lock);
    if (presentation.stopping) {
        pthread_mutex_unlock(&presentation.lock);
        return;
    }
    presentation.stopping = 1;
    presentation.have_pending = presentation.have_frame = 0;
    int started = presentation.started;
    pthread_cond_signal(&presentation.ready);
    pthread_mutex_unlock(&presentation.lock);
    if (started) pthread_join(presentation.worker, NULL);
    free(presentation.pending.pixels);
    presentation.pending = (struct snapshot){0};
}
