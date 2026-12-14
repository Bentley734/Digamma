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
    int pending;
    double pressed_at;
};

/* Resolve L3 after the app has checked L3 + R3. Give the other stick a
 * short window to join, and preserve a quick tap as one cartridge edge.
 * Latch the selected action until release, even if Select comes up first. */
static inline void digamma_l3_filter(struct digamma_l3_input *l3, struct digamma_l1_input *select,
                                    double now, int direct, int extra, uint16_t *held, uint16_t *pressed)
{
    int down = (*held & FB_DIGAMMA_L3) != 0;
    int edge = (*pressed & FB_DIGAMMA_L3) != 0;
    *held &= ~FB_DIGAMMA_L3;
    *pressed &= ~FB_DIGAMMA_L3;
    if (edge) {
        int shifted = extra && ((*held | *pressed) & DIGAMMA_SELECT);
        l3->action = shifted ? FB_DIGAMMA_L3 : direct ? DIGAMMA_START : FB_DIGAMMA_R2;
        l3->pending = 1;
        l3->pressed_at = now;
        if (shifted) select->phase = DIGAMMA_L1_WAIT_RELEASE;
    }
    if (!l3->action) return;
    if (l3->pending) {
        if (down && now - l3->pressed_at < .09 && now >= l3->pressed_at) return;
        *pressed |= l3->action;
        l3->pending = 0;
    }
    if (down) *held |= l3->action;
    else l3->action = 0;
}

/* The host sends Cross as A, Square as B, and Triangle in its own bit.
 * Rotate those three inputs so SNES X and Genesis C stay reachable on Cross. */
static inline uint16_t digamma_square_triangle(uint16_t buttons)
{
    uint16_t mapped = buttons & ~(DIGAMMA_A | DIGAMMA_B | FB_DIGAMMA_TRIANGLE);
    if (buttons & DIGAMMA_B) mapped |= DIGAMMA_A;
    if (buttons & FB_DIGAMMA_TRIANGLE) mapped |= DIGAMMA_B;
    if (buttons & DIGAMMA_A) mapped |= FB_DIGAMMA_TRIANGLE;
    return mapped;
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
