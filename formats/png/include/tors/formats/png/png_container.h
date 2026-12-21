#ifndef TORS_FORMATS_PNG_PNG_CONTAINER_H
#define TORS_FORMATS_PNG_PNG_CONTAINER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TORS_PNG_CONTAINER_HEADER_SIZE 36U

typedef enum tors_png_container_status {
    TORS_PNG_CONTAINER_OK = 0,
    TORS_PNG_CONTAINER_INVALID_ARGUMENT,
    TORS_PNG_CONTAINER_INVALID_PNG,
    TORS_PNG_CONTAINER_BAD_HEADER,
    TORS_PNG_CONTAINER_BAD_CHECKSUM,
    TORS_PNG_CONTAINER_UNSUPPORTED_CODEC,
    TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL,
    TORS_PNG_CONTAINER_SIZE_OVERFLOW,
    TORS_PNG_CONTAINER_OUT_OF_MEMORY,
    TORS_PNG_CONTAINER_COMPRESSION_ERROR
} tors_png_container_status;

typedef enum tors_png_container_codec {
    TORS_PNG_CONTAINER_CODEC_RAW = 0,
    TORS_PNG_CONTAINER_CODEC_GZIP = 1
} tors_png_container_codec;

typedef struct tors_png_container_report {
    tors_png_container_codec codec;
    uint64_t original_size;
    uint64_t payload_size;
    uint64_t container_size;
    uint32_t original_crc32;
} tors_png_container_report;

/*
 * Encode a structurally valid PNG into the version 1.0 TORS-PNG envelope.
 * GZIP is selected only when the compressed payload plus the complete
 * 36-byte envelope is smaller than the original PNG. Otherwise RAW is used.
 * A capacity of png_size + 36 bytes is sufficient for every accepted input.
 */
tors_png_container_status tors_png_container_encode(
    const uint8_t *png, size_t png_size,
    uint8_t *output, size_t output_capacity,
    size_t *required_output_bytes,
    tors_png_container_report *report);

/*
 * Decode a TORS-PNG v1.0 envelope to its exact original PNG byte stream.
 * Passing output=NULL and capacity=0 performs a size query and returns
 * TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL with required_output_bytes populated.
 */
tors_png_container_status tors_png_container_decode(
    const uint8_t *container, size_t container_size,
    uint8_t *output, size_t output_capacity,
    size_t *required_output_bytes,
    tors_png_container_report *report);

const char *tors_png_container_status_string(
    tors_png_container_status status);

#ifdef __cplusplus
}
#endif

#endif
