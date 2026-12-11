#include "../gb_core.h"

#include <assert.h>
#include <stdio.h>

static uint8_t decode_row(const uint8_t *pixels, unsigned y)
{
    const uint8_t *row = pixels + y * GB_CORE_WIDTH * 4;
    unsigned black = row[8 * 4], white = row[152 * 4];
    assert(white > black + 128);
    unsigned gray = 0;
    for (unsigned x = 24; x <= 136; x += 16) {
        unsigned value = row[x * 4];
        assert(value == black || value == white);
        gray = (gray << 1) | (value == white);
    }
    unsigned counter = gray;
    for (unsigned shift = gray >> 1; shift; shift >>= 1) counter ^= shift;
    return (uint8_t)counter;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    assert(gb_core_load(argv[1], NULL) == GB_CORE_LOAD_OK);
    for (int i = 0; i < 4; i++) gb_core_frame(0);
    uint8_t previous = decode_row(gb_core_pixels(), 72);
    for (int i = 0; i < 540; i++) {
        gb_core_frame(0);
        const uint8_t *pixels = gb_core_pixels();
        uint8_t next = decode_row(pixels, 72);
        assert(next == (uint8_t)(previous + 1));
        assert(decode_row(pixels, 16) == next && decode_row(pixels, 128) == next);
        previous = next;
    }
    gb_core_close();
    puts("Refresh cartridge: 540 successive frames with distinct and consistent counter values");
    return 0;
}
