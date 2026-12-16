/* Digamma for official FruitBasket. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DIGAMMA_REGISTRATION_TEST
#include <client.c>
#endif
#include "ps5_runtime.h"
#include <stdlib.h>
#include <string.h>

/* app_init runs once before registration. Keep the chosen tile and the
 * display still unchanged for this process, even during a reconnect. */
void digamma_startup_art(const uint8_t *icon, const uint8_t *splash)
{
    _Static_assert(PIC_DISPLAY == 0 && sizeof PIC0 == 65536, "Live picture slot changed");
    _Static_assert(APP_NPICS == APP_MUTABLE_PICS + 1, "Dedicated launcher required");
    static int initialized;
    if (initialized) return;
    initialized = 1;
    if (g_reg) return;
    memcpy(PIC0, splash, sizeof PIC0);

    /* The final slot is a static registration image. Preserve the built-in
     * Vice Pink tile if its override cannot be allocated. */
    const int last = APP_NPICS - 1;
    if (g_pdata[last] || APP_PICS[last].size != 65536) return;
    g_pdata[last] = malloc(APP_PICS[last].size);
    if (g_pdata[last]) memcpy(g_pdata[last], icon, APP_PICS[last].size);
}

/* FruitBasket 0.3.0 retries changed stills twice. Only retire a retry
 * when the host confirms this generation. Leave first sends, live video
 * and the launcher alone. Older hosts keep their normal retry schedule. */
void digamma_confirm_tiles(void)
{
#ifdef PH_CAP_PICS_SHOWN
    if (!g_reg || !(g_caps & PH_CAP_PICS_SHOWN)) return;
    uint32_t shown = pics_shown_mask() & g_psentmask;
    for (int i = 1; i < APP_MUTABLE_PICS; ++i)
        if ((shown & (1u << i)) && g_presend[i] && g_presend[i] < 3)
            g_presend[i] = 0;
#endif
}
