#ifndef DIGAMMA_FRUITYMUSIC_H
#define DIGAMMA_FRUITYMUSIC_H

#include <stdint.h>

/* read_pcm runs on the server thread and must promptly fill a 512-frame
 * interleaved stereo block, using silence when audio is unavailable. */
int fruitymusic_start(void (*read_pcm)(int16_t samples[1024]));
void fruitymusic_stop(void);
int fruitymusic_streaming(void);

#endif
