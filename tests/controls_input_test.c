#include <assert.h>
#include <stdio.h>

#include "controls_input.h"

static uint16_t tick(struct digamma_l1_input *l1, double now, uint16_t held, uint16_t pressed)
{
    const uint16_t original_held = held;
    const uint16_t original_pressed = pressed;
    digamma_l1_filter(l1, now, &held, &pressed);
    assert(held == (uint16_t)(original_held & ~DIGAMMA_SELECT));
    assert((pressed & ~DIGAMMA_SELECT) == (original_pressed & ~DIGAMMA_SELECT));
    return pressed & DIGAMMA_SELECT;
}

int main(void)
{
    assert(digamma_square_triangle(DIGAMMA_B) == DIGAMMA_A);
    assert(digamma_square_triangle(FB_DIGAMMA_TRIANGLE) == DIGAMMA_B);
    assert(digamma_square_triangle(DIGAMMA_A) == FB_DIGAMMA_TRIANGLE);
    const uint16_t other = DIGAMMA_RIGHT | DIGAMMA_START | DIGAMMA_SELECT | FB_DIGAMMA_L2 | FB_DIGAMMA_L3;
    assert(digamma_square_triangle(other | DIGAMMA_B | FB_DIGAMMA_TRIANGLE) ==
           (other | DIGAMMA_A | DIGAMMA_B));

    assert(digamma_standard(FB_DIGAMMA_CIRCLE, DIGAMMA_GB) == DIGAMMA_B);
    assert(digamma_standard(DIGAMMA_A, DIGAMMA_GBA) == DIGAMMA_A);  // Cross
    assert(digamma_standard(DIGAMMA_B | FB_DIGAMMA_TRIANGLE, DIGAMMA_NES) == 0);
    assert(digamma_standard(FB_DIGAMMA_TRIANGLE | DIGAMMA_B, DIGAMMA_SNES) == (FB_DIGAMMA_TRIANGLE | FB_DIGAMMA_L3));
    assert(digamma_standard(DIGAMMA_B | DIGAMMA_A | FB_DIGAMMA_CIRCLE, DIGAMMA_GENESIS) ==
           (DIGAMMA_A | DIGAMMA_B | FB_DIGAMMA_TRIANGLE));
    assert(digamma_standard(other | FB_DIGAMMA_CIRCLE, DIGAMMA_GB) == (other | DIGAMMA_B));
    assert(digamma_square_triangle(FB_DIGAMMA_CIRCLE) == FB_DIGAMMA_L3);  // SNES Y, Genesis Z
    assert(digamma_standard(FB_DIGAMMA_TRIANGLE, DIGAMMA_GENESIS) == FB_DIGAMMA_L3);  // Genesis Z

    assert(digamma_standard(digamma_swap_cross_circle(DIGAMMA_A), DIGAMMA_GB) == DIGAMMA_B);  // Cross B
    assert(digamma_standard(digamma_swap_cross_circle(FB_DIGAMMA_CIRCLE), DIGAMMA_GBA) == DIGAMMA_A);  // Circle A
    assert(digamma_standard(digamma_swap_cross_circle(DIGAMMA_A), DIGAMMA_GENESIS) == FB_DIGAMMA_TRIANGLE);  // Cross C
    assert(digamma_swap_cross_circle(other) == other);

    struct digamma_l1_input l1 = {0};
    assert(!tick(&l1, 1.0, DIGAMMA_SELECT, DIGAMMA_SELECT));
    assert(!tick(&l1, 2.0, DIGAMMA_SELECT, 0));
    assert(!digamma_help_visible(&l1)); // inherited held key must release first
    assert(!tick(&l1, 2.1, 0, 0));

    assert(!tick(&l1, 2.2, DIGAMMA_SELECT | DIGAMMA_A, DIGAMMA_SELECT | DIGAMMA_A));
    assert(!tick(&l1, 2.3, DIGAMMA_SELECT, 0));
    assert(tick(&l1, 2.4, DIGAMMA_RIGHT, DIGAMMA_RIGHT) == DIGAMMA_SELECT);
    assert(!tick(&l1, 2.5, 0, 0));
    assert(!digamma_help_visible(&l1)); // tap pulses exactly once

    assert(tick(&l1, 2.55, 0, DIGAMMA_SELECT) == DIGAMMA_SELECT); // complete tap between polls
    assert(!tick(&l1, 2.6, DIGAMMA_SELECT, DIGAMMA_SELECT));
    assert(!tick(&l1, 2.93, DIGAMMA_SELECT, 0));
    assert(!digamma_help_visible(&l1));
    assert(!tick(&l1, 2.96, DIGAMMA_SELECT, 0));
    assert(digamma_help_visible(&l1));
    assert(!tick(&l1, 3.0, DIGAMMA_SELECT | DIGAMMA_B, DIGAMMA_B));
    assert(digamma_help_visible(&l1));
    assert(!tick(&l1, 3.1, 0, 0));
    assert(!digamma_help_visible(&l1));

    assert(!tick(&l1, 4.0, DIGAMMA_SELECT, DIGAMMA_SELECT));
    assert(!tick(&l1, 4.5, 0, 0)); // no Select if a delayed poll misses the help threshold
    assert(!digamma_help_visible(&l1));
    assert(!tick(&l1, 5.0, DIGAMMA_SELECT, DIGAMMA_SELECT));
    assert(!tick(&l1, 5.4, DIGAMMA_SELECT, 0));
    assert(digamma_help_visible(&l1));
    l1 = (struct digamma_l1_input){0}; // focus lost or the game page exited
    assert(!digamma_help_visible(&l1));
    assert(!tick(&l1, 5.5, DIGAMMA_SELECT, DIGAMMA_SELECT));
    assert(!tick(&l1, 6.0, 0, 0));
    assert(!tick(&l1, 6.2, DIGAMMA_SELECT, DIGAMMA_SELECT));
    assert(!tick(&l1, 6.1, DIGAMMA_SELECT, 0)); // clock resync cancels the pending tap
    assert(!tick(&l1, 6.3, 0, 0));

    puts("Face-button mapping, L1 tap, held help, focus loss, and clock resync passed.");
    return 0;
}
