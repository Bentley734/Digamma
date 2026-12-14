#pragma once

#include "frame.h"

enum { PRESENT_INTEGER, PRESENT_FIT, PRESENT_SP_FIT };

/* These functions are called from the phone app thread. */
int digamma_present_submit(struct digamma_video video, enum digamma_system system, int fit, unsigned scale);
int digamma_present_take(uint8_t out[DIGAMMA_FRAME_BYTES], unsigned *scale);
void digamma_present_reset(void);
void digamma_present_shutdown(void);
