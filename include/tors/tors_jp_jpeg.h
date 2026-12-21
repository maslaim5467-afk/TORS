#ifndef TORS_JP_JPEG_H
#define TORS_JP_JPEG_H

#include "tors/tors_jp.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TORS_JP_TLV_JPEG_MARKER 0x0001U

/*
 * Remove APP0-APP15 and COM segments. Each metadata TLV value is an
 * 8-byte little-endian insertion offset followed by the exact original
 * marker bytes, including repeated 0xFF fill bytes. No allocation occurs.
 */
tors_jp_status tors_jp_jpeg_extract(
    const uint8_t *jpeg, size_t jpeg_size,
    uint8_t *stripped, size_t stripped_capacity, size_t *stripped_size,
    uint8_t *metadata_tlv, size_t metadata_capacity, size_t *metadata_size
);

/* Restore marker records at their offsets; reject malformed or unordered TLV. */
tors_jp_status tors_jp_jpeg_restore(
    const uint8_t *stripped, size_t stripped_size,
    const uint8_t *metadata_tlv, size_t metadata_size,
    uint8_t *jpeg, size_t jpeg_capacity, size_t *jpeg_size
);

#ifdef __cplusplus
}
#endif

#endif
