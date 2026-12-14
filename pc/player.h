/* Digamma's Windows phone framebuffer. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
enum { PC_WIDTH = 864, PC_HEIGHT = 1536 };
enum { FRAME_PAD_LOCKED = 2 };

#ifdef DIGAMMA_PLAYER
#define PLAYER_API __declspec(dllexport)
#else
#define PLAYER_API __declspec(dllimport)
#endif

/* Call on one worker thread. On a positive result, *frame points to a new
 * top-down BGRX image valid until the next call. FRAME_PAD_LOCKED means the
 * cartridge owns the controller. Other frames release that lock. Zero means
 * no change while visible. Hiding the player always releases the lock.
 * A negative result requests closing the app. Pass visible=0 to suspend. */
PLAYER_API int digamma_update(int visible, const uint8_t **frame);
PLAYER_API void digamma_shutdown(void);
