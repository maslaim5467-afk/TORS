#include "tors/tors_r12.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\\n", __FILE__, __LINE__, #condition); \
        failures++; \
    } \
} while (0)

static int failures = 0;

static void test_round_trip(void) {
    const uint16_t original[] = {
        100U, 120U, 300U, 320U, 110U, 130U, 310U, 330U,
        101U, 121U, 301U, 321U, 111U, 131U, 311U, 331U,
        102U, 122U, 302U, 322U, 112U, 132U, 312U, 332U,
        103U, 123U, 303U, 323U, 113U, 133U, 313U, 333U
    };
    uint16_t restored[sizeof(original) / sizeof(original[0])] = {0U};
    uint8_t encoded[sizeof(original) / sizeof(original[0]) * 2U];
    size_t encoded_size = 0U;
    size_t i;

    CHECK(tors_r12_encode(original, 8U, 4U, encoded, sizeof(encoded),
        &encoded_size) == TORS_R12_OK);
    CHECK(encoded_size > 0U);
    CHECK(tors_r12_decode(encoded, encoded_size, 8U, 4U, restored,
        sizeof(restored) / sizeof(restored[0])) == TORS_R12_OK);
    for (i = 0U; i < sizeof(original) / sizeof(original[0]); ++i) {
        CHECK(restored[i] == original[i]);
    }
}

static void test_rejects_out_of_range(void) {
    const uint16_t invalid[] = {0U, 4096U};
    uint8_t encoded[4];
    size_t encoded_size = 0U;

    CHECK(tors_r12_encode(invalid, 2U, 1U, encoded, sizeof(encoded),
        &encoded_size) == TORS_R12_VALUE_OUT_OF_RANGE);
}

static void test_rejects_truncated_stream(void) {
    const uint8_t truncated[] = {0U};
    uint16_t restored[2] = {0U, 0U};

    CHECK(tors_r12_decode(truncated, sizeof(truncated), 2U, 1U, restored,
        2U) == TORS_R12_CORRUPT_STREAM);
}

int main(void) {
    test_round_trip();
    test_rejects_out_of_range();
    test_rejects_truncated_stream();

    if (failures != 0) {
        fprintf(stderr, "%d TORS-R12 test(s) failed.\\n", failures);
        return EXIT_FAILURE;
    }
    puts("All TORS-R12 tests passed.");
    return EXIT_SUCCESS;
}
