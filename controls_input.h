#ifndef DIGAMMA_CONTROLS_INPUT_H
#define DIGAMMA_CONTROLS_INPUT_H

#include "emulation.h"
#include "digamma_controls.h"

#define DIGAMMA_HELP_HOLD_SECONDS 0.35

enum digamma_l1_phase {
    DIGAMMA_L1_WAIT_RELEASE,
    DIGAMMA_L1_READY,
    DIGAMMA_L1_TAP_PENDING,
    DIGAMMA_L1_HELP,
};

struct digamma_l1_input {
    enum digamma_l1_phase phase;
    double pressed_at;
};

struct digamma_l3_input {
    uint16_t action;
};

/* Compat17 has neither Circle nor R3. Keep its L3 shoulder shortcut
 * latched so releasing Select first cannot change a held cartridge key. */
static inline void digamma_l3_filter(struct digamma_l3_input *l3, struct digamma_l1_input *select,
                                     int extra, uint16_t *held, uint16_t *pressed)
{
    int down = (*held & FB_DIGAMMA_L3) != 0;
    int edge = (*pressed & FB_DIGAMMA_L3) != 0;
    *held &= ~FB_DIGAMMA_L3;
    *pressed &= ~FB_DIGAMMA_L3;
    if (edge) {
        int shifted = extra && ((*held | *pressed) & DIGAMMA_SELECT);
        l3->action = shifted ? FB_DIGAMMA_L3 : FB_DIGAMMA_R2;
        if (shifted) select->phase = DIGAMMA_L1_WAIT_RELEASE;
        *pressed |= l3->action;
    }
    if (down) *held |= l3->action;
    else l3->action = 0;
}

/* The host sends Cross as A, Square as B, and Triangle and Circle in their own bits.
 * The cores read A, B, Triangle (SNES X, Genesis C) and L3 (SNES Y, Genesis Z). */

/* Standard: Cross A and Circle B; SNES adds Triangle X and Square Y; Genesis is Square A, Cross B, Circle C,
 * Triangle Z. The L3 bit arrives clear (L3 is fast forward) and stands for SNES Y / Genesis Z here. */
static inline uint16_t digamma_standard(uint16_t buttons, enum digamma_system system)
{
    const uint16_t cross = buttons & DIGAMMA_A, square = buttons & DIGAMMA_B;
    const uint16_t triangle = buttons & FB_DIGAMMA_TRIANGLE, circle = buttons & FB_DIGAMMA_CIRCLE;
    uint16_t mapped = buttons & ~(DIGAMMA_A | DIGAMMA_B | FB_DIGAMMA_TRIANGLE | FB_DIGAMMA_CIRCLE);
    if (system == DIGAMMA_GENESIS) {
        if (square) mapped |= DIGAMMA_A;
        if (cross) mapped |= DIGAMMA_B;
        if (circle) mapped |= FB_DIGAMMA_TRIANGLE;
        if (triangle) mapped |= FB_DIGAMMA_L3;
        return mapped;
    }
    if (cross) mapped |= DIGAMMA_A;
    if (circle) mapped |= DIGAMMA_B;
    if (system == DIGAMMA_SNES) {
        if (triangle) mapped |= FB_DIGAMMA_TRIANGLE;
        if (square) mapped |= FB_DIGAMMA_L3;
    }
    return mapped;
}

/* X/O swapped: Cross and Circle trade places before Standard (Cross arrives in the A bit). */
static inline uint16_t digamma_swap_cross_circle(uint16_t buttons)
{
    uint16_t mapped = buttons & ~(DIGAMMA_A | FB_DIGAMMA_CIRCLE);
    if (buttons & DIGAMMA_A) mapped |= FB_DIGAMMA_CIRCLE;
    if (buttons & FB_DIGAMMA_CIRCLE) mapped |= DIGAMMA_A;
    return mapped;
}

/* Square/Triangle: Square A, Triangle B, Cross for SNES X and Genesis C, Circle for SNES Y and Genesis Z. */
static inline uint16_t digamma_square_triangle(uint16_t buttons)
{
    uint16_t mapped = buttons & ~(DIGAMMA_A | DIGAMMA_B | FB_DIGAMMA_TRIANGLE | FB_DIGAMMA_CIRCLE);
    if (buttons & DIGAMMA_B) mapped |= DIGAMMA_A;
    if (buttons & FB_DIGAMMA_TRIANGLE) mapped |= DIGAMMA_B;
    if (buttons & DIGAMMA_A) mapped |= FB_DIGAMMA_TRIANGLE;
    if (buttons & FB_DIGAMMA_CIRCLE) mapped |= FB_DIGAMMA_L3;
    return mapped;
}

/* Map the two physical buttons only after filtering the R1 mute shortcut.
 * R2 stays with GTA. On 0.2.9 Options frees R1 for cartridge R / Genesis Y. */
static inline uint16_t digamma_game_buttons(uint16_t keys, uint16_t pad, enum digamma_system system,
                                            unsigned profile, int options, int shifted_l3)
{
    if (options) {
        if ((keys & DIGAMMA_START) &&
            (system == DIGAMMA_GBA || system == DIGAMMA_SNES || system == DIGAMMA_GENESIS))
            keys = (keys & ~DIGAMMA_START) | FB_DIGAMMA_R2;
        if (pad & 0x0008u) keys |= DIGAMMA_START;
    } else if (shifted_l3 && (keys & FB_DIGAMMA_L3)) keys |= FB_DIGAMMA_R2;
    keys &= ~FB_DIGAMMA_L3;
    if (profile == 1) return digamma_square_triangle(keys);
    if (profile == 2) keys = digamma_swap_cross_circle(keys);
    return digamma_standard(keys, system);
}

static inline int digamma_help_visible(const struct digamma_l1_input *l1)
{
    return l1->phase == DIGAMMA_L1_HELP;
}

/* L1 is reserved until release resolves a tap or a long press. The emulator
 * receives Select/Mode once for a tap, even if no frame advances on this tick. */
static inline void digamma_l1_filter(struct digamma_l1_input *l1, double now,
                                    uint16_t *held, uint16_t *pressed)
{
    const int down = (*held & DIGAMMA_SELECT) != 0;
    const int edge = (*pressed & DIGAMMA_SELECT) != 0;
    *held &= ~DIGAMMA_SELECT;
    *pressed &= ~DIGAMMA_SELECT;

    switch (l1->phase) {
    case DIGAMMA_L1_WAIT_RELEASE:
        if (!down) l1->phase = DIGAMMA_L1_READY;
        break;
    case DIGAMMA_L1_READY:
        if (down) {
            l1->phase = DIGAMMA_L1_TAP_PENDING;
            l1->pressed_at = now;
        } else if (edge) {
            *pressed |= DIGAMMA_SELECT;
        }
        break;
    case DIGAMMA_L1_TAP_PENDING: {
        const double duration = now - l1->pressed_at;
        if (duration < 0) {
            l1->phase = down ? DIGAMMA_L1_WAIT_RELEASE : DIGAMMA_L1_READY;
        } else if (!down) {
            if (duration < DIGAMMA_HELP_HOLD_SECONDS) *pressed |= DIGAMMA_SELECT;
            l1->phase = DIGAMMA_L1_READY;
        } else if (duration >= DIGAMMA_HELP_HOLD_SECONDS) {
            l1->phase = DIGAMMA_L1_HELP;
        }
        break;
    }
    case DIGAMMA_L1_HELP:
        if (!down) l1->phase = DIGAMMA_L1_READY;
        break;
    }
}

#endif
