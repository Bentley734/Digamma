/* Select exactly one FruitBasket client before it registers the app.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "proto.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

int digamma_classic, digamma_hd;
int digamma_classic_main(void);
int digamma_hd_main(void);
int digamma_modern_main(void);

enum client { UPSTREAM, COMPAT17, COMPAT17_HD };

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
        /* The optional feature list follows the version, separated by
         * whitespace. Only the two explicit HD versions accept ten slots. */
        char *tag = line + strspn(line, " \t");
        tag[strcspn(tag, " \t\r\n")] = '\0';
        if (!*tag) continue;
        if (!strcmp(tag, "0.1-compat17-live-hd") || !strcmp(tag, "0.1-compat17-hd"))
            return COMPAT17_HD;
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
    digamma_hd = selected == COMPAT17_HD;
    if (digamma_hd) return digamma_hd_main();
    return digamma_classic ? digamma_classic_main() : digamma_modern_main();
}
