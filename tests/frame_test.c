/* Exercise the block cache against the uncached BC7 path and time both. */
#include <assert.h>
#include <stdio.h>
#include <time.h>

#include "../frame.c"

enum { FRAME_CHANNELS = GB_CORE_WIDTH * GB_CORE_HEIGHT * 4, RUNS = 80 };
static uint8_t pixels[FRAME_CHANNELS];
static uint8_t output[DIGAMMA_FRAME_BYTES], expected[DIGAMMA_FRAME_BYTES];
static volatile unsigned sink;

static void check_bc7_layout(void)
{
    /* The former bit-at-a-time encoder's outputs include both p-bits and
     * nonzero anchor indices on different endpoints. */
    static const uint8_t expected_blocks[2][16] = {
        {0xc0, 0x7f, 0x27, 0xb0, 0xfc, 0x67, 0x67, 0x67, 0x6b, 0x87, 0xa9, 0xcb, 0xed, 0x0f, 0x21, 0x43},
        {0xc0, 0x4d, 0xbf, 0x39, 0xb8, 0xf6, 0xd3, 0xb5, 0x5c, 0x34, 0x12, 0xf0, 0xde, 0xbc, 0x9a, 0x78},
    };
    for (unsigned i = 0; i < 2; i++) {
        const unsigned variant = i * 4 + 1;
        uint8_t block[16][4], encoded[16];
        for (unsigned pixel = 0; pixel < 16; pixel++) {
            const unsigned shade = (pixel + variant * 5) & 15;
            block[pixel][0] = (uint8_t)(255 - 13 * shade - variant);
            block[pixel][1] = (uint8_t)(10 * shade + variant);
            block[pixel][2] = (uint8_t)(255 - 5 * shade - variant);
            block[pixel][3] = (uint8_t)(100 + 7 * shade + variant);
        }
        bc7_block(block, encoded);
        assert(!memcmp(encoded, expected_blocks[i], sizeof encoded));
    }
}

static void reference_frame(const uint8_t *rgba, uint8_t *out)
{
    for (uint32_t by = 0; by < 64; by++) {
        for (uint32_t bx = 0; bx < 64; bx++) {
            uint8_t block[16][4];
            for (uint32_t y = 0; y < 4; y++) {
                uint32_t sy = (by * 4 + y) * GB_CORE_HEIGHT / 256;
                for (uint32_t x = 0; x < 4; x++) {
                    uint32_t sx = (bx * 4 + x) * GB_CORE_WIDTH / 256;
                    memcpy(block[y * 4 + x], rgba + (sy * GB_CORE_WIDTH + sx) * 4, 4);
                }
            }
            bc7_block(block, out + swz(bx, by) * 16);
        }
    }
}

static void fill_scrolled(unsigned phase)
{
    static const uint8_t color[8][4] = {
        { 14, 12, 19, 255 }, { 34, 49, 76, 255 }, { 79, 147, 197, 255 }, { 185, 227, 251, 255 },
        { 42, 27, 26, 255 }, { 126, 69, 38, 255 }, { 222, 139, 46, 255 }, { 255, 223, 181, 255 },
    };
    for (unsigned y = 0; y < GB_CORE_HEIGHT; y++) {
        for (unsigned x = 0; x < GB_CORE_WIDTH; x++) {
            unsigned sx = x + phase, sy = y + phase / 3;
            unsigned palette = (sx / 24 + sy / 16) % 2;
            unsigned tone = ((sx % 8) ^ (sy % 8)) / 2;
            memcpy(pixels + 4 * (y * GB_CORE_WIDTH + x), color[palette * 4 + tone], 4);
        }
    }
}

static void fill_distinct(unsigned phase)
{
    uint32_t state = UINT32_C(0x674d2435) + phase;
    for (unsigned i = 0; i < FRAME_CHANNELS; i += 4) {
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        pixels[i] = (uint8_t)(state >> 24);
        pixels[i + 1] = (uint8_t)(state >> 16);
        pixels[i + 2] = (uint8_t)(state >> 8);
        pixels[i + 3] = 255;
    }
}

static void compare(void)
{
    reference_frame(pixels, expected);
    memset(output, 0xee, sizeof output);
    digamma_encode_frame(pixels, output);
    assert(!memcmp(expected, output, sizeof output));
    for (unsigned i = 0; i < sizeof output; i += 16)
        assert((output[i] & 0x7f) == 0x40);
}

static void check_themes(void)
{
    static const uint8_t *const artwork[] = {theme_pocket_black, theme_atomic_purple};
    const struct digamma_video video = {pixels, GB_CORE_WIDTH, GB_CORE_HEIGHT, GB_CORE_WIDTH * 4};
    for (unsigned theme = 0; theme < sizeof artwork / sizeof artwork[0]; theme++) {
        digamma_theme_begin(theme, output);
        assert(!memcmp(artwork[theme], output, sizeof output));
        for (enum digamma_system system = DIGAMMA_GB; system <= DIGAMMA_GENESIS; system++) {
            fill_distinct(system);
            assert(!digamma_encode_themed_video(video, system, output));
            unsigned changed = 0;
            for (unsigned y = 0; y < 256; y += 4) {
                for (unsigned x = 0; x < 256; x += 4) {
                    const unsigned block = swz(x / 4, y / 4) * 16;
                    const int difference = memcmp(output + block, artwork[theme] + block, 16);
                    assert((output[block] & 0x7f) == 0x40);
                    if (x < THEME_GAME_LEFT || x >= THEME_GAME_LEFT + THEME_GAME_WIDTH ||
                        y < THEME_GAME_TOP || y >= THEME_GAME_TOP + THEME_GAME_HEIGHT)
                        assert(!difference);
                    else
                        changed += difference != 0;
                }
            }
            assert(changed > 500);
        }
    }
}

static double measure(void (*encode)(const uint8_t *, uint8_t *), void (*fill)(unsigned))
{
    clock_t elapsed = 0;
    for (unsigned i = 0; i < RUNS; i++) {
        if (fill) fill(i);
        clock_t start = clock();
        encode(pixels, output);
        elapsed += clock() - start;
        sink ^= output[i];
    }
    return 1000.0 * elapsed / (CLOCKS_PER_SEC * RUNS);
}

static void benchmark(const char *name, void (*fill)(unsigned))
{
    fill_scrolled(0);
    double reference = measure(reference_frame, fill);
    double cached = measure(digamma_encode_frame, fill);
    printf("%s: %.3f ms uncached, %.3f ms cached\n", name, reference, cached);
}

int main(void)
{
    check_bc7_layout();
    for (unsigned phase = 0; phase < 8; phase++) {
        fill_scrolled(phase);
        compare();
        compare(); /* Same content, freshly cleared destination. */
        fill_distinct(phase);
        compare();
    }
    fill_scrolled(0);
    compare(); /* Switching back must recover the exact image after cache replacement. */
    check_themes();
    puts("Both skins preserve every BC7 block outside the game window on all systems");
    puts("Cached frames match the uncached BC7 reference byte for byte");
    benchmark("Static", NULL);
    benchmark("Scrolling tile map", fill_scrolled);
    benchmark("Independent pixels", fill_distinct);
    return 0;
}
