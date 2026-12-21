#ifndef TORS_R12A_H
#define TORS_R12A_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum tors_r12a_status {
    TORS_R12A_OK = 0,
    TORS_R12A_INVALID_ARGUMENT = 1,
    TORS_R12A_BUFFER_TOO_SMALL = 2,
    TORS_R12A_CORRUPT_STREAM = 3,
    TORS_R12A_VALUE_OUT_OF_RANGE = 4
} tors_r12a_status;

/*
 * TORS-R12A v1: adaptive block predictor + signed residual + Rice coding.
 *
 * Input is one unpacked uint16_t sample per pixel, row-major, with values
 * limited to 0..4095. Blocks default to 16x16; the extended encoder supports 8x8, 16x16, 32x32, and 64x64 (partial edge blocks are supported).
 * Each block independently selects one of four reversible predictors and a
 * Rice parameter. If Rice coding is not smaller than packed 12-bit samples
 * for that block, the block is stored as packed 12-bit values instead.
 *
 * The stream has a 16-byte header. Width and height are also supplied to the
 * decoder and must match the header. All multi-byte header fields are LE.
 * The API uses caller-owned buffers and performs no dynamic allocation.
 *
 * This is a research codec prototype. Callers must compare the complete
 * encoded_size with the original packed representation and retain the
 * original when the candidate is not smaller.
 */
tors_r12a_status tors_r12a_encode(
    const uint16_t *samples,
    size_t width,
    size_t height,
    uint8_t *output,
    size_t output_capacity,
    size_t *output_size
);

/*
 * Extended encoder. tile_log2 selects a square block size of 2^tile_log2
 * pixels. Supported values are 3..6 (8, 16, 32, or 64).
 */
tors_r12a_status tors_r12a_encode_with_tile_log2(
    const uint16_t *samples,
    size_t width,
    size_t height,
    unsigned int tile_log2,
    uint8_t *output,
    size_t output_capacity,
    size_t *output_size
);

tors_r12a_status tors_r12a_decode(
    const uint8_t *encoded,
    size_t encoded_size,
    size_t width,
    size_t height,
    uint16_t *samples,
    size_t sample_capacity
);

/* Big-endian packed 12-bit pairs: three bytes encode two samples. */
tors_r12a_status tors_r12a_unpack_12be(
    const uint8_t *packed, size_t packed_size,
    uint16_t *samples, size_t sample_capacity, size_t sample_count
);
tors_r12a_status tors_r12a_pack_12be(
    const uint16_t *samples, size_t sample_count,
    uint8_t *packed, size_t packed_capacity, size_t *packed_size
);

#ifdef __cplusplus
}
#endif

#endif
