#include "tors/formats/raw12/r12a.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        failures++; \
    } \
} while (0)

static int failures = 0;

static uint32_t next_random(uint32_t *state) {
    *state ^= *state << 13U;
    *state ^= *state >> 17U;
    *state ^= *state << 5U;
    return *state;
}

static void fill_smooth(uint16_t *samples, size_t width, size_t height) {
    size_t y;
    static const uint16_t phase_base[4] = {220U, 410U, 610U, 810U};
    for (y = 0U; y < height; ++y) {
        size_t x;
        for (x = 0U; x < width; ++x) {
            const size_t phase = (x & 1U) + 2U * (y & 1U);
            samples[y * width + x] = (uint16_t)(phase_base[phase] +
                (x / 2U) * 2U + (y / 2U) * 3U);
        }
    }
}

static void test_smooth_round_trip_and_reduction(void) {
    enum { WIDTH = 64, HEIGHT = 64, COUNT = WIDTH * HEIGHT };
    uint16_t original[COUNT];
    uint16_t restored[COUNT];
    uint8_t encoded[COUNT * 2U + 128U];
    size_t encoded_size = 0U;
    const size_t packed_12_size = ((size_t)COUNT * 12U + 7U) / 8U;

    fill_smooth(original, WIDTH, HEIGHT);
    CHECK(tors_r12a_encode(original, WIDTH, HEIGHT, encoded,
        sizeof(encoded), &encoded_size) == TORS_R12A_OK);
    CHECK(encoded_size < packed_12_size);
    CHECK(tors_r12a_decode(encoded, encoded_size, WIDTH, HEIGHT, restored,
        COUNT) == TORS_R12A_OK);
    CHECK(memcmp(original, restored, sizeof(original)) == 0);
}

static void test_noise_uses_raw_fallback(void) {
    enum { WIDTH = 32, HEIGHT = 32, COUNT = WIDTH * HEIGHT };
    uint16_t original[COUNT];
    uint16_t restored[COUNT];
    uint8_t encoded[COUNT * 2U + 128U];
    size_t encoded_size = 0U;
    uint32_t state = UINT32_C(0x9e3779b9);
    size_t i;

    for (i = 0U; i < COUNT; ++i) {
        original[i] = (uint16_t)(next_random(&state) & 4095U);
    }
    CHECK(tors_r12a_encode(original, WIDTH, HEIGHT, encoded,
        sizeof(encoded), &encoded_size) == TORS_R12A_OK);
    CHECK((encoded[16] >> 4U) == 0U);
    CHECK(tors_r12a_decode(encoded, encoded_size, WIDTH, HEIGHT, restored,
        COUNT) == TORS_R12A_OK);
    CHECK(memcmp(original, restored, sizeof(original)) == 0);
}

static void test_small_and_partial_tiles(void) {
    enum { COUNT = 17 * 19 };
    const size_t dimensions[][2] = {{1U, 1U}, {1U, 17U}, {17U, 1U}, {17U, 19U}};
    uint16_t original[COUNT];
    uint16_t restored[COUNT];
    uint8_t encoded[COUNT * 2U + 256U];
    size_t d;

    for (d = 0U; d < COUNT; ++d) {
        original[d] = (uint16_t)((d * 37U + 11U) & 4095U);
    }
    for (d = 0U; d < sizeof(dimensions) / sizeof(dimensions[0]); ++d) {
        const size_t width = dimensions[d][0];
        const size_t height = dimensions[d][1];
        const size_t count = width * height;
        size_t encoded_size = 0U;
        CHECK(tors_r12a_encode(original, width, height, encoded,
            sizeof(encoded), &encoded_size) == TORS_R12A_OK);
        CHECK(tors_r12a_decode(encoded, encoded_size, width, height,
            restored, count) == TORS_R12A_OK);
        CHECK(memcmp(original, restored, count * sizeof(uint16_t)) == 0);
    }
}

static void test_rejects_bad_inputs_and_streams(void) {
    uint16_t samples[4] = {100U, 101U, 102U, 103U};
    uint16_t restored[6] = {0U, 0U, 0U, 0U, 0U, 0U};
    uint8_t encoded[256];
    uint8_t damaged[256];
    size_t encoded_size = 0U;

    CHECK(tors_r12a_encode(samples, 2U, 2U, encoded, 1U,
        &encoded_size) == TORS_R12A_BUFFER_TOO_SMALL);
    CHECK(tors_r12a_encode(samples, 0U, 2U, encoded, sizeof(encoded),
        &encoded_size) == TORS_R12A_INVALID_ARGUMENT);

    samples[3] = 4096U;
    CHECK(tors_r12a_encode(samples, 2U, 2U, encoded, sizeof(encoded),
        &encoded_size) == TORS_R12A_VALUE_OUT_OF_RANGE);
    samples[3] = 103U;

    CHECK(tors_r12a_encode(samples, 2U, 2U, encoded, sizeof(encoded),
        &encoded_size) == TORS_R12A_OK);
    CHECK(tors_r12a_decode(encoded, encoded_size - 1U, 2U, 2U, restored,
        4U) == TORS_R12A_CORRUPT_STREAM);
    CHECK(tors_r12a_decode(encoded, encoded_size, 3U, 2U, restored,
        6U) == TORS_R12A_CORRUPT_STREAM);

    memcpy(damaged, encoded, encoded_size);
    damaged[16] = 0xf0U;
    CHECK(tors_r12a_decode(damaged, encoded_size, 2U, 2U, restored,
        4U) == TORS_R12A_CORRUPT_STREAM);

    memcpy(damaged, encoded, encoded_size);
    damaged[encoded_size] = 0U;
    CHECK(tors_r12a_decode(damaged, encoded_size + 1U, 2U, 2U, restored,
        4U) == TORS_R12A_CORRUPT_STREAM);
}


static void test_big_endian_packed_12bit(void) {
    const uint8_t packed[] = {0xabU, 0xcdU, 0xefU, 0x00U, 0x10U, 0x02U};
    const uint16_t expected[] = {0xabcU, 0xdefU, 0x001U, 0x002U};
    uint16_t samples[4] = {0U, 0U, 0U, 0U};
    uint8_t restored[sizeof(packed)] = {0U};
    size_t restored_size = 0U;

    CHECK(tors_r12a_unpack_12be(packed, sizeof(packed), samples, 4U, 4U)
        == TORS_R12A_OK);
    CHECK(memcmp(samples, expected, sizeof(expected)) == 0);
    CHECK(tors_r12a_pack_12be(samples, 4U, restored, sizeof(restored),
        &restored_size) == TORS_R12A_OK);
    CHECK(restored_size == sizeof(packed));
    CHECK(memcmp(restored, packed, sizeof(packed)) == 0);
    CHECK(tors_r12a_unpack_12be(packed, sizeof(packed) - 1U, samples, 4U, 4U)
        == TORS_R12A_CORRUPT_STREAM);
    CHECK(tors_r12a_unpack_12be(packed, sizeof(packed), samples, 3U, 4U)
        == TORS_R12A_BUFFER_TOO_SMALL);
    CHECK(tors_r12a_unpack_12be(packed, sizeof(packed), samples, 4U, 3U)
        == TORS_R12A_INVALID_ARGUMENT);
}


static void test_tile_size_sweep_round_trip(void) {
    enum { WIDTH = 67, HEIGHT = 53, COUNT = WIDTH * HEIGHT };
    static const unsigned int tile_logs[] = {3U, 4U, 5U, 6U};
    uint16_t original[COUNT];
    uint16_t restored[COUNT];
    uint8_t encoded[COUNT * 2U + 1024U];
    size_t tile_index;
    size_t encoded_size = 0U;

    fill_smooth(original, WIDTH, HEIGHT);
    for (tile_index = 0U;
        tile_index < sizeof(tile_logs) / sizeof(tile_logs[0]);
        ++tile_index) {
        CHECK(tors_r12a_encode_with_tile_log2(original, WIDTH, HEIGHT,
            tile_logs[tile_index], encoded, sizeof(encoded),
            &encoded_size) == TORS_R12A_OK);
        CHECK(encoded[5] == tile_logs[tile_index]);
        CHECK(tors_r12a_decode(encoded, encoded_size, WIDTH, HEIGHT,
            restored, COUNT) == TORS_R12A_OK);
        CHECK(memcmp(original, restored, sizeof(original)) == 0);
    }

    CHECK(tors_r12a_encode_with_tile_log2(original, WIDTH, HEIGHT, 2U,
        encoded, sizeof(encoded), &encoded_size) == TORS_R12A_INVALID_ARGUMENT);
    CHECK(tors_r12a_encode_with_tile_log2(original, WIDTH, HEIGHT, 7U,
        encoded, sizeof(encoded), &encoded_size) == TORS_R12A_INVALID_ARGUMENT);
    CHECK(tors_r12a_encode(original, WIDTH, HEIGHT, encoded,
        sizeof(encoded), &encoded_size) == TORS_R12A_OK);
    CHECK(encoded[5] == 4U);
    encoded[5] = 2U;
    CHECK(tors_r12a_decode(encoded, encoded_size, WIDTH, HEIGHT,
        restored, COUNT) == TORS_R12A_CORRUPT_STREAM);
    encoded[5] = 7U;
    CHECK(tors_r12a_decode(encoded, encoded_size, WIDTH, HEIGHT,
        restored, COUNT) == TORS_R12A_CORRUPT_STREAM);
}

int main(void) {
    test_smooth_round_trip_and_reduction();
    test_tile_size_sweep_round_trip();
    test_big_endian_packed_12bit();
    test_noise_uses_raw_fallback();
    test_small_and_partial_tiles();
    test_rejects_bad_inputs_and_streams();

    if (failures != 0) {
        fprintf(stderr, "%d TORS-R12A test(s) failed.\n", failures);
        return EXIT_FAILURE;
    }
    puts("All TORS-R12A tests passed.");
    return EXIT_SUCCESS;
}
