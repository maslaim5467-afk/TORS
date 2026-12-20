#include "tors/tors_jp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static void test_round_trip(void) {
    const uint8_t meta[] = {0x01, 0x03, 0x00, 'E', 'X', 'I', 'F'};
    const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xdb, 0x00, 0x02, 0xff, 0xd9};
    uint8_t packed[128], meta_out[32], jpeg_out[32];
    size_t packed_size = 0U, meta_size = 0U, jpeg_size = 0U;
    CHECK(tors_jp_pack(meta, sizeof meta, jpeg, sizeof jpeg,
                       packed, sizeof packed, &packed_size) == TORS_JP_OK);
    CHECK(packed_size == TORS_JP_HEADER_SIZE + sizeof meta + sizeof jpeg);
    CHECK(tors_jp_unpack(packed, packed_size, meta_out, sizeof meta_out, &meta_size,
                         jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_OK);
    CHECK(meta_size == sizeof meta && memcmp(meta, meta_out, sizeof meta) == 0);
    CHECK(jpeg_size == sizeof jpeg && memcmp(jpeg, jpeg_out, sizeof jpeg) == 0);
}

static void test_truncated_and_trailing(void) {
    const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
    uint8_t packed[64], meta_out[8], jpeg_out[8];
    size_t packed_size = 0U, meta_size = 0U, jpeg_size = 0U;
    CHECK(tors_jp_pack(NULL, 0U, jpeg, sizeof jpeg, packed, sizeof packed, &packed_size) == TORS_JP_OK);
    CHECK(tors_jp_unpack(packed, packed_size - 1U, NULL, 0U, &meta_size,
                         jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_CORRUPT_CONTAINER);
    packed[packed_size] = 0U;
    CHECK(tors_jp_unpack(packed, packed_size + 1U, meta_out, sizeof meta_out, &meta_size,
                         jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_CORRUPT_CONTAINER);
}

static void test_capacity_and_magic(void) {
    const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
    uint8_t packed[64], out[8];
    size_t packed_size = 0U, meta_size = 0U, jpeg_size = 0U;
    CHECK(tors_jp_pack(NULL, 0U, jpeg, sizeof jpeg, packed, 10U, &packed_size) == TORS_JP_BUFFER_TOO_SMALL);
    CHECK(tors_jp_pack(NULL, 0U, jpeg, sizeof jpeg, packed, sizeof packed, &packed_size) == TORS_JP_OK);
    packed[0] = 'X';
    CHECK(tors_jp_unpack(packed, packed_size, NULL, 0U, &meta_size,
                         out, sizeof out, &jpeg_size) == TORS_JP_CORRUPT_CONTAINER);
}

int main(void) {
    test_round_trip();
    test_truncated_and_trailing();
    test_capacity_and_magic();
    if (failures != 0) {
        fprintf(stderr, "%d TORS-JP test(s) failed.\n", failures);
        return EXIT_FAILURE;
    }
    puts("All TORS-JP tests passed.");
    return EXIT_SUCCESS;
}
