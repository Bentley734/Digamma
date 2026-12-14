/* Select exactly one FruitBasket client before it registers the app.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "proto.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

int digamma_classic, digamma_hd, digamma_hd_wallpaper;
int digamma_classic_main(void);
int digamma_hd_main(void);
int digamma_hdw_main(void);
int digamma_modern_main(void);

enum client { UPSTREAM, COMPAT17, COMPAT17_HD, COMPAT17_HD_WALLPAPER };

static enum client select_client(void)
{
    static const char version[] = "0.1-compat17";
    /* phoned may be starting at the same time. Allow 200 ms for it to
     * publish its version, then use the upstream client by default. */
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (attempt) usleep(50000);
        FILE *file = fopen(FB_ROOT "/phoned/version", "r");
        if (!file) continue;
        char line[96];
        int ok = fgets(line, sizeof line, file) != NULL;
        fclose(file);
        if (!ok) continue;
        /* Keep old HD registrations at ten pictures. Only the explicit
         * feature token on Live HD opts into the additional menu image. */
        char *rest = NULL;
        const char *space = " \t\r\n";
        /* Ignore a trailing partial token if the feature list was truncated. */
        if (strlen(line) == sizeof line - 1 && !strchr(space, line[sizeof line - 2])) {
            char *end = line + sizeof line - 1;
            while (end > line && !strchr(space, end[-1])) --end;
            *end = 0;
        }
        char *tag = strtok_r(line, space, &rest);
        if (!tag) continue;
        if (!strcmp(tag, "0.1-compat17-live-hd")) {
            for (char *feature = strtok_r(NULL, space, &rest); feature; feature = strtok_r(NULL, space, &rest))
                if (!strcmp(feature, "digamma-wallpaper")) return COMPAT17_HD_WALLPAPER;
            return COMPAT17_HD;
        }
        if (!strcmp(tag, "0.1-compat17-hd")) return COMPAT17_HD;
        if (!strncmp(tag, version, sizeof version - 1) &&
            (!tag[sizeof version - 1] || tag[sizeof version - 1] == '-'))
            return COMPAT17;
        return UPSTREAM;
    }
    return UPSTREAM;
}

int main(void)
{
    enum client selected = select_client();
    digamma_classic = selected != UPSTREAM;
    digamma_hd_wallpaper = selected == COMPAT17_HD_WALLPAPER;
    digamma_hd = digamma_hd_wallpaper || selected == COMPAT17_HD;
    if (digamma_hd_wallpaper) return digamma_hdw_main();
    if (digamma_hd) return digamma_hd_main();
    return digamma_classic ? digamma_classic_main() : digamma_modern_main();
}
