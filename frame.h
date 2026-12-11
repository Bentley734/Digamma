#ifndef DIGAMMA_FRAME_H
#define DIGAMMA_FRAME_H

#include "emulation.h"

#define DIGAMMA_FRAME_BYTES (256 * 256)

enum digamma_theme {
    DIGAMMA_THEME_POCKET_BLACK,
    DIGAMMA_THEME_ATOMIC_PURPLE,
    DIGAMMA_THEME_PLAIN,
    DIGAMMA_THEME_COUNT,
};

/* Encode the 160×144 core frame for a 256×256 FruitBasket BC7 texture.
 * Call from Digamma's rendering thread. The block cache is shared across calls. */
void digamma_encode_frame(const uint8_t *rgba, uint8_t out[DIGAMMA_FRAME_BYTES]);
/* Fit a core's frame into the existing 10:9 viewport, preserving display aspect. */
int digamma_encode_video(struct digamma_video video, enum digamma_system system,
                          uint8_t out[DIGAMMA_FRAME_BYTES]);
/* Initialize the static part once, then encode just the game window each frame. */
void digamma_theme_begin(enum digamma_theme theme, uint8_t out[DIGAMMA_FRAME_BYTES]);
int digamma_encode_themed_video(struct digamma_video video, enum digamma_system system,
                                 uint8_t out[DIGAMMA_FRAME_BYTES]);

#endif
