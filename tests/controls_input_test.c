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

static void check_stick(int direct)
{
    uint16_t action = direct ? DIGAMMA_START : FB_DIGAMMA_R2;
    struct digamma_l1_input select = {.phase = DIGAMMA_L1_READY};
    struct digamma_l3_input stick = {0};
    uint16_t held = FB_DIGAMMA_L3, pressed = held;
    digamma_l3_filter(&stick, &select, 1.0, direct, 1, &held, &pressed);
    assert(!held && !pressed);
    digamma_l3_filter(&stick, &select, 1.02, direct, 1, &held, &pressed);
    assert(!held && pressed == action); /* quick tap */
    held = pressed = FB_DIGAMMA_L3;
    digamma_l3_filter(&stick, &select, 2.0, direct, 1, &held, &pressed);
    assert(!held && !pressed);
    held = FB_DIGAMMA_L3;
    digamma_l3_filter(&stick, &select, 2.1, direct, 1, &held, &pressed);
    assert(held == action && pressed == action);
    held = pressed = 0;
    digamma_l3_filter(&stick, &select, 2.2, direct, 1, &held, &pressed);
    assert(!held && !pressed);

    assert(!tick(&select, 3.0, DIGAMMA_SELECT, DIGAMMA_SELECT));
    held = DIGAMMA_SELECT | FB_DIGAMMA_L3;
    pressed = FB_DIGAMMA_L3;
    digamma_l3_filter(&stick, &select, 3.01, direct, 1, &held, &pressed);
    assert(!tick(&select, 3.01, held, pressed));
    held = FB_DIGAMMA_L3;
    digamma_l3_filter(&stick, &select, 3.12, direct, 1, &held, &pressed);
    assert(held == FB_DIGAMMA_L3 && pressed == held);
    assert(!tick(&select, 3.12, held, pressed)); /* no phantom Select */
    held = pressed = 0;
    digamma_l3_filter(&stick, &select, 3.2, direct, 1, &held, &pressed);
    assert(!held && !pressed);
}

int main(void)
{
    for (unsigned mask = 0; mask < 65536; ++mask)
        assert(digamma_from_phone_pad(mask) == digamma_from_phone_pad(mask ^ 0x0200u));
    check_stick(0);
    check_stick(1);
    assert(digamma_square_triangle(DIGAMMA_B) == DIGAMMA_A);
    assert(digamma_square_triangle(FB_DIGAMMA_TRIANGLE) == DIGAMMA_B);
    assert(digamma_square_triangle(DIGAMMA_A) == FB_DIGAMMA_TRIANGLE);
    const uint16_t other = DIGAMMA_RIGHT | DIGAMMA_START | DIGAMMA_SELECT | FB_DIGAMMA_L2 | FB_DIGAMMA_L3;
    assert(digamma_square_triangle(other | DIGAMMA_B | FB_DIGAMMA_TRIANGLE) ==
           (other | DIGAMMA_A | DIGAMMA_B));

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
