#include "tors/formats/png/png_decode.h"
#include <stdio.h>
#include <string.h>
#include <zlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint8_t paeth_test(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = p - (int)a, pb = p - (int)b, pc = p - (int)c;
    if (pa < 0) pa = -pa;
    if (pb < 0) pb = -pb;
    if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static uint8_t predictor(uint8_t filter, uint8_t left, uint8_t up,
    uint8_t upper_left) {
    switch (filter) {
    case 0U: return 0U;
    case 1U: return left;
    case 2U: return up;
    case 3U: return (uint8_t)(((unsigned int)left + up) / 2U);
    case 4U: return paeth_test(left, up, upper_left);
    default: return 0U;
    }
}

static size_t chunk(uint8_t *p, size_t n, const char *type,
    const uint8_t *data, uint32_t length) {
    uLong crc;
    put32(p + n, length);
    memcpy(p + n + 4U, type, 4U);
    if (length != 0U) memcpy(p + n + 8U, data, length);
    crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)type, 4U);
    if (length != 0U) crc = crc32(crc, data, length);
    put32(p + n + 8U + length, (uint32_t)crc);
    return n + 12U + length;
}

/* A 2x2 RGB8 image with two IDAT chunks. The two rows exercise all
   predictor dependencies, including left, up, and upper-left bytes. */
static size_t rgb_2x2_fixture(uint8_t *png, uint8_t first_filter,
    uint8_t second_filter) {
    static const uint8_t pixels[12] = {
        10U, 20U, 30U, 40U, 50U, 60U,
        70U, 80U, 90U, 100U, 110U, 120U
    };
    uint8_t ihdr[13] = {0};
    uint8_t filtered[14];
    uint8_t compressed[128];
    uLongf compressed_size = sizeof(compressed);
    size_t n = 8U, y, x;
    const uint8_t filters[2] = {first_filter, second_filter};

    png[0] = 0x89U; png[1] = 'P'; png[2] = 'N'; png[3] = 'G';
    png[4] = 13U; png[5] = 10U; png[6] = 26U; png[7] = 10U;
    put32(ihdr, 2U);
    put32(ihdr + 4U, 2U);
    ihdr[8] = 8U;
    ihdr[9] = 2U;
    n = chunk(png, n, "IHDR", ihdr, 13U);

    for (y = 0U; y < 2U; ++y) {
        const size_t row_offset = y * 6U;
        filtered[y * 7U] = filters[y];
        for (x = 0U; x < 6U; ++x) {
            uint8_t left = x >= 3U ? pixels[row_offset + x - 3U] : 0U;
            uint8_t up = y != 0U ? pixels[row_offset - 6U + x] : 0U;
            uint8_t upper_left = (y != 0U && x >= 3U)
                ? pixels[row_offset - 6U + x - 3U] : 0U;
            uint8_t pred = predictor(filters[y], left, up, upper_left);
            filtered[y * 7U + 1U + x] =
                (uint8_t)(pixels[row_offset + x] - pred);
        }
    }

    if (compress2(compressed, &compressed_size, filtered,
        (uLong)sizeof(filtered), Z_BEST_COMPRESSION) != Z_OK) return 0U;

    {
        uint32_t first_part = (uint32_t)(compressed_size / 2U);
        uint32_t second_part = (uint32_t)compressed_size - first_part;
        n = chunk(png, n, "IDAT", compressed, first_part);
        n = chunk(png, n, "IDAT", compressed + first_part, second_part);
    }
    return chunk(png, n, "IEND", NULL, 0U);
}


static size_t generic_fixture(uint8_t *png, uint32_t width,
    uint32_t height, uint8_t bit_depth, uint8_t color_type,
    unsigned int channels, uint8_t interlace, const uint8_t *pixels,
    const uint8_t *filters) {
    uint8_t ihdr[13] = {0};
    uint8_t filtered[256];
    uint8_t compressed[512];
    static const uint8_t palette[12] = {
        0U, 0U, 0U, 85U, 85U, 85U, 170U, 170U, 170U, 255U, 255U, 255U
    };
    uLongf compressed_size = sizeof(compressed);
    size_t row_bits = (size_t)width * channels * bit_depth;
    size_t row_bytes = (row_bits + 7U) / 8U;
    size_t bpp = ((size_t)channels * bit_depth + 7U) / 8U;
    size_t filtered_size = (row_bytes + 1U) * (size_t)height;
    size_t n = 8U, y, x;

    if (bpp == 0U) bpp = 1U;
    if (filtered_size > sizeof(filtered)) return 0U;

    png[0] = 0x89U; png[1] = 'P'; png[2] = 'N'; png[3] = 'G';
    png[4] = 13U; png[5] = 10U; png[6] = 26U; png[7] = 10U;
    put32(ihdr, width);
    put32(ihdr + 4U, height);
    ihdr[8] = bit_depth;
    ihdr[9] = color_type;
    ihdr[12] = interlace;
    n = chunk(png, n, "IHDR", ihdr, 13U);
    if (color_type == 3U) n = chunk(png, n, "PLTE", palette, 12U);

    for (y = 0U; y < (size_t)height; ++y) {
        size_t row_offset = y * row_bytes;
        filtered[y * (row_bytes + 1U)] = filters[y];
        for (x = 0U; x < row_bytes; ++x) {
            uint8_t left = x >= bpp ? pixels[row_offset + x - bpp] : 0U;
            uint8_t up = y != 0U ? pixels[row_offset - row_bytes + x] : 0U;
            uint8_t upper_left = (y != 0U && x >= bpp)
                ? pixels[row_offset - row_bytes + x - bpp] : 0U;
            uint8_t pred = predictor(filters[y], left, up, upper_left);
            filtered[y * (row_bytes + 1U) + 1U + x] =
                (uint8_t)(pixels[row_offset + x] - pred);
        }
    }

    if (compress2(compressed, &compressed_size, filtered,
        (uLong)filtered_size, Z_BEST_COMPRESSION) != Z_OK) return 0U;
    n = chunk(png, n, "IDAT", compressed, (uint32_t)compressed_size);
    return chunk(png, n, "IEND", NULL, 0U);
}

static int corrupt_first_idat_header(uint8_t *png, size_t png_size) {
    size_t offset = 8U;
    while (offset + 12U <= png_size) {
        uint32_t length = ((uint32_t)png[offset] << 24) |
            ((uint32_t)png[offset + 1U] << 16) |
            ((uint32_t)png[offset + 2U] << 8) | png[offset + 3U];
        const uint8_t *type = png + offset + 4U;
        if (memcmp(type, "IDAT", 4U) == 0 && length >= 2U) {
            uLong crc;
            png[offset + 8U] ^= 0xffU;
            crc = crc32(0L, Z_NULL, 0);
            crc = crc32(crc, type, 4U);
            crc = crc32(crc, png + offset + 8U, length);
            put32(png + offset + 8U + length, (uint32_t)crc);
            return 1;
        }
        offset += (size_t)length + 12U;
    }
    return 0;
}

int main(void) {
    static const uint8_t expected[12] = {
        10U, 20U, 30U, 40U, 50U, 60U,
        70U, 80U, 90U, 100U, 110U, 120U
    };
    uint8_t png[512], output[12] = {0};
    size_t png_size, required = 0U;
    tors_png_decode_status status;
    tors_png_report info;
    unsigned int first, second;

    /* Exercise every first-row/second-row filter combination. */
    for (first = 0U; first <= 4U; ++first) {
        for (second = 0U; second <= 4U; ++second) {
            png_size = rgb_2x2_fixture(png, (uint8_t)first,
                (uint8_t)second);
            CHECK(png_size != 0U);
            memset(output, 0, sizeof(output));
            status = tors_png_decode_scanlines(png, png_size, output,
                sizeof(output), &required, &info);
            CHECK(status == TORS_PNG_DECODE_OK);
            CHECK(required == sizeof(expected));
            CHECK(info.width == 2U && info.height == 2U);
            CHECK(memcmp(output, expected, sizeof(expected)) == 0);
        }
    }

    /* A structurally valid stream with an illegal scanline filter is rejected. */
    png_size = rgb_2x2_fixture(png, 5U, 0U);
    CHECK(png_size != 0U);
    status = tors_png_decode_scanlines(png, png_size, output,
        sizeof(output), &required, NULL);
    CHECK(status == TORS_PNG_DECODE_BAD_FILTER);

    /* Output-size query remains available without a destination buffer. */
    png_size = rgb_2x2_fixture(png, 0U, 0U);
    CHECK(png_size != 0U);
    status = tors_png_decode_scanlines(png, png_size, NULL, 0U,
        &required, &info);
    CHECK(status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL);
    CHECK(required == sizeof(expected));

    /* Packed 1-bit grayscale rows: byte-per-pixel filters still use bpp=1. */
    {
        static const uint8_t pixels[4] = {0xaaU, 0x80U, 0x55U, 0x00U};
        static const uint8_t filters[2] = {0U, 4U};
        png_size = generic_fixture(png, 9U, 2U, 1U, 0U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* Four-bit palette indices remain packed indices; no palette expansion. */
    {
        static const uint8_t pixels[4] = {0x01U, 0x20U, 0x32U, 0x10U};
        static const uint8_t filters[2] = {0U, 1U};
        png_size = generic_fixture(png, 3U, 2U, 4U, 3U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* Sixteen-bit grayscale samples retain their PNG big-endian byte order. */
    {
        static const uint8_t pixels[8] = {
            0x12U, 0x34U, 0xabU, 0xcdU, 0x00U, 0x01U, 0xffU, 0xeeU
        };
        static const uint8_t filters[2] = {1U, 4U};
        png_size = generic_fixture(png, 2U, 2U, 16U, 0U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* RGBA uses four bytes per pixel for the Sub/Up filter distance. */
    {
        static const uint8_t pixels[8] = {
            1U, 2U, 3U, 4U, 250U, 240U, 230U, 220U
        };
        static const uint8_t filters[2] = {0U, 2U};
        png_size = generic_fixture(png, 1U, 2U, 8U, 6U, 4U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* Corrupt zlib data with a recomputed PNG CRC reaches the inflater. */
    {
        static const uint8_t pixels[4] = {1U, 2U, 3U, 4U};
        static const uint8_t filters[2] = {0U, 0U};
        png_size = generic_fixture(png, 2U, 2U, 8U, 0U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        CHECK(corrupt_first_idat_header(png, png_size));
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_ZLIB_ERROR);
    }

    /* Adam7 files are structurally accepted but explicitly unsupported yet. */
    {
        static const uint8_t pixels[1] = {7U};
        static const uint8_t filters[1] = {0U};
        png_size = generic_fixture(png, 1U, 1U, 8U, 0U, 1U, 1U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_UNSUPPORTED_INTERLACE);
    }

    puts("PNG scanline decoder tests passed");
    return 0;
}
