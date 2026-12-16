/* Exercise the actual SDK-generated picture table without starting the host. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app_gen.h"
#include "pictures.h"
#define APP_MUTABLE_PICS (APP_NPICS - 1)
#define DIGAMMA_REGISTRATION_TEST
#define PH_CAP_PICS_SHOWN 0x10000
static int g_reg;
static uint8_t *g_pdata[APP_NPICS], g_presend[APP_NPICS];
static uint32_t g_caps, g_psentmask, acknowledged;
static uint32_t pics_shown_mask(void) { return acknowledged; }
#include "../ps5_runtime.c"

static void check_tile_retries(void)
{
    memset(g_presend, 2, sizeof g_presend);
    g_presend[2] = 3; /* First transmission still pending. */
    g_presend[5] = 1;
    g_psentmask = ~(1u << 3);
    acknowledged = ~(1u << 4);
    g_reg = 1;
    digamma_confirm_tiles();
    assert(g_presend[1] == 2); /* Older host. */
    g_reg = 0;
    g_caps = PH_CAP_PICS_SHOWN;
    digamma_confirm_tiles();
    assert(g_presend[1] == 2); /* Reconnecting. */
    g_reg = 1;
    digamma_confirm_tiles();
    assert(g_presend[0] == 2 && !g_presend[1] && g_presend[2] == 3);
    assert(g_presend[3] == 2 && g_presend[4] == 2 && !g_presend[5]);
    assert(!g_presend[APP_MUTABLE_PICS - 1] && g_presend[APP_NPICS - 1] == 2);
    puts("Only confirmed still retries retired. Live picture and launcher preserved.");
}

int main(void)
{
    const int last = APP_NPICS - 1;
    static uint8_t tile[65536];
    static const uint8_t icon[65536] = {3}, other[65536] = {1}, intro[65536] = {2};
    assert(APP_PICS[0].size == sizeof intro && APP_PICS[last].size == sizeof tile);
    memcpy(tile, APP_PICS[last].data, sizeof tile);
    struct app_pic original[APP_NPICS];
    memcpy(original, APP_PICS, sizeof original);
    digamma_startup_art(icon, intro);
    const uint8_t *selected = g_pdata[last];
    assert(selected && !memcmp(selected, icon, sizeof icon));
    assert(!memcmp(APP_PICS[0].data, intro, sizeof intro));
    g_reg = 1;
    digamma_startup_art(other, other);
    assert(g_reg);
    g_reg = 0; /* A reconnect must not permit a second selection. */
    digamma_startup_art(other, other);
    assert(g_pdata[last] == selected && !memcmp(selected, icon, sizeof icon));
    assert(!memcmp(APP_PICS[0].data, intro, sizeof intro));
    assert(!memcmp(APP_PICS, original, sizeof original));
    assert(!memcmp(APP_PICS[last].data, tile, sizeof tile));
    free(g_pdata[last]);
    puts("Startup icon and splash stayed fixed through registration and reconnect.");
    check_tile_retries();
    return 0;
}
