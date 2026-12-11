#include "emulation.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

extern const struct digamma_core digamma_gba_core;

static uint8_t rom[1024];
static uint8_t save[128 * 1024 + 16];

static void expect_color(const struct digamma_core *core, unsigned red, unsigned green, unsigned blue)
{
    struct digamma_video frame = core->video();
    assert(frame.rgba && frame.width == 240 && frame.height == 160 && frame.pitch == 960);
    const uint8_t *pixel = frame.rgba + 100 * frame.pitch + 5 * 4;
    assert(pixel[0] == red && pixel[1] == green && pixel[2] == blue && pixel[3] == 255);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *input = fopen(argv[1], "rb");
    assert(input);
    size_t size = fread(rom, 1, sizeof rom, input);
    assert(size == sizeof rom && fgetc(input) == EOF && !ferror(input));
    fclose(input);

    const struct digamma_core *core = &digamma_gba_core;
    assert(core->load(rom, 0x70) == GB_CORE_LOAD_ROM_SIZE);
    assert(core->load(rom + 1, sizeof rom - 1) == GB_CORE_LOAD_BAD_HEADER);
    assert(!core->video().rgba && !core->battery().data);
    assert(core->load(rom, sizeof rom) == GB_CORE_LOAD_OK);
    assert(core->rate() > 59.7 && core->rate() < 59.8);
    struct digamma_battery battery = core->battery();
    assert(battery.data && battery.size == sizeof save && battery.data[0] == 0xff);

    core->frame(0);
    core->frame(0);
    expect_color(core, 255, 0, 0);
    core->frame(DIGAMMA_R);
    expect_color(core, 0, 255, 0);
    core->frame(DIGAMMA_L | DIGAMMA_A);
    expect_color(core, 255, 255, 255);
    assert(battery.data[0] == 0x3a);
    memcpy(save, battery.data, battery.size);
    core->close();
    assert(!core->video().rgba && !core->battery().data);

    assert(core->load(rom, sizeof rom) == GB_CORE_LOAD_OK);
    battery = core->battery();
    assert(battery.data[0] == 0xff);
    memcpy(battery.data, save, battery.size);
    core->frame(0);
    core->frame(0);
    expect_color(core, 0, 0, 255);
    core->close();

    puts("mGBA GBA cartridge, video, shoulder input and SRAM restore passed");
}
