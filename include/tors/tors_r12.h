#ifndef TORS_R12_H
#define TORS_R12_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum tors_r12_status {
    TORS_R12_OK = 0,
    TORS_R12_INVALID_ARGUMENT = 1,
    TORS_R12_BUFFER_TOO_SMALL = 2,
    TORS_R12_CORRUPT_STREAM = 3,
    TORS_R12_VALUE_OUT_OF_RANGE = 4
} tors_r12_status;

/*
 * Reversible predictor-residual transform for 12-bit Bayer samples.
 * Input is one uint16_t sample per pixel, row-major. The four Bayer
 * parity planes are predicted independently using a median edge predictor.
 * Residuals are ZigZag-mapped and encoded as unsigned variable-length integers.
 *
 * This prototype is a transform, not a complete container or entropy codec.
 */
tors_r12_status tors_r12_encode(
    const uint16_t *samples,
    size_t width,
    size_t height,
    uint8_t *output,
    size_t output_capacity,
    size_t *output_size
);

/* Reconstruct the exact 12-bit sample values from tors_r12_encode output. */
tors_r12_status tors_r12_decode(
    const uint8_t *encoded,
    size_t encoded_size,
    size_t width,
    size_t height,
    uint16_t *samples,
    size_t sample_capacity
);

#ifdef __cplusplus
}
#endif

#endif
