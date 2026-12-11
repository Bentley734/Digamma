#include "../../emulation.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

extern const struct digamma_core digamma_genesis_core;

int main(int argc, char **argv)
{
    assert(argc == 2);
    uint8_t demo[0x8000];
    FILE *stream = fopen(argv[1], "rb");
    assert(stream);
    assert(fread(demo, 1, sizeof(demo), stream) == sizeof(demo));
    assert(fgetc(stream) == EOF);
    fclose(stream);

    const struct digamma_core *md = &digamma_genesis_core;
    assert(md->load(demo, 128) == GB_CORE_LOAD_BAD_HEADER);
    uint8_t original_header = demo[0x100];
    demo[0x100] = 'X';
    assert(md->load(demo, sizeof(demo)) == GB_CORE_LOAD_BAD_HEADER);
    demo[0x100] = original_header;
    for (int pal = 0; pal < 2; ++pal) {
        if (pal) memcpy(demo + 0x1f0, "E               ", 16);
        assert(md->load(demo, sizeof(demo)) == GB_CORE_LOAD_OK);
        assert(pal ? md->rate() == 50.0 : (md->rate() > 59.0 && md->rate() < 60.0));
        struct digamma_battery ram = md->battery();
        assert(ram.data && ram.size == 0x1000 && ram.data[1] == 0);
        for (unsigned i = 0; i < 3; ++i) md->frame(0);
        struct digamma_video image = md->video();
        assert(image.rgba && image.width == 320 && image.height == 224 && image.pitch >= 320 * 4);
        const size_t offset = 60 * image.pitch + 64 * 4;
        assert(image.rgba[offset + 2] > 200 && image.rgba[offset + 3] == 255);
        md->frame(DIGAMMA_A);
        assert(md->video().rgba[offset + 1] > 200 && md->video().rgba[offset + 2] == 0);
        assert(md->battery().data[1] == 0xa5);
        md->frame(0);
        assert(md->video().rgba[offset + 2] > 200);
        md->close();
        assert(!md->video().rgba && !md->battery().data);
    }
    puts("Genesis homebrew showed controller-driven video and SRAM on NTSC and PAL");
    return 0;
}
