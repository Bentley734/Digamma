// SPDX-License-Identifier: GPL-3.0-or-later
// Digamma RN targets the FruitBasket mixer exclusively. The native cores call
// their audio sink on the app thread during runFrame. All queue operations and
// SDK calls stay there. Interpolation follows Digamma v0.4.17's audio.c.
#include "audio.h"
#include "phone.h"
#include <string.h>

enum {
    rate = 48000, quantum = 256, packet = 2 * quantum,
    prime = 4 * quantum, capacity = 16 * quantum
};
static struct {
    int handle, active, primed;
    enum digamma_speakers speakers;
    unsigned volume, source_rate, channels, phase;
    int16_t last[2], pcm[capacity][2];
    unsigned read, count;
    int64_t next, last_write;
    unsigned dropped, retries, late;
    struct digamma_audio_stats stats;
} audio = {.volume = 100, .speakers = SPEAKERS_BOTH};

int digamma_audio_set_output(enum digamma_output output, enum digamma_speakers speakers) {
    if (audio.active || output != OUTPUT_PHONE ||
        speakers < SPEAKERS_TV || speakers > SPEAKERS_BOTH) return -1;
    audio.speakers = speakers;
    return 0;
}

int digamma_audio_active(int enabled) {
    if (audio.active == !!enabled) return 0;
    if (audio.handle > 0) phone_audio_close(audio.handle);
    // Report timing trouble only after playback stops. Logging every late
    // write would add more synchronous file I/O to the same busy tick.
    if (audio.dropped || audio.retries || audio.late)
        phone_log("Mixer: %u late intervals (>20 ms), %u write retries, %u discarded frames",
                  audio.late, audio.retries, audio.dropped);
    audio.dropped = audio.retries = audio.late = 0;
    audio.handle = audio.primed = 0;
    audio.active = !!enabled;
    audio.next = audio.last_write = 0;
    audio.read = audio.count = audio.source_rate = audio.phase = 0;
    audio.stats = (struct digamma_audio_stats){0};
    return 0;
}

void digamma_audio_shutdown(void) { digamma_audio_active(0); }
void digamma_audio_volume(unsigned percent) { audio.volume = percent > 100 ? 100 : percent; }
void digamma_audio_stats(struct digamma_audio_stats *out) { *out = audio.stats; }
const char *digamma_audio_status(void) {
    if (!audio.active) return "Game audio off";
    if (audio.handle < 0) return "Phone audio unavailable";
    return audio.primed ? "Game audio through Phone" : "Starting game audio";
}

static void append(int16_t left, int16_t right) {
    unsigned i = (audio.read + audio.count) % capacity;
    audio.pcm[i][0] = left;
    audio.pcm[i][1] = right;
    if (audio.count < capacity) ++audio.count;
    else {
        audio.read = (audio.read + 1) % capacity;
        ++audio.dropped;
    }
}

void digamma_audio_feed(const int16_t *samples, size_t frames, unsigned hz, unsigned channels) {
    if (!audio.active || !samples || !frames || (channels != 1 && channels != 2) ||
        hz < 8000 || hz > 192000 || frames > hz / 2) return;
    audio.stats.input_frames += frames;
    if (audio.source_rate != hz || audio.channels != channels) {
        audio.source_rate = hz;
        audio.channels = channels;
        audio.phase = 0;
        if (hz != rate) {
            audio.last[0] = samples[0];
            audio.last[1] = samples[channels - 1];
            samples += channels;
            --frames;
        }
    }
    for (size_t i = 0; i < frames; ++i, samples += channels) {
        int left = samples[0], right = samples[channels - 1];
        if (hz == rate) {
            append(left, right);
            continue;
        }
        while (audio.phase < rate) {
            int p = (int)audio.phase;
            append((audio.last[0] * (rate-p) + left*p) / rate,
                   (audio.last[1] * (rate-p) + right*p) / rate);
            audio.phase += hz;
        }
        audio.phase -= rate;
        audio.last[0] = left;
        audio.last[1] = right;
    }
}

// FruitBasket 0.3.0 consumes 256 frames at a time, primes with 512 and
// discards its whole queue above 1536. Keep the reserve on our side. One
// write per tick, up to 512 frames, also when recovering from a late tick.
void digamma_audio_tick(double now) {
    if (!audio.active) return;
    // Schedule in whole samples. Adding fractional seconds to epoch time
    // on every write would accumulate rounding error over a long game.
    int64_t clock = (int64_t)(now * rate + 0.5);
    if (clock < audio.next) {
        if (audio.next - clock <= (audio.handle <= 0 ? rate : packet)) return;
        audio.primed = 0; // The SDK's wall clock moved backwards.
    }
    if (audio.handle <= 0) {
        audio.handle = phone_audio_open((unsigned)audio.speakers | PHONE_AUDIO_APP_SHOWN);
        if (audio.handle <= 0) {
            audio.next = clock + rate;
            return;
        }
    }
    if (!audio.primed || clock - audio.last_write > rate/20) {
        // A prolonged outage should not replay old sound on reconnect.
        if (audio.count > 2*prime) {
            audio.dropped += audio.count - 2*prime;
            audio.read = (audio.read + audio.count - 2*prime) % capacity;
            audio.count = 2*prime;
        }
        if (audio.count < prime) return;
        audio.next = clock - 3*quantum;
        audio.primed = 1;
    }
    if (audio.count < quantum) return;
    // The host re-primes when it runs dry. Cap catch-up at three missed
    // mixer ticks, otherwise trying to repay time can flush its entire ring.
    if (audio.next < clock - 3*quantum) audio.next = clock - 3*quantum;
    unsigned frames = clock - audio.next >= quantum && audio.count >= packet ? packet : quantum;
    int16_t block[2*packet];
    unsigned peak = 0;
    for (unsigned i = 0; i < frames; ++i) {
        const int16_t *s = audio.pcm[(audio.read+i) % capacity];
        for (int c = 0; c < 2; ++c) {
            int sample = s[c] * (int)audio.volume / 100;
            block[2*i+c] = (int16_t)sample;
            unsigned magnitude = (unsigned)(sample < 0 ? -sample : sample);
            if (magnitude > peak) peak = magnitude;
        }
    }
    int sent = phone_audio_write(audio.handle, block, frames);
    if (sent <= 0 || (unsigned)sent > frames) {
        ++audio.retries;
        audio.stats.output_error = sent;
        return;
    }
    audio.read = (audio.read + sent) % capacity;
    audio.count -= sent;
    audio.stats.output_frames += sent;
    if (peak > audio.stats.peak) audio.stats.peak = peak;
    audio.next += sent;
    if (audio.last_write && clock - audio.last_write > rate/50) ++audio.late;
    audio.last_write = clock;
}
