#include "../gb_core.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t initial[GB_CORE_WIDTH * GB_CORE_HEIGHT * 4];
static uint8_t scrolled[GB_CORE_WIDTH * GB_CORE_HEIGHT * 4];
static size_t audio_frames, audio_batches;
static int positive_left, negative_left;

static void run(uint8_t keys)
{
    for (int i = 0; i < 4; ++i)
        gb_core_frame(keys);
}

static void write_fixture(const char *path, const void *data, size_t size)
{
    FILE *file = fopen(path, "wbx");
    assert(file && fwrite(data, 1, size, file) == size);
    assert(fclose(file) == 0);
}

static void fix_header_checksum(uint8_t *cart)
{
    cart[0x14d] = 0;
    for (unsigned i = 0x134; i < 0x14d; ++i)
        cart[0x14d] = (uint8_t)(cart[0x14d] - cart[i] - 1);
}

static void expect_left_tone(const int16_t *samples, size_t frames, unsigned rate, unsigned channels)
{
    assert(rate == 32768 && channels == 2 && frames > 0);
    audio_frames += frames;
    ++audio_batches;
    for (size_t i = 0; i < frames * 2; i += 2) {
        positive_left |= samples[i] > 100;
        negative_left |= samples[i] < -100;
        assert(samples[i + 1] == 0);
    }
}

static void check_audio(const char *scratch, uint8_t color_flag)
{
    static const uint8_t tone[] = {
        0xf3,                     /* di */
        0x3e, 0x80, 0xe0, 0x26,  /* Enable the APU. */
        0x3e, 0x70, 0xe0, 0x24,  /* Set the left output volume. */
        0x3e, 0x10, 0xe0, 0x25,  /* Route pulse channel 1 to the left output. */
        0x3e, 0x80, 0xe0, 0x11,  /* Set the pulse duty to 50%. */
        0x3e, 0xf0, 0xe0, 0x12,  /* Full volume, constant envelope. */
        0x3e, 0x00, 0xe0, 0x13,
        0x3e, 0x87, 0xe0, 0x14,  /* Trigger the pulse. */
        0x18, 0xfe,              /* jr -2 */
    };
    uint8_t cart[32768] = {0};
    memcpy(cart + 0x100, "\x00\xc3\x50\x01", 4);
    cart[0x143] = color_flag;
    memcpy(cart + 0x150, tone, sizeof tone);
    fix_header_checksum(cart);
    write_fixture(scratch, cart, sizeof cart);

    audio_frames = audio_batches = 0;
    positive_left = negative_left = 0;
    gb_core_set_audio(expect_left_tone);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_OK);
    run(0);
    assert(audio_frames >= 2192 && audio_frames <= 2196 && positive_left && negative_left);
    assert(audio_batches == 4);

    gb_core_set_audio(NULL);
    audio_frames = audio_batches = 0;
    run(0);
    assert(audio_frames == 0);
    gb_core_set_audio(expect_left_tone);
    gb_core_frame(0);
    assert(audio_frames >= 548 && audio_frames <= 549 && audio_batches == 1);
    gb_core_set_audio(NULL);
    gb_core_close();
    assert(remove(scratch) == 0);
}

static void check_cartridge_formats(const char *color_rom, const char *scratch)
{
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_ROM_OPEN);
    write_fixture(scratch, "PK\x03\x04", 4);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_ARCHIVE);
    assert(remove(scratch) == 0);

    uint8_t data[512 + 32768] = {0};
    FILE *source = fopen(color_rom, "rb");
    assert(source && fread(data + 512, 1, 32768, source) == 32768);
    fclose(source);
    write_fixture(scratch, data, sizeof data);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_OK);
    run(0);
    assert(gb_core_pixels());
    gb_core_close();
    assert(remove(scratch) == 0);

    uint8_t *cart = data + 512;
    cart[0x104] = 1;
    write_fixture(scratch, cart, 32768);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_BAD_HEADER);
    assert(remove(scratch) == 0);
    cart[0x104] = 0;
    cart[0x147] = 0xfe; /* HuC3 is unsupported by this core. */
    fix_header_checksum(cart);
    write_fixture(scratch, cart, 32768);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_UNSUPPORTED);
    assert(remove(scratch) == 0);

    cart[0x147] = 0x19; /* MBC5 */
    cart[0x148] = 7; /* 4 MiB */
    fix_header_checksum(cart);
    write_fixture(scratch, cart, 32768);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_ROM_SIZE);
    FILE *larger = fopen(scratch, "r+b");
    assert(larger && fseek(larger, 4L * 1024 * 1024 - 1, SEEK_SET) == 0);
    assert(fputc(0, larger) == 0 && fclose(larger) == 0);
    assert(gb_core_load(scratch, NULL) == GB_CORE_LOAD_OK);
    run(0);
    assert(gb_core_pixels());
    gb_core_close();
    assert(remove(scratch) == 0);
}

int main(int argc, char **argv)
{
    assert(argc == 5);
    const char *gb = argv[1], *gbc = argv[2], *save = argv[3], *invalid = argv[4];
    char scratch[1024];
    int n = snprintf(scratch, sizeof scratch, "%s.fixture", invalid);
    assert(n > 0 && (size_t)n < sizeof scratch);
    check_cartridge_formats(gbc, scratch);
    check_audio(scratch, 0x00);
    check_audio(scratch, 0x80);

    assert(!gb_core_pixels());
    assert(gb_core_load(invalid, NULL) == GB_CORE_LOAD_ROM_SIZE);
    assert(gb_core_load(gb, save) == 0);
    run(0);
    const uint8_t *pixels = gb_core_pixels();
    assert(pixels);
    memcpy(initial, pixels, sizeof initial);

    FILE *file = fopen(save, "rb");
    assert(!file);  /* A clean cartridge has no save file yet. */
    assert(gb_core_save() == 0);
    run(GB_CORE_A);
    assert(memcmp(initial, gb_core_pixels(), sizeof initial));
    memcpy(scrolled, gb_core_pixels(), sizeof scrolled);
    assert(gb_core_save() == 0);
    file = fopen(save, "rb");
    assert(file && fgetc(file) == 0x6D);
    fclose(file);
    run(GB_CORE_A);
    assert(gb_core_save() == 0);  /* Atomically replace the existing file. */

    gb_core_close();
    assert(!gb_core_pixels());
    assert(gb_core_load(gb, save) == 0);
    run(0);
    assert(memcmp(scrolled, gb_core_pixels(), sizeof scrolled) == 0);
    assert(gb_core_load(invalid, NULL) != 0);
    assert(gb_core_pixels());
    write_fixture(scratch, "X", 1);
    assert(gb_core_load(gb, scratch) == GB_CORE_LOAD_SAVE_FORMAT);
    assert(gb_core_pixels());
    assert(gb_core_load(gb, NULL) == GB_CORE_LOAD_OK);
    run(GB_CORE_A);
    assert(gb_core_save() == 0);
    file = fopen(scratch, "rb");
    assert(file && fgetc(file) == 'X' && fgetc(file) == EOF);
    fclose(file);
    assert(remove(scratch) == 0);
    assert(gb_core_load(gbc, NULL) == 0);
    run(0);
    pixels = gb_core_pixels();
    unsigned rgb = 0;
    for (unsigned i = 0; i < sizeof initial; i += 4) {
        if (pixels[i] != pixels[i + 1] || pixels[i + 1] != pixels[i + 2])
            ++rgb;
        assert(pixels[i + 3] == 255);
    }
    assert(rgb > 100);
    memcpy(initial, pixels, sizeof initial);
    run(GB_CORE_B);
    assert(memcmp(initial, gb_core_pixels(), sizeof initial));
    gb_core_close();
    puts("GB and GBC frames, stereo PCM, input, copier headers, MBC5 banks, load errors and battery-save safety passed.");
    return 0;
}
