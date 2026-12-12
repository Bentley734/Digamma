#ifndef DIGAMMA_FRAME_H
#define DIGAMMA_FRAME_H

#include "emulation.h"

#define DIGAMMA_FRAME_SIDE 256u
#define DIGAMMA_FRAME_BYTES (DIGAMMA_FRAME_SIDE * DIGAMMA_FRAME_SIDE)

enum digamma_theme {
    DIGAMMA_THEME_POCKET_BLACK,
    DIGAMMA_THEME_ATOMIC_PURPLE,
    DIGAMMA_THEME_PLAIN,
    DIGAMMA_THEME_COUNT,
};

/* Encode the 160×144 core frame for a 256×256 FruitBasket BC7 texture.
 * Call from Digamma's rendering thread. The block cache is shared across calls. */
void digamma_encode_frame(const uint8_t *rgba, uint8_t out[DIGAMMA_FRAME_BYTES]);
/* Center the core's pixel grid at 1:1 in the game texture. If it exceeds
 * the texture, sample it at a uniform 1:2 (or smaller integral) ratio.
 * Pixels outside the game are transparent for compositing over the skin. */
int digamma_encode_video(struct digamma_video video, enum digamma_system system,
                          uint8_t out[DIGAMMA_FRAME_BYTES]);
/* Scale the complete source raster into a centered 256×240 aperture while
 * preserving its aspect ratio to the nearest texel. */
int digamma_encode_fit_video(struct digamma_video video, uint8_t out[DIGAMMA_FRAME_BYTES]);
/* The square phone image displays each encoded pixel at this integer multiple. */
unsigned digamma_video_scale(struct digamma_video video, enum digamma_system system,
                             enum digamma_theme theme);

#endif
