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

static void test_v1_backward_compatibility(void) {
    const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
    uint8_t legacy[TORS_JP_V1_HEADER_SIZE + sizeof jpeg] = {
        'T','O','R','S','J','P','0','1',
        1,0, 0,0,
        0,0,0,0,0,0,0,0,
        4,0,0,0,0,0,0,0
    };
    uint8_t jpeg_out[sizeof jpeg];
    size_t metadata_size = 99U, jpeg_size = 0U;
    memcpy(legacy + TORS_JP_V1_HEADER_SIZE, jpeg, sizeof jpeg);
    CHECK(tors_jp_unpack(legacy, sizeof legacy, NULL, 0U, &metadata_size,
                         jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_OK);
    CHECK(metadata_size == 0U);
    CHECK(jpeg_size == sizeof jpeg);
    CHECK(memcmp(jpeg, jpeg_out, sizeof jpeg) == 0);
}

static void test_v2_checksum_detects_corruption(void) {
    const uint8_t metadata[] = {0x10, 0x20, 0x30};
    const uint8_t jpeg[] = {0xff, 0xd8, 0x12, 0x34, 0xff, 0xd9};
    uint8_t packed[96], metadata_out[8], jpeg_out[16];
    size_t packed_size = 0U, metadata_size = 0U, jpeg_size = 0U;
    CHECK(tors_jp_pack(metadata, sizeof metadata, jpeg, sizeof jpeg,
                       packed, sizeof packed, &packed_size) == TORS_JP_OK);
    CHECK(packed[8] == 2U && packed[9] == 0U);
    CHECK(tors_jp_unpack(packed, packed_size, metadata_out, sizeof metadata_out,
                         &metadata_size, jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_OK);
    CHECK(metadata_size == sizeof metadata && memcmp(metadata, metadata_out, sizeof metadata) == 0);
    CHECK(jpeg_size == sizeof jpeg && memcmp(jpeg, jpeg_out, sizeof jpeg) == 0);

    packed[TORS_JP_HEADER_SIZE] ^= 0x01U;
    CHECK(tors_jp_unpack(packed, packed_size, metadata_out, sizeof metadata_out,
                         &metadata_size, jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_CORRUPT_CONTAINER);

    CHECK(tors_jp_pack(metadata, sizeof metadata, jpeg, sizeof jpeg,
                       packed, sizeof packed, &packed_size) == TORS_JP_OK);
    packed[packed_size - 1U] ^= 0x80U;
    CHECK(tors_jp_unpack(packed, packed_size, metadata_out, sizeof metadata_out,
                         &metadata_size, jpeg_out, sizeof jpeg_out, &jpeg_size) == TORS_JP_CORRUPT_CONTAINER);
}

static void test_tlv_write_and_iteration(void) {
    const uint8_t exif[] = {'E', 'X', 'I', 'F', 0x00, 0x01};
    uint8_t metadata[64];
    size_t used = 0U, written = 0U, offset = 0U, value_size = 0U;
    uint16_t type = 0U;
    const uint8_t *value = NULL;

    CHECK(tors_jp_tlv_write(0x1001U, exif, sizeof exif,
                            metadata, sizeof metadata, &written) == TORS_JP_OK);
    used += written;
    CHECK(tors_jp_tlv_write(0x9000U, NULL, 0U,
                            metadata + used, sizeof metadata - used, &written) == TORS_JP_OK);
    used += written;
    CHECK(tors_jp_tlv_write(0U, NULL, 0U,
                            metadata + used, sizeof metadata - used, &written) == TORS_JP_INVALID_ARGUMENT);

    CHECK(tors_jp_tlv_next(metadata, used, &offset, &type, &value, &value_size) == TORS_JP_OK);
    CHECK(type == 0x1001U && value_size == sizeof exif);
    CHECK(value != NULL && memcmp(value, exif, sizeof exif) == 0);
    CHECK(offset == TORS_JP_TLV_HEADER_SIZE + sizeof exif);

    CHECK(tors_jp_tlv_next(metadata, used, &offset, &type, &value, &value_size) == TORS_JP_OK);
    CHECK(type == 0x9000U && value_size == 0U);
    CHECK(offset == used);
    CHECK(tors_jp_tlv_next(metadata, used, &offset, &type, &value, &value_size) == TORS_JP_END_OF_METADATA);
}

static void test_tlv_rejects_malformed_records(void) {
    const uint8_t short_header[] = {0x01, 0x00, 0x01};
    const uint8_t short_value[] = {0x01, 0x00, 0x03, 0x00, 0x00, 0x00, 0xaa, 0xbb};
    const uint8_t zero_type[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t output[8];
    size_t offset = 0U, written = 99U, value_size = 0U;
    uint16_t type = 0U;
    const uint8_t *value = NULL;

    CHECK(tors_jp_tlv_next(short_header, sizeof short_header, &offset,
                           &type, &value, &value_size) == TORS_JP_CORRUPT_CONTAINER);
    offset = 0U;
    CHECK(tors_jp_tlv_next(short_value, sizeof short_value, &offset,
                           &type, &value, &value_size) == TORS_JP_CORRUPT_CONTAINER);
    offset = 0U;
    CHECK(tors_jp_tlv_next(zero_type, sizeof zero_type, &offset,
                           &type, &value, &value_size) == TORS_JP_CORRUPT_CONTAINER);
    offset = 1U;
    CHECK(tors_jp_tlv_next(short_header, sizeof short_header, &offset,
                           &type, &value, &value_size) == TORS_JP_CORRUPT_CONTAINER);
    CHECK(tors_jp_tlv_write(1U, output, sizeof output,
                            output, 2U, &written) == TORS_JP_BUFFER_TOO_SMALL);
    CHECK(written == 0U);
}

int main(void) {
    test_round_trip();
    test_truncated_and_trailing();
    test_capacity_and_magic();
    test_v1_backward_compatibility();
    test_v2_checksum_detects_corruption();
    test_tlv_write_and_iteration();
    test_tlv_rejects_malformed_records();
    if (failures != 0) {
        fprintf(stderr, "%d TORS-JP test(s) failed.\n", failures);
        return EXIT_FAILURE;
    }
    puts("All TORS-JP tests passed.");
    return EXIT_SUCCESS;
}
