#include "tors/tors_jp_jpeg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static const uint8_t sample_jpeg[] = {
    0xff, 0xd8,
    0xff, 0xff, 0xe0, 0x00, 0x04, 'J', 'F',
    0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3f, 0x00,
    0x11, 0xff, 0x00, 0x22, 0xff, 0xd0, 0x33,
    0xff, 0xfe, 0x00, 0x03, 'C',
    0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3f, 0x00,
    0x44, 0xff, 0xd9
};

static void test_exact_extract_restore(void) {
    uint8_t stripped[sizeof sample_jpeg];
    uint8_t metadata[sizeof sample_jpeg * 2U];
    uint8_t restored[sizeof sample_jpeg];
    size_t stripped_size = 0U, metadata_size = 0U, restored_size = 0U;
    size_t offset = 0U, value_size = 0U;
    uint16_t type = 0U;
    const uint8_t *value = NULL;
    unsigned records = 0U;
    tors_jp_status status;

    status = tors_jp_jpeg_extract(sample_jpeg, sizeof sample_jpeg,
                                  stripped, sizeof stripped, &stripped_size,
                                  metadata, sizeof metadata, &metadata_size);
    CHECK(status == TORS_JP_OK);
    CHECK(stripped_size < sizeof sample_jpeg);
    CHECK(metadata_size > 0U);

    while (tors_jp_tlv_next(metadata, metadata_size, &offset,
                            &type, &value, &value_size) == TORS_JP_OK) {
        CHECK(type == TORS_JP_TLV_JPEG_MARKER);
        CHECK(value_size >= 12U);
        if (records == 0U) {
            CHECK(value_size >= 15U);
            CHECK(value[8] == 0xffU && value[9] == 0xffU && value[10] == 0xe0U);
        } else if (records == 1U) {
            CHECK(value[8] == 0xffU && value[9] == 0xfeU);
        }
        ++records;
    }
    CHECK(records == 2U);

    CHECK(tors_jp_jpeg_restore(stripped, stripped_size, metadata, metadata_size,
                               restored, sizeof restored, &restored_size) == TORS_JP_OK);
    CHECK(restored_size == sizeof sample_jpeg);
    CHECK(memcmp(restored, sample_jpeg, sizeof sample_jpeg) == 0);
}

static void test_invalid_jpeg_and_small_buffers(void) {
    const uint8_t truncated[] = {
        0xff, 0xd8, 0xff, 0xe0, 0x00, 0x06, 'X', 0xff, 0xd9
    };
    uint8_t stripped[sizeof sample_jpeg], metadata[sizeof sample_jpeg * 2U];
    size_t stripped_size = 0U, metadata_size = 0U;

    CHECK(tors_jp_jpeg_extract(truncated, sizeof truncated,
                               stripped, sizeof stripped, &stripped_size,
                               metadata, sizeof metadata, &metadata_size) == TORS_JP_INVALID_JPEG);
    CHECK(tors_jp_jpeg_extract(sample_jpeg, sizeof sample_jpeg,
                               stripped, 1U, &stripped_size,
                               metadata, sizeof metadata, &metadata_size) == TORS_JP_BUFFER_TOO_SMALL);
}

static void test_restore_rejects_invalid_offset(void) {
    uint8_t stripped[sizeof sample_jpeg];
    uint8_t metadata[sizeof sample_jpeg * 2U];
    uint8_t restored[sizeof sample_jpeg * 2U];
    size_t stripped_size = 0U, metadata_size = 0U, restored_size = 0U;

    CHECK(tors_jp_jpeg_extract(sample_jpeg, sizeof sample_jpeg,
                               stripped, sizeof stripped, &stripped_size,
                               metadata, sizeof metadata, &metadata_size) == TORS_JP_OK);
    metadata[6] = 0xffU;
    CHECK(tors_jp_jpeg_restore(stripped, stripped_size, metadata, metadata_size,
                               restored, sizeof restored, &restored_size) == TORS_JP_CORRUPT_CONTAINER);
}

int main(void) {
    test_exact_extract_restore();
    test_invalid_jpeg_and_small_buffers();
    test_restore_rejects_invalid_offset();
    if (failures != 0) {
        fprintf(stderr, "%d TORS-JP JPEG test(s) failed.\n", failures);
        return EXIT_FAILURE;
    }
    puts("All TORS-JP JPEG tests passed.");
    return EXIT_SUCCESS;
}
