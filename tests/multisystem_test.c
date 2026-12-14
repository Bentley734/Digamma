#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "emulation.h"
#include "frame.h"
#include "rom_library.h"

static size_t audio_frames;

static void capture_audio(const int16_t *samples, size_t frames, unsigned rate, unsigned channels)
{
    assert(samples && frames && rate >= 8000 && rate <= 192000);
    assert(channels == 1 || channels == 2);
    audio_frames += frames;
}

#ifdef _WIN32
static void check_snapshot(enum digamma_system system, const char *rom, const char *battery)
{
    size_t size = digamma_state_size();
    assert(size > 1);
    void *state = malloc(size);
    assert(state && digamma_state_write(NULL, size) < 0);
    assert(digamma_state_write(state, size - 1) < 0);
    assert(digamma_state_write(state, size) == 0);
    assert(digamma_state_read(NULL, size) < 0);
    assert(digamma_state_read(state, size + 1) < 0);

    /* Replay the next frame after destroying and recreating the machine. */
    digamma_frame(0);
    struct digamma_video expected = digamma_pixels();
    size_t bytes = expected.height * expected.pitch;
    uint8_t *pixels = malloc(bytes);
    assert(pixels && expected.rgba && bytes);
    memcpy(pixels, expected.rgba, bytes);
    assert(!digamma_save());
    digamma_close();
    assert(digamma_state_size() == 0 && digamma_state_read(state, size) < 0);
    assert(digamma_load(system, rom, battery) == GB_CORE_LOAD_OK);
    assert(digamma_state_size() == size && !digamma_state_read(state, size));
    audio_frames = 0;
    digamma_frame(0);
    struct digamma_video actual = digamma_pixels();
    assert(audio_frames && actual.rgba && actual.width == expected.width &&
           actual.height == expected.height && actual.pitch == expected.pitch);
    assert(!memcmp(actual.rgba, pixels, bytes));
    free(pixels);

    /* Restore over newer, dirty cartridge RAM. The original demos write
       these markers when their action button is pressed. */
    for (unsigned j = 0; j < 4; ++j) digamma_frame(system == DIGAMMA_SNES ? DIGAMMA_B : DIGAMMA_A);
    assert(!digamma_state_read(state, size));
    assert(!digamma_save());
    free(state);
    static const unsigned markers[] = {
        [DIGAMMA_GB] = 0x6d, [DIGAMMA_GBA] = 0x3a,
        [DIGAMMA_SNES] = 0x5a, [DIGAMMA_GENESIS] = 0xa5,
    };
    if (markers[system] && strcmp(strrchr(rom, '.'), ".gbc")) {
        FILE *save = fopen(battery, "rb");
        assert(save && !fseek(save, system == DIGAMMA_GENESIS ? 1 : 0, SEEK_SET));
        assert(fgetc(save) == (int)markers[system]);
        fclose(save);
    }
}
#endif

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    const char *saves = argc == 3 ? argv[2] : argv[1];
    static const struct {
        const char *name;
        enum digamma_system system;
    } cartridges[] = {
        {"GB/Digamma-GB-demo.gb", DIGAMMA_GB},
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
    digamma_set_audio_sink(capture_audio);
    for (size_t i = 0; i < sizeof cartridges / sizeof cartridges[0]; ++i) {
        enum digamma_system system = cartridges[i].system;
        assert(digamma_rom_system(cartridges[i].name) == system);
        assert(!digamma_rom_path(rom, argv[1], cartridges[i].name, ""));
        assert(!digamma_rom_path(battery, saves, digamma_rom_basename(cartridges[i].name), ".sav"));
        assert(digamma_load(system, rom, battery) == GB_CORE_LOAD_OK);
        assert(digamma_frame_seconds() > 0.015 && digamma_frame_seconds() < 0.021);
        audio_frames = 0;
        for (unsigned j = 0; j < 12; ++j) digamma_frame(0);
        struct digamma_video video = digamma_pixels();
        assert(video.rgba && video.width && video.height && video.pitch >= video.width * 4);
        assert(!digamma_encode_video(video, system, encoded));
        for (size_t block = 0; block < sizeof encoded; block += 16)
            assert((encoded[block] & 0x7f) == 0x40);
#ifdef _WIN32
        check_snapshot(system, rom, battery);
#endif
        const uint16_t button = system == DIGAMMA_SNES ? DIGAMMA_B : DIGAMMA_A;
        for (unsigned j = 0; j < 12; ++j) digamma_frame(button);
        assert(audio_frames > 0);
        assert(!digamma_save());
        printf("Loaded, rendered, sent audio and changed cartridges: %s\n", cartridges[i].name);
    }
    digamma_close();
    assert(!digamma_pixels().rgba);
}
