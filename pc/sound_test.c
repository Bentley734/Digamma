/* Build this test alone with -I. -lwinmm. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "sound.c"

static void interpolation(void)
{
    /* These batches stay below the pre-roll threshold, so no device is needed. */
    sound.device = (HWAVEOUT)&sound;
    int16_t mono[] = {0, 1000, -1000};
    pc_sound_feed(mono, 1, 24000, 1);
    pc_sound_feed(mono + 1, 2, 24000, 1);
    assert(sound.used == 4);
    for (unsigned channel = 0; channel < 2; ++channel) {
        assert(sound.pcm[0][0][channel] == 0);
        assert(sound.pcm[0][1][channel] == 500);
        assert(sound.pcm[0][2][channel] == 1000);
        assert(sound.pcm[0][3][channel] == 0);
    }
    int16_t stereo[] = {-1, 1, -2, 2, -3, 3};
    pc_sound_feed(stereo, 3, 96000, 2);
    pc_sound_feed(stereo, 3, 48000, 2);
    assert(sound.used == 8);
    assert(sound.pcm[0][4][0] == -1 && sound.pcm[0][4][1] == 1);
    assert(!memcmp(sound.pcm[0][5], stereo, sizeof stereo));

    const int16_t limits[] = {INT16_MIN, INT16_MAX};
    pc_sound_volume(50);
    pc_sound_feed(limits,1,48000,2);
    assert(sound.pcm[0][8][0] == -16384 && sound.pcm[0][8][1] == 16383);
    pc_sound_volume(0);
    pc_sound_feed(limits,1,48000,2);
    assert(!sound.pcm[0][9][0] && !sound.pcm[0][9][1]);
    pc_sound_volume(110);
    pc_sound_feed(limits,1,48000,2);
    assert(!memcmp(sound.pcm[0][10],limits,sizeof limits));

    int16_t silence[641] = {0};
    pc_sound_feed(silence, 210, 32093, 1);
    pc_sound_feed(silence, 431, 32093, 1);
    assert(sound.staged * FRAMES + sound.used == 11 + (640 * RATE + 32092) / 32093);
    memset(&sound, 0, sizeof sound);
}

int main(void)
{
    interpolation();
    puts("PCM channel mapping, interpolation, rate changes and fractional timing passed.");
    if (!pc_sound_start()) {
        puts("No waveOut device available. Skipping silent playback test.");
        return 0;
    }
    int16_t silence[FRAMES * 2] = {0};
    assert(!waveOutPause(sound.device));
    for (unsigned i = 0; i < BLOCKS + 1; ++i) pc_sound_feed(silence, FRAMES, RATE, 2);
    assert(sound.next == 0 && sound.used == 0);
    for (unsigned i = 0; i < BLOCKS; ++i) assert(queued(i));
    assert(!waveOutRestart(sound.device));
    for (int i = 0; i < 200 && queued(BLOCKS - 1); ++i) Sleep(10);
    assert(!queued(BLOCKS - 1));
    for (unsigned i = 0; i < PREROLL; ++i) pc_sound_feed(silence, FRAMES, RATE, 2);
    assert(sound.next == PREROLL);
    pc_sound_stop();
    assert(!sound.device && pc_sound_start());
    pc_sound_stop();
    puts("Silent waveOut playback, queue bounds, re-priming and restart passed.");
}
