/* Native Windows output for Digamma. SPDX-License-Identifier: GPL-3.0-or-later */
#include "sound.h"

#include <windows.h>
#include <mmsystem.h>
#include <string.h>

enum { RATE = 48000, FRAMES = RATE / 100, BLOCKS = 8, PREROLL = 3 };

static struct {
    HWAVEOUT device;
    WAVEHDR headers[BLOCKS];
    int16_t pcm[BLOCKS][FRAMES][2];
    unsigned next, staged, used;
    unsigned rate, channels, phase;
    int16_t previous[2];
} sound;

/* Apply gain to this player's PCM only, including resampled mono sources.
 * Keep it across output restarts for pause, state loads and fast-forward. */
static int volume_percent = 100;

void pc_sound_volume(unsigned percent)
{
    volume_percent = percent > 100 ? 100 : (int)percent;
}

void pc_sound_stop(void)
{
    if (!sound.device) return;
    waveOutReset(sound.device);
    for (unsigned i = 0; i < BLOCKS; ++i) {
        WAVEHDR *header = &sound.headers[i];
        if (header->dwFlags & WHDR_PREPARED)
            waveOutUnprepareHeader(sound.device, header, sizeof *header);
    }
    waveOutClose(sound.device);
    memset(&sound, 0, sizeof sound);
}

int pc_sound_start(void)
{
    if (sound.device) return 1;
    const WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0};
    HWAVEOUT device;
    if (waveOutOpen(&device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL)) return 0;
    sound.device = device;
    for (unsigned i = 0; i < BLOCKS; ++i) {
        WAVEHDR *header = &sound.headers[i];
        header->lpData = (LPSTR)sound.pcm[i];
        header->dwBufferLength = sizeof sound.pcm[i];
        if (waveOutPrepareHeader(device, header, sizeof *header)) {
            pc_sound_stop();
            return 0;
        }
    }
    return 1;
}

static int queued(unsigned index)
{
    const volatile WAVEHDR *header = &sound.headers[index];
    return (header->dwFlags & WHDR_INQUEUE) != 0;
}

static int append(int16_t left, int16_t right)
{
    unsigned index = (sound.next + sound.staged) % BLOCKS;
    /* The driver owns queued blocks. Drop excess audio if the emulator bursts. */
    if (!sound.used && queued(index)) return 0;
    sound.pcm[index][sound.used][0] = (int16_t)(left * volume_percent / 100);
    sound.pcm[index][sound.used][1] = (int16_t)(right * volume_percent / 100);
    if (++sound.used < FRAMES) return 1;
    sound.used = 0;

    /* Prime 30 ms on startup and after an underrun, then submit every 10 ms. */
    if (++sound.staged < PREROLL && !queued((sound.next + BLOCKS - 1) % BLOCKS)) return 1;
    while (sound.staged) {
        WAVEHDR *header = &sound.headers[sound.next];
        if (waveOutWrite(sound.device, header, sizeof *header)) {
            pc_sound_stop();
            return 0;
        }
        sound.next = (sound.next + 1) % BLOCKS;
        --sound.staged;
    }
    return 1;
}

void pc_sound_feed(const int16_t *samples, size_t frames, unsigned rate, unsigned channels)
{
    if (!sound.device || !samples || !frames || (channels != 1 && channels != 2) ||
        rate < 8000 || rate > 192000 || frames > rate / 2) return;

    if (rate == RATE) {
        sound.rate = RATE;
        for (size_t i = 0; i < frames; ++i, samples += channels)
            if (!append(samples[0], samples[channels - 1])) break;
        return;
    }

    /* Keep interpolation phase across the core's variable-sized audio batches. */
    if (sound.rate != rate || sound.channels != channels) {
        sound.rate = rate;
        sound.channels = channels;
        sound.phase = 0;
        sound.previous[0] = samples[0];
        sound.previous[1] = samples[channels - 1];
        samples += channels;
        --frames;
    }
    for (size_t i = 0; i < frames; ++i, samples += channels) {
        int16_t left = samples[0], right = samples[channels - 1];
        while (sound.phase < RATE) {
            int b = (int)sound.phase, a = RATE - b;
            if (!append((int16_t)((a * sound.previous[0] + b * left) / RATE),
                        (int16_t)((a * sound.previous[1] + b * right) / RATE))) {
                sound.rate = 0;
                return;
            }
            sound.phase += rate;
        }
        sound.phase -= RATE;
        sound.previous[0] = left;
        sound.previous[1] = right;
    }
}
