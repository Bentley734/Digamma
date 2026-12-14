/* Run with the generated six-cartridge folder and an empty scratch folder.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "ps5_states.h"
#include "emulation.h"
#include "rom_library.h"

#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check_damage(const char *root)
{
    /* Only one cartridge has a third slot at this point. */
    char path[DIGAMMA_PATH_CAP];
    snprintf(path, sizeof path, "%s/states", root);
    DIR *dir = opendir(path);
    assert(dir);
    const struct dirent *entry;
    while ((entry = readdir(dir)) && !strstr(entry->d_name, "-3.dgs")) {}
    assert(entry);
    snprintf(path, sizeof path, "%s/states/%s", root, entry->d_name);
    closedir(dir);
    FILE *file = fopen(path, "r+b");
    assert(file && !fseek(file, -1, SEEK_END));
    int byte = fgetc(file);
    assert(byte != EOF && !fseek(file, -1, SEEK_END) && fputc(byte ^ 1, file) != EOF && !fclose(file));
    assert(ps5_state_load(3) && *ps5_state_error());
    file = fopen(path, "wb");
    assert(file && fputc(42, file) == 42 && !fclose(file));
    assert(!ps5_state_exists(3) && ps5_state_load(3));
}

static void check_cartridge(const char *roms, const char *root, const char *key, int first)
{
    char rom[DIGAMMA_PATH_CAP], battery[DIGAMMA_PATH_CAP], recent[DIGAMMA_ROM_KEY_MAX + 1];
    enum digamma_system system = digamma_rom_system(key);
    assert(!digamma_rom_path(rom, roms, key, ""));
    assert(!digamma_rom_path(battery, root, digamma_rom_basename(key), ".sav"));
    assert(!digamma_load(system, rom, battery));
    assert(ps5_state_open(root, "../wrong.gb", rom));
    assert(ps5_state_open(root, "GB/sub/dir.gb", rom));
    assert(ps5_state_open(root, "C:wrong.gb", rom));
    assert(!ps5_state_available() && ps5_state_save(0));
    assert(!ps5_state_open(root, key, rom) && ps5_state_available());
    assert(!ps5_state_exists(0) && !ps5_state_exists(1) && ps5_state_load(1));
    assert(ps5_state_save(-1) && ps5_state_save(4) && ps5_state_load(4));
    for (unsigned i = 0; i < 30; ++i) digamma_frame(0);
    assert(!ps5_state_save(1) && !ps5_state_save(3));
    if (first) check_damage(root);
    /* Advance the battery after the first snapshot, then rewind. */
    uint16_t action = system == DIGAMMA_SNES ? DIGAMMA_B : DIGAMMA_A;
    for (unsigned i = 0; i < 12; ++i) digamma_frame(action);
    assert(!ps5_state_save(2) && !ps5_state_save(0));
    assert(!ps5_state_load(1) && !ps5_state_load(2));
    static const unsigned markers[] = {
        [DIGAMMA_GB] = 0x6d, [DIGAMMA_GBA] = 0x3a,
        [DIGAMMA_SNES] = 0x5a, [DIGAMMA_GENESIS] = 0xa5,
    };
    if (markers[system] && digamma_rom_section(key) != DIGAMMA_SECTION_GBC) {
        FILE *save = fopen(battery, "rb");
        assert(save && !fseek(save, system == DIGAMMA_GENESIS ? 1 : 0, SEEK_SET));
        assert(fgetc(save) == (int)markers[system]);
        fclose(save);
    }
    static uint8_t rgba[PS5_STATE_WIDTH * PS5_STATE_HEIGHT * 4], loaded[sizeof rgba];
    char date[17];
    assert(!ps5_state_preview(0, rgba, date, sizeof date));
    assert(strlen(date) == 16 && date[4] == '-' && date[10] == ' ' && date[13] == ':');
    assert(!ps5_state_preview(0, NULL, date, sizeof date));
    assert(ps5_state_preview(0, NULL, date, sizeof date - 1));
    for (size_t i = 3; i < sizeof rgba; i += 4) assert(rgba[i] == 255);
    assert(!ps5_state_load(0));
    digamma_frame(0);
    struct digamma_video v = digamma_pixels();
    size_t bytes = v.height * v.pitch;
    uint8_t *expected = malloc(bytes);
    assert(v.rgba && expected && bytes);
    memcpy(expected, v.rgba, bytes);
    ps5_state_close();
    digamma_close();
    assert(!ps5_state_available() && ps5_state_load(0));

    assert(ps5_state_recent(root, recent, 1) && !recent[0]);
    assert(!ps5_state_recent(root, recent, sizeof recent) && !strcmp(recent, key));
    assert(!digamma_load(system, rom, battery));
    assert(!ps5_state_open(root, recent, rom));
    assert(!ps5_state_load(0)); /* No warm-up frames. */
    digamma_frame(0);
    struct digamma_video actual = digamma_pixels();
    assert(actual.rgba && actual.height * actual.pitch == bytes);
    assert(!memcmp(expected, actual.rgba, bytes));
    free(expected);
    assert(!ps5_state_preview(0, loaded, NULL, 0) && !memcmp(loaded, rgba, sizeof rgba));
    assert(ps5_state_exists(1) && ps5_state_exists(2));
    assert(!ps5_state_save(1) && !ps5_state_load(1));
    ps5_state_close();
    digamma_close();
    printf("PS5 slots, preview and cold resume passed for %s\n", key);
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    const char *roms = argv[1], *root = argv[2];
    DIR *empty = opendir(root);
    assert(empty);
    const struct dirent *entry;
    while ((entry = readdir(empty)))
        assert(!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."));
    closedir(empty);
    static const char *const keys[] = {
        "GB/Digamma-GB-demo.gb", "GBC/Digamma-GBC-demo.gbc", "GBA/Digamma-GBA-demo.gba",
        "NES/Digamma-NES-demo.nes", "SNES/Digamma-SNES-demo.sfc", "Genesis/Digamma-Genesis-demo.md"
    };
    char key[DIGAMMA_ROM_KEY_MAX + 1], path[DIGAMMA_PATH_CAP];
    assert(ps5_state_recent(root, key, sizeof key) && !key[0]);
    for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i)
        check_cartridge(roms, root, keys[i], !i);
    /* Same filename, different ROM bytes. */
    assert(!digamma_rom_path(path, roms, keys[1], ""));
    assert(!digamma_load(DIGAMMA_GB, path, NULL));
    assert(!ps5_state_open(root, keys[0], path));
    assert(!ps5_state_exists(0) && !ps5_state_exists(1) && ps5_state_load(0));
    ps5_state_close();
    digamma_close();
    snprintf(path, sizeof path, "%s/states/recent.bin", root);
    FILE *file = fopen(path, "ab");
    assert(file && fputc(1, file) == 1 && !fclose(file));
    assert(ps5_state_recent(root, key, sizeof key) && !key[0]);
    puts("Damaged state, truncated slot, replaced ROM and invalid recent index rejected.");
    return 0;
}
