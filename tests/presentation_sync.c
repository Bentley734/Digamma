// App and layout tests drive a simulated clock, with a synchronous presenter.
#include <string.h>

#include "presentation.h"

static uint8_t frame[DIGAMMA_FRAME_BYTES];
static unsigned frame_scale;
static int ready;

int digamma_present_submit(struct digamma_video video, enum digamma_system system, int fit, unsigned scale)
{
    int status = fit == PRESENT_SP_FIT ? digamma_encode_sp_video(video, frame) :
                 fit ? digamma_encode_fit_video(video, frame) : digamma_encode_video(video, system, frame);
    frame_scale = scale;
    ready = status == 0;
    return status;
}

int digamma_present_take(uint8_t out[DIGAMMA_FRAME_BYTES], unsigned *scale)
{
    if (!ready) return 0;
    memcpy(out, frame, sizeof frame);
    *scale = frame_scale;
    ready = 0;
    return 1;
}

void digamma_present_reset(void) { ready = 0; }
void digamma_present_shutdown(void) { digamma_present_reset(); }
