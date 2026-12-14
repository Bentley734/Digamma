/* Test entry point for test_quiet_pad.py. Never linked into the player.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "quiet_pad.h"

__declspec(dllexport) void digamma_test_quiet(int route, int buttons_held)
{
    quiet_pad(route,buttons_held);
}
