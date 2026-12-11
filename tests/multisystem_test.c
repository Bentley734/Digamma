#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "emulation.h"
#include "frame.h"
#include "rom_library.h"

int main(int argc, char **argv)
{
    assert(argc == 2);
    static const struct {
        const char *name;
        enum digamma_system system;
    } cartridges[] = {
        {"GBC/Digamma-GBC-demo.gbc", DIGAMMA_GB},
        {"GBA/Digamma-GBA-demo.gba", DIGAMMA_GBA},
        {"NES/Digamma-NES-demo.nes", DIGAMMA_NES},
        {"SNES/Digamma-SNES-demo.sfc", DIGAMMA_SNES},
        {"Genesis/Digamma-Genesis-demo.md", DIGAMMA_GENESIS},
        {"GBC/Digamma-GBC-demo.gbc", DIGAMMA_GB},
    };
    struct digamma_rom_library library;
    assert(!digamma_rom_scan(&library, argv[1]) && library.count == 6);
    assert(digamma_rom_system("music.GBA") == DIGAMMA_GBA);
    assert(digamma_rom_system("music.zip") == DIGAMMA_UNKNOWN);
    static uint8_t encoded[DIGAMMA_FRAME_BYTES];
    char rom[DIGAMMA_PATH_CAP], battery[DIGAMMA_PATH_CAP];
    assert(digamma_rom_path(rom, argv[1], "../cart.gb", ""));
    assert(digamma_rom_path(rom, argv[1], "NES/cart.gba", ""));
    assert(digamma_rom_path(rom, argv[1], "NES/sub/cart.nes", ""));
    for (size_t i = 0; i < sizeof cartridges / sizeof cartridges[0]; ++i) {
        enum digamma_system system = cartridges[i].system;
        assert(digamma_rom_system(cartridges[i].name) == system);
        assert(!digamma_rom_path(rom, argv[1], cartridges[i].name, ""));
        assert(!digamma_rom_path(battery, argv[1], digamma_rom_basename(cartridges[i].name), ".sav"));
        assert(digamma_load(system, rom, battery) == GB_CORE_LOAD_OK);
        assert(digamma_frame_seconds() > 0.015 && digamma_frame_seconds() < 0.021);
        for (unsigned j = 0; j < 12; ++j) digamma_frame(0);
        struct digamma_video video = digamma_pixels();
        assert(video.rgba && video.width && video.height && video.pitch >= video.width * 4);
        assert(!digamma_encode_video(video, system, encoded));
        for (size_t block = 0; block < sizeof encoded; block += 16)
            assert((encoded[block] & 0x7f) == 0x40);
        const uint16_t button = system == DIGAMMA_SNES ? DIGAMMA_B : DIGAMMA_A;
        for (unsigned j = 0; j < 12; ++j) digamma_frame(button);
        assert(!digamma_save());
        printf("Loaded, rendered and changed cartridges through the app: %s\n", cartridges[i].name);
    }
    digamma_close();
    assert(!digamma_pixels().rgba);
}
