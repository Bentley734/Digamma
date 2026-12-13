#pragma once
#include <stdint.h>

enum {
    FB_DIGAMMA_TRIANGLE = 1u << 8,
    FB_DIGAMMA_L2 = 1u << 9,
    FB_DIGAMMA_R2 = 1u << 10,
    FB_DIGAMMA_L3 = 1u << 11,
    FB_DIGAMMA_CIRCLE = 1u << 12,
};

// Translate the SDK's DualSense mask to the button order used by the cores.
static inline uint16_t digamma_from_phone_pad(uint16_t pad)
{
    return (uint16_t)(((!!(pad & 0x0020u)) << 0) |
                     ((!!(pad & 0x0080u)) << 1) |
                     ((!!(pad & 0x0010u)) << 2) |
                     ((!!(pad & 0x0040u)) << 3) |
                     ((!!(pad & 0x4000u)) << 4) |
                     ((!!(pad & 0x8000u)) << 5) |
                     ((!!(pad & 0x0400u)) << 6) |
                     ((!!(pad & 0x0808u)) << 7) |   /* Start: R1, or Options (FruitBasket 0.2.9 lets it through) */
                     (pad & 0x1000u ? FB_DIGAMMA_TRIANGLE : 0) |
                     (pad & 0x0100u ? FB_DIGAMMA_L2 : 0) |
                     (pad & 0x0200u ? FB_DIGAMMA_R2 : 0) |
                     (pad & 0x0002u ? FB_DIGAMMA_L3 : 0) |
                     (pad & 0x2000u ? FB_DIGAMMA_CIRCLE : 0));
}
