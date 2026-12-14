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

static void reference_grid(struct digamma_video video, unsigned width, unsigned height,
                          unsigned step, uint8_t *out)
{
    const unsigned left = (256 - width) / 2, top = (256 - height) / 2;
    for (uint32_t by = 0; by < 64; by++) {
        for (uint32_t bx = 0; bx < 64; bx++) {
            uint8_t block[16][4] = {{0}};
            for (uint32_t y = 0; y < 4; y++) {
                uint32_t sy = by * 4 + y;
                for (uint32_t x = 0; x < 4; x++) {
                    uint32_t sx = bx * 4 + x;
                    if (sx >= left && sx < left + width && sy >= top && sy < top + height) {
                        unsigned column = step ? (sx - left) * step
                                               : (unsigned)((sx - left + 0.5) * video.width / width);
                        unsigned row = step ? (sy - top) * step
                                            : (unsigned)((sy - top + 0.5) * video.height / height);
                        const uint8_t *color = video.rgba + row * video.pitch + column * 4;
                        memcpy(block[y * 4 + x], color, 3);
                        block[y * 4 + x][3] = 255;
                    }
                }
            }
            bc7_block(block, out + swz(bx, by) * 16);
        }
    }
}

static void reference_video(struct digamma_video video, unsigned step, uint8_t *out)
{
    reference_grid(video, (video.width + step - 1) / step,
                   (video.height + step - 1) / step, step, out);
}

static void reference_frame(const uint8_t *rgba, uint8_t *out)
{
    struct digamma_video video = {rgba, GB_CORE_WIDTH, GB_CORE_HEIGHT, GB_CORE_WIDTH * 4};
    reference_video(video, 1, out);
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

static void check_pixel_grids(void)
{
    static const struct {
        enum digamma_system system;
        unsigned width, height, step, scale;
    } cases[] = {
        {DIGAMMA_GB, 160, 144, 1, 4},
        {DIGAMMA_GBA, 240, 160, 1, 3},
        {DIGAMMA_NES, 256, 240, 1, 3},
        {DIGAMMA_SNES, 512, 448, 2, 2},
        {DIGAMMA_SNES, 512, 478, 2, 2},
        {DIGAMMA_GENESIS, 256, 224, 1, 3},
        {DIGAMMA_GENESIS, 320, 240, 2, 4},
        {DIGAMMA_GENESIS, 319, 239, 2, 4},
    };
    static uint8_t source[(512 * 4 + 12) * 478];
    static const uint8_t transparent_block[16] = {0x40};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const unsigned width = cases[i].width, height = cases[i].height;
        const unsigned pitch = width * 4 + 12;
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                uint8_t *pixel = source + y * pitch + x * 4;
                pixel[0] = (uint8_t)(x * 13 + y * 3);
                pixel[1] = (uint8_t)(x * 5 + y * 17);
                pixel[2] = (uint8_t)(x * 23 + y * 7);
                pixel[3] = 0;  /* XRGB core pixels still need an opaque game viewport. */
            }
            memset(source + y * pitch + width * 4, 0xee, 12);
        }
        const struct digamma_video video = {source, width, height, pitch};
        reference_video(video, cases[i].step, expected);
        memset(output, 0xee, sizeof output);
        assert(!digamma_encode_video(video, cases[i].system, output));
        assert(!memcmp(expected, output, sizeof output));
        assert(!memcmp(transparent_block, output, sizeof transparent_block));
        for (enum digamma_theme theme = DIGAMMA_THEME_POCKET_BLACK; theme < DIGAMMA_THEME_COUNT; ++theme)
            assert(digamma_video_scale(video, cases[i].system, theme) == cases[i].scale);
    }
    assert(digamma_encode_video((struct digamma_video){0}, DIGAMMA_GB, output) == -1);
    assert(digamma_encode_video((struct digamma_video){source, 160, 144, 639}, DIGAMMA_GB, output) == -1);
}

static void check_proportional_fit(void)
{
    static const struct {
        unsigned width, height, fit_width, fit_height, sp_width, sp_height, sp_scale;
    } cases[] = {
        {160, 144, 256, 230, 190, 171, 3},  // GB and GBC
        {240, 160, 256, 171, 256, 171, 2},  // GBA
        {256, 240, 256, 240, 182, 171, 1},  // NES
        {512, 448, 256, 224, 195, 171, 1},  // SNES
        {512, 478, 256, 239, 183, 171, 1},  // SNES overscan
        {256, 224, 256, 224, 195, 171, 1},  // Genesis narrow mode
        {320, 240, 256, 192, 228, 171, 3},  // Genesis wide mode
        {224, 240, 224, 240, 160, 171, 1},  // Height-limited frame
        {1, 480, 1, 240, 1, 171, 1},        // Narrow source
        {512, 1, 256, 1, 256, 1, 2},        // Wide source
        {256, 171, 256, 171, 256, 171, 2},  // SP raster, exact fit
    };
    static uint8_t source[(512 * 4 + 12) * 480];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const unsigned width = cases[i].width;
        const unsigned height = cases[i].height;
        const unsigned pitch = width * 4 + 12;
        for (unsigned y = 0; y < height; y++) {
            for (unsigned x = 0; x < width; x++) {
                uint8_t *pixel = source + y * pitch + x * 4;
                pixel[0] = (uint8_t)(x + y * 7);
                pixel[1] = (uint8_t)(x * 3 + y);
                pixel[2] = (uint8_t)(x * 5 + y * 13);
                pixel[3] = 0;
            }
            memset(source + y * pitch + width * 4, 0xee, 12);
        }
        const struct digamma_video video = {source, width, height, pitch};
        reference_grid(video, cases[i].fit_width, cases[i].fit_height, 0, expected);
        assert(!digamma_encode_fit_video(video, output));
        assert(!memcmp(expected, output, sizeof output));
        /* The clamshell's centered 256 x 171 aperture must preserve the
         * entire raster, including transparent texels around the LCD. */
        reference_grid(video, cases[i].sp_width, cases[i].sp_height, 0, expected);
        memset(output, 0xee, sizeof output);
        assert(!digamma_encode_sp_video(video, output));
        assert(!memcmp(expected, output, sizeof output));
        assert(digamma_sp_scale(video) == cases[i].sp_scale);
    }
    assert(digamma_encode_fit_video((struct digamma_video){0}, output) == -1);
    assert(digamma_encode_fit_video((struct digamma_video){source, 160, 144, 639}, output) == -1);
}

static void check_sp_limits(void)
{
    /* Integer mode uses the largest whole multiple (up to 3x) within
     * 660 x 440 pixels, after reducing rasters larger than the texture. */
    static const struct { unsigned width, height, scale; } edges[] = {
        {220, 146, 3}, {221, 146, 2}, {220, 147, 2}, {256, 220, 2}, {256, 221, 1},
        {440, 292, 3}, {441, 292, 2}, {440, 293, 2}, {512, 440, 2}, {512, 441, 1},
    };
    for (size_t i = 0; i < sizeof edges / sizeof *edges; ++i) {
        struct digamma_video v = {pixels, edges[i].width, edges[i].height, edges[i].width * 4};
        assert(digamma_sp_scale(v) == edges[i].scale);
    }
    struct digamma_video widest = {pixels, 1024, 1, 4096};
    struct digamma_video tallest = {pixels, 1, 1024, 4};
    reference_grid(widest, 256, 1, 0, expected);
    assert(!digamma_encode_sp_video(widest, output) && !memcmp(expected, output, sizeof output));
    reference_grid(tallest, 1, 171, 0, expected);
    assert(!digamma_encode_sp_video(tallest, output) && !memcmp(expected, output, sizeof output));
    const struct digamma_video invalid[] = {
        {NULL, 160, 144, 640}, {pixels, 0, 144, 640}, {pixels, 160, 0, 640},
        {pixels, 160, 144, 639}, {pixels, 160, 144, 4097},
        {pixels, 1025, 1, 4100}, {pixels, 1, 1025, 4},
    };
    memset(output, 0xee, sizeof output);
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        assert(digamma_encode_sp_video(invalid[i], output) == -1);
        assert(digamma_sp_scale(invalid[i]) == 1);
    }
    assert(digamma_encode_sp_video((struct digamma_video){pixels, 160, 144, 640}, NULL) == -1);
    for (size_t i = 0; i < sizeof output; ++i) assert(output[i] == 0xee);
}

static void encode_fit_frame(const uint8_t *rgba, uint8_t *out)
{
    const struct digamma_video video = {rgba, GB_CORE_WIDTH, GB_CORE_HEIGHT, GB_CORE_WIDTH * 4};
    digamma_encode_fit_video(video, out);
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
    double fit = measure(encode_fit_frame, fill);
    printf("%s: %.3f ms uncached, %.3f ms cached, %.3f ms fit\n", name, reference, cached, fit);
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
    check_pixel_grids();
    check_proportional_fit();
    check_sp_limits();
    puts("SP 256 x 171 fit, integer scale limits and invalid frames verified");
    puts("Native grids, whole-pixel scaling, wide-mode reduction and transparent edges verified");
    puts("Proportional fit matches the reference across GB, GBA, NES, SNES and Genesis rasters");
    puts("Cached frames match the uncached BC7 reference byte for byte");
    benchmark("Static", NULL);
    benchmark("Scrolling tile map", fill_scrolled);
    benchmark("Independent pixels", fill_distinct);
    return 0;
}
