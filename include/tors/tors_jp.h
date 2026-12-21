#ifndef TORS_JP_H
#define TORS_JP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TORS_JP_HEADER_SIZE 28U
#define TORS_JP_VERSION 1U
#define TORS_JP_TLV_HEADER_SIZE 6U

typedef enum tors_jp_status {
    TORS_JP_OK = 0,
    TORS_JP_INVALID_ARGUMENT = 1,
    TORS_JP_BUFFER_TOO_SMALL = 2,
    TORS_JP_CORRUPT_CONTAINER = 3,
    TORS_JP_SIZE_OVERFLOW = 4,
    TORS_JP_END_OF_METADATA = 5
} tors_jp_status;

/*
 * TORS-JP v0.1 envelope.
 * Metadata is an opaque byte section; payload is the exact original JPEG
 * byte stream. Both sections are stored uncompressed and length-delimited.
 * Integer fields are little-endian. No JPEG bytes are discarded or rewritten.
 */
tors_jp_status tors_jp_pack(
    const uint8_t *metadata, size_t metadata_size,
    const uint8_t *jpeg, size_t jpeg_size,
    uint8_t *output, size_t output_capacity, size_t *output_size
);

tors_jp_status tors_jp_unpack(
    const uint8_t *container, size_t container_size,
    uint8_t *metadata, size_t metadata_capacity, size_t *metadata_size,
    uint8_t *jpeg, size_t jpeg_capacity, size_t *jpeg_size
);

/*
 * Metadata TLV utility. A record is:
 *   type: 2-byte unsigned little-endian value (zero is reserved)
 *   length: 4-byte unsigned little-endian value
 *   value: exactly 'length' bytes
 *
 * Duplicate and unknown nonzero types are allowed. Record order is preserved.
 * These functions do not assign semantic meaning to type identifiers.
 */
tors_jp_status tors_jp_tlv_write(
    uint16_t type,
    const uint8_t *value, size_t value_size,
    uint8_t *output, size_t output_capacity, size_t *written
);

/*
 * Reads the record at *offset without copying its value. On success, value
 * points into 'metadata' and *offset advances past the record. Returns
 * TORS_JP_END_OF_METADATA when *offset equals metadata_size.
 * A malformed/truncated record returns TORS_JP_CORRUPT_CONTAINER.
 */
tors_jp_status tors_jp_tlv_next(
    const uint8_t *metadata, size_t metadata_size, size_t *offset,
    uint16_t *type, const uint8_t **value, size_t *value_size
);

#ifdef __cplusplus
}
#endif

#endif
