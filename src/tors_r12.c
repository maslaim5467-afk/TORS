#include "tors/tors_r12.h"

#include <stdint.h>

#define TORS_R12_MAX_SAMPLE UINT16_C(4095)

static int dimensions_valid(size_t width, size_t height, size_t *count) {
    if (width == 0U || height == 0U || count == NULL || width > SIZE_MAX / height) {
        return 0;
    }
    *count = width * height;
    return 1;
}

/*
 * x-2/y-2 neighbors have the same Bayer parity as the current sample.
 * The median edge predictor is reversible because the decoder has already
 * reconstructed every referenced neighbor in raster order.
 */
static uint16_t predict_sample(
    const uint16_t *samples,
    size_t x,
    size_t y,
    size_t width
) {
    const int has_left = x >= 2U;
    const int has_up = y >= 2U;
    uint16_t left = 0U;
    uint16_t up = 0U;
    uint16_t upper_left = 0U;

    if (has_left) {
        left = samples[y * width + x - 2U];
    }
    if (has_up) {
        up = samples[(y - 2U) * width + x];
    }
    if (has_left && has_up) {
        upper_left = samples[(y - 2U) * width + x - 2U];
        if (upper_left >= (left > up ? left : up)) {
            return left < up ? left : up;
        }
        if (upper_left <= (left < up ? left : up)) {
            return left > up ? left : up;
        }
        return (uint16_t)((int)left + (int)up - (int)upper_left);
    }
    if (has_left) {
        return left;
    }
    if (has_up) {
        return up;
    }
    return 0U;
}

static uint32_t zigzag_encode(int32_t value) {
    if (value >= 0) {
        return (uint32_t)value * 2U;
    }
    return (uint32_t)(-value) * 2U - 1U;
}

static int32_t zigzag_decode(uint32_t value) {
    if ((value & 1U) == 0U) {
        return (int32_t)(value / 2U);
    }
    return -(int32_t)(value / 2U) - 1;
}

static size_t write_varint(uint32_t value, uint8_t *output) {
    size_t used = 0U;
    while (value >= 0x80U) {
        output[used++] = (uint8_t)((value & 0x7fU) | 0x80U);
        value >>= 7U;
    }
    output[used++] = (uint8_t)value;
    return used;
}

static int read_varint(
    const uint8_t *input,
    size_t input_size,
    size_t *offset,
    uint32_t *value
) {
    uint32_t result = 0U;
    unsigned int shift = 0U;

    while (*offset < input_size && shift <= 14U) {
        const uint8_t byte = input[(*offset)++];
        result |= (uint32_t)(byte & 0x7fU) << shift;
        if ((byte & 0x80U) == 0U) {
            *value = result;
            return 1;
        }
        shift += 7U;
    }
    return 0;
}

tors_r12_status tors_r12_encode(
    const uint16_t *samples,
    size_t width,
    size_t height,
    uint8_t *output,
    size_t output_capacity,
    size_t *output_size
) {
    size_t count;
    size_t offset = 0U;
    size_t y;

    if (samples == NULL || output == NULL || output_size == NULL ||
        !dimensions_valid(width, height, &count)) {
        return TORS_R12_INVALID_ARGUMENT;
    }
    *output_size = 0U;

    for (y = 0U; y < height; ++y) {
        size_t x;
        for (x = 0U; x < width; ++x) {
            const size_t index = y * width + x;
            const uint16_t sample = samples[index];
            uint32_t code;
            size_t needed;
            if (sample > TORS_R12_MAX_SAMPLE) {
                return TORS_R12_VALUE_OUT_OF_RANGE;
            }
            code = zigzag_encode((int32_t)sample -
                (int32_t)predict_sample(samples, x, y, width));
            needed = code < 0x80U ? 1U : 2U;
            if (offset > output_capacity || needed > output_capacity - offset) {
                return TORS_R12_BUFFER_TOO_SMALL;
            }
            offset += write_varint(code, output + offset);
        }
    }
    *output_size = offset;
    (void)count;
    return TORS_R12_OK;
}

tors_r12_status tors_r12_decode(
    const uint8_t *encoded,
    size_t encoded_size,
    size_t width,
    size_t height,
    uint16_t *samples,
    size_t sample_capacity
) {
    size_t count;
    size_t offset = 0U;
    size_t y;

    if (encoded == NULL || samples == NULL ||
        !dimensions_valid(width, height, &count)) {
        return TORS_R12_INVALID_ARGUMENT;
    }
    if (sample_capacity < count) {
        return TORS_R12_BUFFER_TOO_SMALL;
    }

    for (y = 0U; y < height; ++y) {
        size_t x;
        for (x = 0U; x < width; ++x) {
            const size_t index = y * width + x;
            uint32_t code;
            int32_t reconstructed;
            if (!read_varint(encoded, encoded_size, &offset, &code)) {
                return TORS_R12_CORRUPT_STREAM;
            }
            reconstructed = (int32_t)predict_sample(samples, x, y, width) +
                zigzag_decode(code);
            if (reconstructed < 0 ||
                reconstructed > (int32_t)TORS_R12_MAX_SAMPLE) {
                return TORS_R12_CORRUPT_STREAM;
            }
            samples[index] = (uint16_t)reconstructed;
        }
    }
    if (offset != encoded_size) {
        return TORS_R12_CORRUPT_STREAM;
    }
    return TORS_R12_OK;
}
