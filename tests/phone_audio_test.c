// SPDX-License-Identifier: GPL-3.0-or-later
// Deterministic device doubles. The app owns the input ring and all pacing.
#include <assert.h>
#include <stdio.h>
#include "../phone_audio.c"

static int handle, fail_open, writes, result, opens;
static unsigned route, accepted, attempts;
static int16_t last[1024];

void phone_log(const char *message, ...) { (void)message; }
int phone_audio_open(unsigned flags) {
    assert(!handle);
    route = flags;
    ++opens;
    return fail_open ? -1 : (handle = opens);
}
int phone_audio_close(int h) {
    assert(handle && h == handle);
    handle = 0;
    return 0;
}
int phone_audio_write(int h, const int16_t *samples, unsigned n) {
    assert(h && handle == h && samples && n && n <= 512);
    ++attempts;
    if (result <= 0) return result;
    accepted = result < (int)n ? (unsigned)result : n;
    memcpy(last, samples, 2*accepted*sizeof *last);
    ++writes;
    return (int)accepted;
}

static void begin(enum digamma_speakers speakers) {
    assert(!digamma_audio_active(0));
    assert(!handle && !audio.count);
    assert(!digamma_audio_set_output(OUTPUT_PHONE, speakers));
    assert(!digamma_audio_active(1));
    digamma_audio_volume(100);
    fail_open = writes = attempts = accepted = 0;
    result = 512;
}

static void routes(void) {
    int16_t pcm[4096];
    for (int i=0; i<4096; ++i) pcm[i] = i-2048;
    begin(SPEAKERS_TV);
    fail_open = 1;
    digamma_audio_feed(pcm, 2048, 48000, 2);
    digamma_audio_tick(1);
    assert(!attempts && !handle);
    fail_open = 0;
    result = 0;
    digamma_audio_tick(2);
    assert(handle && route == PHONE_AUDIO_TV && attempts == 1 && audio.count == 2048);
    result = -1;
    digamma_audio_tick(2.004);
    assert(attempts == 2 && audio.count == 2048);
    result = 120;
    digamma_audio_tick(2.008);
    assert(accepted == 120 && !memcmp(last, pcm, 120*4));
    assert(audio.count == 2048-120 && audio.retries == 2);
    result = 512;
    digamma_audio_volume(50);
    digamma_audio_tick(2.012);
    assert(accepted && last[0] == pcm[240]/2 && last[1] == pcm[241]/2);
    assert(!digamma_audio_active(0));
    digamma_audio_feed(pcm, 2048, 48000, 2);
    digamma_audio_tick(3);
    assert(!handle && !audio.count);
    begin(SPEAKERS_CONTROLLER);
    for (int i=0; i<4096; ++i) pcm[i] = -1234;
    digamma_audio_feed(pcm, 256, 24000, 1);
    digamma_audio_tick(4);
    assert(!writes && route == PHONE_AUDIO_PAD);
    digamma_audio_feed(pcm, 257, 24000, 1);
    digamma_audio_tick(4.006);
    assert(accepted == 512 && audio.count == 512);
    for (unsigned i=0; i<accepted*2; ++i) assert(last[i] == -1234);
    digamma_audio_feed(pcm, 2048, 48000, 2);
    digamma_audio_tick(4.200);
    assert(audio.late == 1 && audio.dropped == 512 && audio.count == 1536);
    digamma_audio_shutdown();
    assert(!handle && !audio.count);
}

static int16_t sample(unsigned n) { return (int16_t)(n%30000+1); }

// Replay 32 seconds of GBA timing and the mixer's 256-frame reads with
// 16 possible phases. 512 frames prime an empty stream, 1536 is its limit.
static void playback(unsigned gap_ms) {
    begin(SPEAKERS_BOTH);
    unsigned queued[16]={0}, consumed[16]={0}, read=0, produced=0, frame=0;
    const double interval = 280896.0 / 16777216;
    for (unsigned ms=0; ms <= 32000; ms += ms && !(ms%5000) ? gap_ms : 4) {
        while (frame*interval <= ms/1000.0) {
            unsigned total = 117 + (unsigned)(frame*interval*48000 + .5);
            int16_t block[2*810];
            assert(total-produced <= 810);
            for (unsigned i=0; i<total-produced; ++i) {
                block[2*i] = sample(produced+i);
                block[2*i+1] = -block[2*i];
            }
            digamma_audio_feed(block, total-produced, 48000, 2);
            produced = total;
            ++frame;
        }
        unsigned before = attempts;
        accepted = 0;
        digamma_audio_tick(1700000000.0 + ms/1000.0);
        assert(attempts-before <= 1 && route == (PHONE_AUDIO_TV|PHONE_AUDIO_PAD));
        if (!accepted) continue;
        for (unsigned i=0; i<accepted; ++i) {
            assert(last[2*i] == sample(read+i) && last[2*i+1] == -last[2*i]);
        }
        for (unsigned p=0; p<16; ++p) {
            unsigned elapsed = (ms*48+p*16)/256*256;
            unsigned drained = elapsed - consumed[p];
            consumed[p] = elapsed;
            if (gap_ms <= 12 && read) assert(queued[p] > drained);
            queued[p] = drained >= queued[p] ? 512 : queued[p] - drained;
            queued[p] += accepted;
            assert(queued[p] <= 1536);
        }
        read += accepted;
    }
    struct digamma_audio_stats stats;
    digamma_audio_stats(&stats);
    assert(stats.input_frames == produced && stats.output_frames == read);
    assert(!audio.dropped && produced == read + audio.count && audio.count < 2048);
    printf("Mixer: %u ms ticks at 5 s intervals, %u stereo frames, no app drops or mixer overflow.\n",
           gap_ms, produced);
    digamma_audio_shutdown();
}

int main(void) {
    routes();
    playback(4);
    playback(12);
    playback(20);
    playback(24);
    return 0;
}
