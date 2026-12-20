#ifndef TORS_JP_H
#define TORS_JP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TORS_JP_HEADER_SIZE 28U
#define TORS_JP_VERSION 1U

typedef enum tors_jp_status {
    TORS_JP_OK = 0,
    TORS_JP_INVALID_ARGUMENT = 1,
    TORS_JP_BUFFER_TOO_SMALL = 2,
    TORS_JP_CORRUPT_CONTAINER = 3,
    TORS_JP_SIZE_OVERFLOW = 4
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

#ifdef __cplusplus
}
#endif

#endif
