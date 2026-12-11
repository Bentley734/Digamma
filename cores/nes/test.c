#include "../../emulation.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const struct digamma_core digamma_nes_core;

int main(int argc, char **argv)
{
    assert(argc == 2);
    uint8_t demo[16 + 16384 + 8192];
    FILE *stream = fopen(argv[1], "rb");
    assert(stream);
    assert(fread(demo, 1, sizeof(demo), stream) == sizeof(demo));
    assert(fgetc(stream) == EOF);
    fclose(stream);

    const struct digamma_core *nes = &digamma_nes_core;
    assert(nes->load(demo, 8) == GB_CORE_LOAD_BAD_HEADER);
    assert(nes->load(demo, sizeof(demo) - 1) == GB_CORE_LOAD_ROM_SIZE);
    for (int run = 0; run < 2; ++run) {
        demo[9] = run;
        assert(nes->load(demo, sizeof(demo)) == GB_CORE_LOAD_OK);
        assert(run ? (nes->rate() > 49.0 && nes->rate() < 51.0) : (nes->rate() > 59.0 && nes->rate() < 61.0));
        assert(nes->battery().size == 0);
        for (int f = 0; f < 6; ++f)
            nes->frame(0);
        struct digamma_video video = nes->video();
        assert(video.rgba && video.width == 256 && video.height == 240 && video.pitch == 256 * 4);
        const size_t offset = 60 * video.pitch + 64 * 4;
        assert(video.rgba[offset + 3] == 255);
        uint8_t color[4];
        memcpy(color, video.rgba + offset, sizeof(color));
        for (int f = 0; f < 4; ++f)
            nes->frame(DIGAMMA_A);
        assert(memcmp(color, nes->video().rgba + offset, sizeof(color)) != 0);
        for (int f = 0; f < 4; ++f)
            nes->frame(0);
        assert(memcmp(color, nes->video().rgba + offset, sizeof(color)) == 0);
        nes->close();
        assert(!nes->video().rgba && !nes->battery().data);
    }
    puts("NES homebrew showed controller-driven video on NTSC and PAL, including after reopening");
    return 0;
}
