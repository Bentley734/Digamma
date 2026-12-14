/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DIGAMMA_PC_SOUND_H
#define DIGAMMA_PC_SOUND_H

#include "audio_input.h"

/* Call on the emulation thread. Connect the sink only if start succeeds.
 * Disconnect and stop on pause, mute or cartridge change to discard pending PCM. */
int pc_sound_start(void);
void pc_sound_volume(unsigned percent);
void pc_sound_feed(const int16_t *samples, size_t frames, unsigned rate, unsigned channels);
void pc_sound_stop(void);

#endif
