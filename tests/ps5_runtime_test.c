/* Exercise the actual SDK-generated picture table without starting the host. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app_gen.h"
#include "pictures.h"
#define APP_MUTABLE_PICS (APP_NPICS - 1)
#define DIGAMMA_REGISTRATION_TEST
static int g_reg;
static uint8_t *g_pdata[APP_NPICS];
#include "../ps5_runtime.c"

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
    return 0;
}
