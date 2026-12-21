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

    puts("PNG scanline decoder tests passed");
    return 0;
}
