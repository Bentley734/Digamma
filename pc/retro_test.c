/* Exercise installed cores with Digamma's generated cartridges. SPDX-License-Identifier: GPL-3.0-or-later */
#include "retro.h"
#include "states.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

static size_t audio;

static void capture(const int16_t *samples, size_t frames, unsigned rate, unsigned channels)
{
    assert(samples && frames && rate >= 8000 && rate <= 192000 && channels == 2);
    audio += frames;
}

static uint32_t frame(unsigned count, uint16_t keys)
{
    while (count--) pc_retro_frame(keys);
    struct digamma_video v = pc_retro_pixels();
    assert(v.rgba && v.width && v.height && v.pitch >= v.width * 4);
    uint32_t hash = 0;
    for (unsigned y = 0; y < v.height; ++y)
        for (unsigned x = 0; x < v.width; ++x) {
            const uint8_t *p = v.rgba + y * v.pitch + x * 4;
            assert(p[3] == 255);
            hash = (hash * 16777619u) ^ (p[0] << 16 | p[1] << 8 | p[2]);
        }
    return hash;
}

/* Make the SNES demo retain its red backdrop after B is released. Its cold
 * boot always starts blue, even with a save file. This distinguishes an actual
 * resumed session from a cartridge that simply restarted during suspension. */
static void latched_demo(char *path, const char *scratch)
{
    uint8_t rom[32768];
    FILE *source = fopen(path, "rb");
    assert(source && fread(rom, 1, sizeof rom, source) == sizeof rom);
    fclose(source);
    assert(rom[38] == 0xf0 && rom[39] == 0x13);
    rom[39] += 11; /* BEQ skips the blue branch in cores/snes/tests/snes_test.c. */
    unsigned checksum = rom[0x7fde] + (rom[0x7fdf] << 8) + 11;
    rom[0x7fdc] = ~checksum;
    rom[0x7fdd] = ~checksum >> 8;
    rom[0x7fde] = checksum;
    rom[0x7fdf] = checksum >> 8;
    snprintf(path, DIGAMMA_PATH_CAP, "%s/Digamma-SNES-demo.sfc", scratch);
    FILE *target = fopen(path, "wbx");
    assert(target && fwrite(rom, 1, sizeof rom, target) == sizeof rom);
    fclose(target);
}

static void check_preview(int slot, uint8_t *rgba)
{
    char date[17];
    assert(pc_state_exists(slot));
    assert(!pc_state_preview(slot, rgba, date, sizeof date));
    assert(strlen(date) == 16 && date[4] == '-' && date[10] == ' ' && date[13] == ':');
    for (int p = 0; p < PC_STATE_WIDTH * PC_STATE_HEIGHT; ++p) assert(rgba[p * 4 + 3] == 255);
}

/* Only the throwaway slot in the isolated test directory is corrupted. */
static void check_damage(const char *root)
{
    char path[DIGAMMA_PATH_CAP];
    assert(!pc_state_save(3));
    snprintf(path, sizeof path, "%s/states/*-3.dgs", root);
    WIN32_FIND_DATAA entry;
    HANDLE search = FindFirstFileA(path, &entry);
    assert(search != INVALID_HANDLE_VALUE);
    FindClose(search);
    snprintf(path, sizeof path, "%s/states/%s", root, entry.cFileName);
    HANDLE lock = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(lock != INVALID_HANDLE_VALUE && pc_state_save(3));
    CloseHandle(lock);
    assert(!pc_state_load(3)); /* Failed replacement kept the previous slot. */
    FILE *file = fopen(path, "r+b");
    assert(file && !fseek(file, -1, SEEK_END));
    int byte = fgetc(file);
    assert(byte != EOF && !fseek(file, -1, SEEK_END) && fputc(byte ^ 1, file) != EOF);
    assert(!fclose(file) && pc_state_load(3) && *pc_state_error());
    file = fopen(path, "wb");
    assert(file && fputc(42, file) == 42 && !fclose(file));
    assert(!pc_state_exists(3) && pc_state_load(3));
}

/* Exercise the on-disk format even when no optional DLLs are installed. */
static void check_storage(const char *root, const char *roms, const char *key, const char *other)
{
    char path[DIGAMMA_PATH_CAP], recent[DIGAMMA_ROM_KEY_MAX + 1];
    int backend;
    snprintf(path, sizeof path, "%s/%s", roms, key);
    assert(!digamma_load(DIGAMMA_GB, path, NULL));
    assert(pc_state_open(root, "../game.gb", path, 0));
    assert(pc_state_open(root, "GB/..\\game.gb", path, 0));
    assert(pc_state_open(root, "C:game.gb", path, 0));
    assert(!pc_state_open(root, key, path, 0));
    assert(!pc_state_exists(0) && !pc_state_exists(1));
    assert(pc_state_save(-1) && pc_state_save(4) && pc_state_load(1));
    for (int i = 0; i < 30; ++i) digamma_frame(0);
    assert(!pc_state_save(1) && !pc_state_save(0));
    check_damage(root);
    pc_state_close();
    digamma_close();
    assert(!pc_state_recent(root, recent, sizeof recent, &backend));
    assert(!backend && !strcmp(recent, key));
    assert(!digamma_load(DIGAMMA_GB, path, NULL));
    assert(!pc_state_open(root, recent, path, backend));
    assert(!pc_state_load(0) && !pc_state_load(1));
    pc_state_close();
    digamma_close();

    /* Simulate a different cartridge replacing the original at the same key. */
    snprintf(path, sizeof path, "%s/%s", roms, other);
    assert(!digamma_load(DIGAMMA_GB, path, NULL));
    assert(!pc_state_open(root, key, path, 0));
    assert(!pc_state_exists(0) && !pc_state_exists(1) && pc_state_load(0));
    pc_state_close();
    digamma_close();
    snprintf(path, sizeof path, "%s/states/recent.bin", root);
    FILE *file = fopen(path, "ab");
    assert(file && fputc(1, file) == 1 && !fclose(file));
    assert(pc_state_recent(root, recent, sizeof recent, &backend) && !*recent);
    puts("State integrity, replacement, identity and native cold resume verified.");
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    setbuf(stdout, NULL);
    static const char *roms[DIGAMMA_SECTION_COUNT] = {
        "GB/Digamma-GB-demo.gb", "GBC/Digamma-GBC-demo.gbc", "GBA/Digamma-GBA-demo.gba",
        "NES/Digamma-NES-demo.nes", "SNES/Digamma-SNES-demo.sfc", "Genesis/Digamma-Genesis-demo.md",
    };
    static const int markers[DIGAMMA_SECTION_COUNT] = {0x6d, 0, 0x3a, 0, 0x5a, 0xa5};
    char empty[DIGAMMA_PATH_CAP];
    snprintf(empty, sizeof empty, "%s/system", argv[1]);
    assert(pc_retro_load(empty, roms[0], NULL, DIGAMMA_SECTION_GB) < 0);
    assert(!pc_retro_pixels().rgba && !pc_retro_save());
    check_storage(argv[1], argv[2], roms[DIGAMMA_SECTION_GB], roms[DIGAMMA_SECTION_GBC]);
    int failures = 0;
    for (unsigned i = 0; i < DIGAMMA_SECTION_COUNT; ++i) {
        char path[DIGAMMA_PATH_CAP], save[DIGAMMA_PATH_CAP];
        snprintf(path, sizeof path, "%s/%s", argv[2], roms[i]);
        if (i == DIGAMMA_SECTION_SNES) latched_demo(path, argv[1]);
        const char *name = i == DIGAMMA_SECTION_SNES ? "Digamma-SNES-demo" : strchr(roms[i], '/') + 1;
        snprintf(save, sizeof save, "%s/saves/%s.srm", argv[1], name);
        assert(!fopen(save, "rb")); /* Tests require an isolated data directory. */
        printf("%s / %s: ", pc_retro_name(i), roms[i]);
        int status = pc_retro_load(argv[1], path, save, i);
        if (status < 0) {
            puts("SKIP (DLL absent)");
            continue;
        }
        if (status > 0) {
            puts(pc_retro_error());
            ++failures;
            continue;
        }
        assert(pc_retro_frame_seconds() > 0.015 && pc_retro_frame_seconds() < 0.021);
        assert(!pc_state_open(argv[1], roms[i], path, 1) && pc_state_available());
        assert(!pc_state_exists(0) && !pc_state_exists(1));
        pc_retro_set_audio(capture);
        audio = 0;
        uint32_t first = frame(220, 0);
        struct digamma_video v = pc_retro_pixels();
        printf("%ux%u @ %.2f fps, %zu audio frames, ", v.width, v.height, 1.0 / pc_retro_frame_seconds(), audio);
        assert(audio > 0);
        uint8_t preview[PC_STATE_WIDTH * PC_STATE_HEIGHT * 4], later[sizeof preview];
        assert(!pc_state_save(1));
        check_preview(1, preview);
        size_t before = audio;
        pc_retro_set_audio(NULL);
        uint32_t next = frame(10, i == DIGAMMA_SECTION_SNES ? DIGAMMA_B : DIGAMMA_A);
        assert(audio == before);
        assert(first != next);
        assert(!pc_state_save(2) && !pc_state_save(0));
        check_preview(0, later);
        assert(memcmp(preview, later, sizeof preview));
        check_preview(2, preview);
        assert(!memcmp(preview, later, sizeof preview));
        assert(!pc_retro_suspend());
        if (markers[i]) {
            FILE *file = fopen(save, "rb");
            assert(file);
            if (i == DIGAMMA_SECTION_GENESIS) fgetc(file);
            assert(fgetc(file) == markers[i]);
            fclose(file);
            printf("save verified, ");
        }
        if (i == DIGAMMA_SECTION_SNES) {
            assert(frame(10, 0) == next);
            assert(!pc_retro_suspend());
            assert(frame(10, 0) == next);
        }
        assert(!pc_state_load(1));
        /* GB and GBA continuously read the battery marker. Rewinding the
         * running game must keep the newer in-game save in those cores. */
        int battery = i == DIGAMMA_SECTION_GB || i == DIGAMMA_SECTION_GBA;
        assert(frame(10, 0) == (battery ? next : first));
        assert(!pc_state_load(2) && !pc_retro_save());
        pc_state_close();
        pc_retro_close();
        assert(!pc_state_available() && !pc_retro_pixels().rgba);
        if (markers[i]) {
            assert(!pc_retro_load(argv[1], path, save, i));
            if (i == DIGAMMA_SECTION_GB || i == DIGAMMA_SECTION_GBA)
                assert(frame(220, 0) == next); /* SRAM changes the image after reload. */
            if (i == DIGAMMA_SECTION_SNES) assert(frame(10, 0) == first);
            pc_retro_close();
        }
        char recent[DIGAMMA_ROM_KEY_MAX + 1];
        int backend = 0;
        assert(pc_state_recent(argv[1], recent, 2, &backend));
        assert(!pc_state_recent(argv[1], recent, sizeof recent, &backend));
        assert(backend && !strcmp(recent, roms[i]));
        assert(!pc_retro_load(argv[1], path, save, i));
        assert(!pc_state_open(argv[1], recent, path, backend));
        assert(!pc_state_load(0)); /* No warmup frames from the player. */
        if (i == DIGAMMA_SECTION_GBC || i == DIGAMMA_SECTION_SNES || battery)
            assert(frame(10, 0) == next);
        else
            assert(frame(10, DIGAMMA_A) == next);
        printf("states verified, ");
        pc_state_close();
        pc_retro_close();
        if (i == DIGAMMA_SECTION_GB) {
            char invalid[DIGAMMA_PATH_CAP];
            snprintf(invalid, sizeof invalid, "%s/saves/invalid.srm", argv[1]);
            FILE *file = fopen(invalid, "wbx");
            assert(file && fputc(42, file) == 42 && !fclose(file));
            assert(pc_retro_load(argv[1], path, invalid, i) > 0);
            assert(*pc_retro_error() && !pc_retro_pixels().rgba && !pc_retro_save());
            file = fopen(invalid, "rb");
            assert(file && fgetc(file) == 42 && fgetc(file) == EOF && !fclose(file));
        }
        puts("OK");
    }
    return failures;
}
