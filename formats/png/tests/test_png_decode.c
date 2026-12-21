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

static size_t insert_chunk_before_idat(uint8_t *png, size_t png_size,
    const char *type, const uint8_t *payload, uint32_t length) {
    uint8_t temporary[4096];
    size_t offset = 8U, inserted;
    while (offset + 12U <= png_size) {
        uint32_t chunk_length = ((uint32_t)png[offset] << 24) |
            ((uint32_t)png[offset + 1U] << 16) |
            ((uint32_t)png[offset + 2U] << 8) | png[offset + 3U];
        if (memcmp(png + offset + 4U, "IDAT", 4U) == 0) break;
        offset += (size_t)chunk_length + 12U;
    }
    if (offset + 12U > png_size ||
        png_size + (size_t)length + 12U > sizeof(temporary)) return 0U;
    memcpy(temporary, png, offset);
    inserted = chunk(temporary, offset, type, payload, length);
    memcpy(temporary + inserted, png + offset, png_size - offset);
    memcpy(png, temporary, inserted + png_size - offset);
    return inserted + png_size - offset;
}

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


static size_t adam7_fixture(uint8_t *png, uint32_t width,
    uint32_t height, uint8_t bit_depth, uint8_t color_type,
    unsigned int channels, const uint8_t *pixels) {
    static const uint32_t xs[7] = {0U, 4U, 0U, 2U, 0U, 1U, 0U};
    static const uint32_t ys[7] = {0U, 0U, 4U, 0U, 2U, 0U, 1U};
    static const uint32_t xd[7] = {8U, 8U, 4U, 4U, 2U, 2U, 1U};
    static const uint32_t yd[7] = {8U, 8U, 8U, 4U, 4U, 2U, 2U};
    uint8_t ihdr[13] = {0};
    uint8_t filtered[2048], pass_row[64], previous[64];
    uint8_t compressed[2048];
    uLongf compressed_size = sizeof(compressed);
    size_t full_row_bytes =
        ((size_t)width * channels * bit_depth + 7U) / 8U;
    size_t bpp = ((size_t)channels * bit_depth + 7U) / 8U;
    size_t filtered_size = 0U, n = 8U, p, py, px, i;

    if (bpp == 0U) bpp = 1U;
    png[0] = 0x89U; png[1] = 'P'; png[2] = 'N'; png[3] = 'G';
    png[4] = 13U; png[5] = 10U; png[6] = 26U; png[7] = 10U;
    put32(ihdr, width);
    put32(ihdr + 4U, height);
    ihdr[8] = bit_depth;
    ihdr[9] = color_type;
    ihdr[12] = 1U;
    n = chunk(png, n, "IHDR", ihdr, 13U);
    if (color_type == 3U) {
        static const uint8_t palette[12] = {
            0U, 0U, 0U, 85U, 85U, 85U,
            170U, 170U, 170U, 255U, 255U, 255U
        };
        n = chunk(png, n, "PLTE", palette, 12U);
    }

    for (p = 0U; p < 7U; ++p) {
        uint32_t pass_width = width <= xs[p] ? 0U :
            (width - xs[p] + xd[p] - 1U) / xd[p];
        uint32_t pass_height = height <= ys[p] ? 0U :
            (height - ys[p] + yd[p] - 1U) / yd[p];
        size_t pass_row_bytes =
            ((size_t)pass_width * channels * bit_depth + 7U) / 8U;
        size_t pixel_bytes = (size_t)channels * (bit_depth / 8U);
        if (pass_width == 0U || pass_height == 0U) continue;
        if (pass_row_bytes > sizeof(pass_row)) return 0U;

        for (py = 0U; py < (size_t)pass_height; ++py) {
            uint8_t filter = (uint8_t)((p + py) % 5U);
            uint32_t dest_y = ys[p] + (uint32_t)py * yd[p];
            memset(pass_row, 0, pass_row_bytes);
            for (px = 0U; px < (size_t)pass_width; ++px) {
                uint32_t dest_x = xs[p] + (uint32_t)px * xd[p];
                if (bit_depth < 8U) {
                    uint64_t source_bit = (uint64_t)dest_x * bit_depth;
                    uint64_t target_bit = (uint64_t)px * bit_depth;
                    size_t source_byte = (size_t)(source_bit / 8U);
                    size_t target_byte = (size_t)(target_bit / 8U);
                    unsigned int source_shift =
                        8U - bit_depth - (unsigned int)(source_bit % 8U);
                    unsigned int target_shift =
                        8U - bit_depth - (unsigned int)(target_bit % 8U);
                    uint8_t mask = (uint8_t)((1U << bit_depth) - 1U);
                    uint8_t sample = (uint8_t)(
                        (pixels[(size_t)dest_y * full_row_bytes + source_byte]
                            >> source_shift) & mask);
                    pass_row[target_byte] = (uint8_t)(
                        pass_row[target_byte] |
                        (uint8_t)(sample << target_shift));
                } else {
                    size_t source_offset = (size_t)dest_y * full_row_bytes +
                        (size_t)dest_x * pixel_bytes;
                    size_t target_offset = (size_t)px * pixel_bytes;
                    memcpy(pass_row + target_offset,
                        pixels + source_offset, pixel_bytes);
                }
            }

            if (filtered_size + pass_row_bytes + 1U > sizeof(filtered))
                return 0U;
            filtered[filtered_size++] = filter;
            for (i = 0U; i < pass_row_bytes; ++i) {
                uint8_t left = i >= bpp ? pass_row[i - bpp] : 0U;
                uint8_t up = py != 0U ? previous[i] : 0U;
                uint8_t upper_left = (py != 0U && i >= bpp)
                    ? previous[i - bpp] : 0U;
                uint8_t pred = predictor(filter, left, up, upper_left);
                filtered[filtered_size++] = (uint8_t)(pass_row[i] - pred);
            }
            memcpy(previous, pass_row, pass_row_bytes);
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
    uint8_t png[4096], output[1024] = {0};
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

    /* Adam7 RGB8 reconstructs all seven passes into final raster order. */
    {
        uint8_t pixels[8U * 8U * 3U];
        size_t i;
        for (i = 0U; i < sizeof(pixels); ++i)
            pixels[i] = (uint8_t)((i * 37U + i / 3U * 11U) & 0xffU);
        png_size = adam7_fixture(png, 8U, 8U, 8U, 2U, 3U, pixels);
        CHECK(png_size != 0U);
        memset(output, 0, sizeof(output));
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* Adam7 also scatters packed 1-bit grayscale samples without expansion. */
    {
        uint8_t pixels[9U * 2U] = {0};
        size_t x, y;
        for (y = 0U; y < 9U; ++y) {
            for (x = 0U; x < 9U; ++x) {
                if (((x * 3U + y * 5U) % 4U) < 2U) {
                    size_t bit = x;
                    pixels[y * 2U + bit / 8U] |=
                        (uint8_t)(1U << (7U - (unsigned int)(bit % 8U)));
                }
            }
        }
        png_size = adam7_fixture(png, 9U, 9U, 1U, 0U, 1U, pixels);
        CHECK(png_size != 0U);
        memset(output, 0, sizeof(output));
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* Adam7 16-bit grayscale preserves big-endian sample bytes. */
    {
        uint8_t pixels[5U * 7U * 2U];
        size_t i;
        for (i = 0U; i < sizeof(pixels); i += 2U) {
            uint16_t sample = (uint16_t)(i * 193U + 0x1234U);
            pixels[i] = (uint8_t)(sample >> 8);
            pixels[i + 1U] = (uint8_t)sample;
        }
        png_size = adam7_fixture(png, 5U, 7U, 16U, 0U, 1U, pixels);
        CHECK(png_size != 0U);
        memset(output, 0, sizeof(output));
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }

    /* Adam7 four-bit palette indices retain packed raster representation. */
    {
        uint8_t pixels[11U * 7U] = {0};
        size_t x, y;
        for (y = 0U; y < 11U; ++y) {
            for (x = 0U; x < 13U; ++x) {
                uint8_t value = (uint8_t)((x * 3U + y * 5U) % 4U);
                size_t byte_offset = y * 7U + x / 2U;
                if ((x % 2U) == 0U)
                    pixels[byte_offset] = (uint8_t)(value << 4);
                else
                    pixels[byte_offset] |= value;
            }
        }
        png_size = adam7_fixture(png, 13U, 11U, 4U, 3U, 1U, pixels);
        CHECK(png_size != 0U);
        memset(output, 0, sizeof(output));
        status = tors_png_decode_scanlines(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(pixels));
        CHECK(memcmp(output, pixels, sizeof(pixels)) == 0);
    }


    /* RGBA8 conversion expands low-bit grayscale and applies grayscale tRNS. */
    {
        static const uint8_t packed_gray[1] = {0x1bU};
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[2] = {0U, 2U};
        static const uint8_t expected_rgba[16] = {
            0U, 0U, 0U, 255U, 85U, 85U, 85U, 255U,
            170U, 170U, 170U, 0U, 255U, 255U, 255U, 255U
        };
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 4U, 1U, 2U, 0U, 1U, 0U,
            packed_gray, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, output,
            sizeof(output), &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(rgba_required == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }

    /* RGB tRNS matches the raw color triplet before RGBA8 conversion. */
    {
        static const uint8_t pixels[6] = {
            255U, 0U, 0U, 0U, 255U, 0U
        };
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[6] = {0U, 0U, 0U, 255U, 0U, 0U};
        static const uint8_t expected_rgba[8] = {
            255U, 0U, 0U, 255U, 0U, 255U, 0U, 0U
        };
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 2U, 1U, 8U, 2U, 3U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, output,
            sizeof(output), &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(rgba_required == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }

    /* Indexed palette expansion applies partial tRNS alpha and defaults to opaque. */
    {
        static const uint8_t indices[2] = {0x01U, 0x23U};
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[3] = {255U, 64U, 0U};
        static const uint8_t expected_rgba[16] = {
            0U, 0U, 0U, 255U, 85U, 85U, 85U, 64U,
            170U, 170U, 170U, 0U, 255U, 255U, 255U, 255U
        };
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 4U, 1U, 4U, 3U, 1U, 0U,
            indices, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, output,
            sizeof(output), &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(rgba_required == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }

    /* Gray-alpha samples become RGBA8 with alpha retained. */
    {
        static const uint8_t pixels[4] = {10U, 128U, 200U, 64U};
        static const uint8_t filters[1] = {0U};
        static const uint8_t expected_rgba[8] = {
            10U, 10U, 10U, 128U, 200U, 200U, 200U, 64U
        };
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 2U, 1U, 8U, 4U, 2U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, output,
            sizeof(output), &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(rgba_required == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }

    /* Indexed sample values outside the PLTE range are rejected. */
    {
        static const uint8_t index[1] = {255U};
        static const uint8_t filters[1] = {0U};
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 1U, 1U, 8U, 3U, 1U, 0U,
            index, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, output,
            sizeof(output), &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_INVALID_PNG);
    }


    /* Sixteen-bit grayscale is rounded to RGBA8; tRNS compares full samples. */
    {
        static const uint8_t pixels[6] = {
            0x00U, 0x00U, 0x80U, 0x00U, 0xffU, 0xffU
        };
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[2] = {0x80U, 0x00U};
        static const uint8_t expected_rgba[12] = {
            0U, 0U, 0U, 255U, 128U, 128U, 128U, 0U,
            255U, 255U, 255U, 255U
        };
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 3U, 1U, 16U, 0U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, output,
            sizeof(output), &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(rgba_required == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }

    /* RGBA8 output-size query and capacity check report exact required bytes. */
    {
        static const uint8_t pixels[4] = {1U, 2U, 3U, 4U};
        static const uint8_t filters[1] = {0U};
        size_t rgba_required = 0U;
        png_size = generic_fixture(png, 1U, 1U, 8U, 6U, 4U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba8(png, png_size, NULL, 0U,
            &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL);
        CHECK(rgba_required == 4U);
        status = tors_png_decode_rgba8(png, png_size, output, 3U,
            &rgba_required, NULL);
        CHECK(status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL);
        CHECK(rgba_required == 4U);
    }


    /* RGBA16 preserves 16-bit grayscale samples and compares tRNS before expansion. */
    {
        static const uint8_t pixels[6] = {
            0x12U, 0x34U, 0x80U, 0x00U, 0xffU, 0xffU
        };
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[2] = {0x80U, 0x00U};
        static const uint8_t expected[24] = {
            0x12U,0x34U, 0x12U,0x34U, 0x12U,0x34U, 0xffU,0xffU,
            0x80U,0x00U, 0x80U,0x00U, 0x80U,0x00U, 0x00U,0x00U,
            0xffU,0xffU, 0xffU,0xffU, 0xffU,0xffU, 0xffU,0xffU
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 3U, 1U, 16U, 0U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected));
        CHECK(memcmp(output, expected, sizeof(expected)) == 0);
    }

    /* RGBA16 preserves each 16-bit RGB channel and emits opaque alpha as FFFF. */
    {
        static const uint8_t pixels[6] = {
            0x12U,0x34U, 0xabU,0xcdU, 0x00U,0x01U
        };
        static const uint8_t filters[1] = {0U};
        static const uint8_t expected[8] = {
            0x12U,0x34U, 0xabU,0xcdU, 0x00U,0x01U, 0xffU,0xffU
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 1U, 1U, 16U, 2U, 3U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected));
        CHECK(memcmp(output, expected, sizeof(expected)) == 0);
    }


    /* A 16-bit RGB tRNS key is matched against all three original channels. */
    {
        static const uint8_t pixels[6] = {
            0x12U,0x34U, 0xabU,0xcdU, 0x00U,0x01U
        };
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[6] = {
            0x12U,0x34U, 0xabU,0xcdU, 0x00U,0x01U
        };
        static const uint8_t expected[8] = {
            0x12U,0x34U, 0xabU,0xcdU, 0x00U,0x01U, 0x00U,0x00U
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 1U, 1U, 16U, 2U, 3U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected));
        CHECK(memcmp(output, expected, sizeof(expected)) == 0);
    }

    /* Packed 2-bit grayscale maps exactly to 0, 0x5555, 0xaaaa, 0xffff. */
    {
        static const uint8_t pixels[1] = {0x1bU};
        static const uint8_t filters[1] = {0U};
        static const uint8_t expected[32] = {
            0,0, 0,0, 0,0, 0xff,0xff,
            0x55,0x55, 0x55,0x55, 0x55,0x55, 0xff,0xff,
            0xaa,0xaa, 0xaa,0xaa, 0xaa,0xaa, 0xff,0xff,
            0xff,0xff, 0xff,0xff, 0xff,0xff, 0xff,0xff
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 4U, 1U, 2U, 0U, 1U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected));
        CHECK(memcmp(output, expected, sizeof(expected)) == 0);
    }

    /* Palette RGB and tRNS alpha are expanded from 8 to 16 bits by x257. */
    {
        static const uint8_t indices[2] = {0x01U, 0x23U};
        static const uint8_t filters[1] = {0U};
        static const uint8_t trns[3] = {0U, 128U, 255U};
        static const uint8_t expected[32] = {
            0,0, 0,0, 0,0, 0,0,
            0x55,0x55, 0x55,0x55, 0x55,0x55, 0x80,0x80,
            0xaa,0xaa, 0xaa,0xaa, 0xaa,0xaa, 0xff,0xff,
            0xff,0xff, 0xff,0xff, 0xff,0xff, 0xff,0xff
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 4U, 1U, 4U, 3U, 1U, 0U,
            indices, filters);
        CHECK(png_size != 0U);
        png_size = insert_chunk_before_idat(png, png_size, "tRNS",
            trns, sizeof(trns));
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected));
        CHECK(memcmp(output, expected, sizeof(expected)) == 0);
    }

    /* 8-bit gray-alpha and RGBA channels are expanded by multiplication by 257. */
    {
        static const uint8_t gray_alpha[2] = {0x12U, 0x80U};
        static const uint8_t rgba[4] = {0x12U, 0x34U, 0x56U, 0x78U};
        static const uint8_t filters[1] = {0U};
        static const uint8_t expected_ga[8] = {
            0x12U,0x12U, 0x12U,0x12U, 0x12U,0x12U, 0x80U,0x80U
        };
        static const uint8_t expected_rgba[8] = {
            0x12U,0x12U, 0x34U,0x34U, 0x56U,0x56U, 0x78U,0x78U
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 1U, 1U, 8U, 4U, 2U, 0U,
            gray_alpha, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected_ga));
        CHECK(memcmp(output, expected_ga, sizeof(expected_ga)) == 0);
        png_size = generic_fixture(png, 1U, 1U, 8U, 6U, 4U, 0U,
            rgba, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }


    /* Sixteen-bit gray-alpha and RGBA source channels retain exact precision. */
    {
        static const uint8_t ga_pixels[4] = {
            0x24U,0x68U, 0xacU,0xe0U
        };
        static const uint8_t rgba_pixels[8] = {
            0x11U,0x11U, 0x22U,0x22U, 0x33U,0x33U, 0x44U,0x44U
        };
        static const uint8_t filters[1] = {0U};
        static const uint8_t expected_ga[8] = {
            0x24U,0x68U, 0x24U,0x68U, 0x24U,0x68U, 0xacU,0xe0U
        };
        static const uint8_t expected_rgba[8] = {
            0x11U,0x11U, 0x22U,0x22U, 0x33U,0x33U, 0x44U,0x44U
        };
        size_t required16 = 0U;
        png_size = generic_fixture(png, 1U, 1U, 16U, 4U, 2U, 0U,
            ga_pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected_ga));
        CHECK(memcmp(output, expected_ga, sizeof(expected_ga)) == 0);
        png_size = generic_fixture(png, 1U, 1U, 16U, 6U, 4U, 0U,
            rgba_pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OK);
        CHECK(required16 == sizeof(expected_rgba));
        CHECK(memcmp(output, expected_rgba, sizeof(expected_rgba)) == 0);
    }

    /* Adam7 interlacing is scattered correctly before 16-bit RGBA expansion. */
    {
        uint8_t pixels[5U * 7U * 2U];
        uint8_t expected_adam7[5U * 7U * 8U];
        size_t i, p;
        for (i = 0U; i < sizeof(pixels); i += 2U) {
            uint16_t sample = (uint16_t)(i * 193U + 0x1234U);
            pixels[i] = (uint8_t)(sample >> 8);
            pixels[i + 1U] = (uint8_t)sample;
        }
        for (p = 0U; p < 35U; ++p) {
            expected_adam7[p * 8U] = pixels[p * 2U];
            expected_adam7[p * 8U + 1U] = pixels[p * 2U + 1U];
            expected_adam7[p * 8U + 2U] = pixels[p * 2U];
            expected_adam7[p * 8U + 3U] = pixels[p * 2U + 1U];
            expected_adam7[p * 8U + 4U] = pixels[p * 2U];
            expected_adam7[p * 8U + 5U] = pixels[p * 2U + 1U];
            expected_adam7[p * 8U + 6U] = 0xffU;
            expected_adam7[p * 8U + 7U] = 0xffU;
        }
        png_size = adam7_fixture(png, 5U, 7U, 16U, 0U, 1U, pixels);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, output,
            sizeof(output), &required, NULL);
        CHECK(status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL ||
            status == TORS_PNG_DECODE_OK);
        CHECK(required == sizeof(expected_adam7));
        if (status == TORS_PNG_DECODE_OK) {
            CHECK(memcmp(output, expected_adam7, sizeof(expected_adam7)) == 0);
        } else {
            uint8_t large_output[5U * 7U * 8U];
            status = tors_png_decode_rgba16(png, png_size, large_output,
                sizeof(large_output), &required, NULL);
            CHECK(status == TORS_PNG_DECODE_OK);
            CHECK(memcmp(large_output, expected_adam7,
                sizeof(expected_adam7)) == 0);
        }
    }

    /* RGBA16 sizing query and undersized-buffer behavior report exact bytes. */
    {
        static const uint8_t pixels[4] = {1U, 2U, 3U, 4U};
        static const uint8_t filters[1] = {0U};
        size_t required16 = 0U;
        png_size = generic_fixture(png, 1U, 1U, 8U, 6U, 4U, 0U,
            pixels, filters);
        CHECK(png_size != 0U);
        status = tors_png_decode_rgba16(png, png_size, NULL, 0U,
            &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL);
        CHECK(required16 == 8U);
        status = tors_png_decode_rgba16(png, png_size, output, 7U,
            &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL);
        CHECK(required16 == 8U);
    }


    /* A legal IHDR whose RGBA16 raster size overflows size_t is rejected. */
    {
        uint8_t oversized_png[128];
        uint8_t ihdr[13] = {0};
        size_t oversized_size = 8U;
        size_t required16 = 99U;
        oversized_png[0] = 0x89U; oversized_png[1] = 'P';
        oversized_png[2] = 'N'; oversized_png[3] = 'G';
        oversized_png[4] = 13U; oversized_png[5] = 10U;
        oversized_png[6] = 26U; oversized_png[7] = 10U;
        put32(ihdr, 0x7fffffffU);
        put32(ihdr + 4U, 0x7fffffffU);
        ihdr[8] = 16U;
        ihdr[9] = 6U;
        oversized_size = chunk(oversized_png, oversized_size,
            "IHDR", ihdr, 13U);
        oversized_size = chunk(oversized_png, oversized_size,
            "IDAT", NULL, 0U);
        oversized_size = chunk(oversized_png, oversized_size,
            "IEND", NULL, 0U);
        status = tors_png_decode_rgba16(oversized_png, oversized_size,
            NULL, 0U, &required16, NULL);
        CHECK(status == TORS_PNG_DECODE_SIZE_OVERFLOW);
        CHECK(required16 == 0U);
    }

    puts("PNG scanline decoder tests passed");
    return 0;
}
