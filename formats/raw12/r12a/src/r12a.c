#include "tors/formats/raw12/r12a.h"

#include <limits.h>
#include <stdint.h>

#define R12A_HEADER_SIZE 16U
#define R12A_DEFAULT_TILE_LOG2 4U
#define R12A_MIN_TILE_LOG2 3U
#define R12A_MAX_TILE_LOG2 6U
#define R12A_MAX_SAMPLE 4095U
#define R12A_MAX_ZIGZAG 8190U

typedef struct bit_writer {
    uint8_t *data;
    size_t capacity;
    size_t bit_count;
} bit_writer;

typedef struct bit_reader {
    const uint8_t *data;
    size_t size;
    size_t bit_count;
} bit_reader;

static int dimensions_valid(size_t width, size_t height, size_t *count) {
    if (width == 0U || height == 0U || count == NULL ||
        width > (size_t)UINT32_MAX || height > (size_t)UINT32_MAX ||
        width > SIZE_MAX / height) {
        return 0;
    }
    *count = width * height;
    return 1;
}

static void write_u32le(uint8_t *destination, uint32_t value) {
    destination[0] = (uint8_t)value;
    destination[1] = (uint8_t)(value >> 8U);
    destination[2] = (uint8_t)(value >> 16U);
    destination[3] = (uint8_t)(value >> 24U);
}

static uint32_t read_u32le(const uint8_t *source) {
    return (uint32_t)source[0] |
        ((uint32_t)source[1] << 8U) |
        ((uint32_t)source[2] << 16U) |
        ((uint32_t)source[3] << 24U);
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

/*
 * Modes 1..4 operate only on same-Bayer-parity neighbours. Missing neighbours
 * at image boundaries fall back to the available neighbour, or zero.
 */
static uint16_t predict_sample(
    const uint16_t *samples,
    size_t x,
    size_t y,
    size_t width,
    unsigned int mode
) {
    const int has_left = x >= 2U;
    const int has_up = y >= 2U;
    const uint16_t left = has_left ? samples[y * width + x - 2U] : 0U;
    const uint16_t up = has_up ? samples[(y - 2U) * width + x] : 0U;

    if (mode == 1U) {
        return has_left ? left : (has_up ? up : 0U);
    }
    if (mode == 2U) {
        return has_up ? up : (has_left ? left : 0U);
    }
    if (mode == 3U) {
        if (has_left && has_up) {
            return (uint16_t)(((uint32_t)left + (uint32_t)up + 1U) / 2U);
        }
        return has_left ? left : (has_up ? up : 0U);
    }
    if (mode == 4U) {
        if (has_left && has_up) {
            const uint16_t upper_left =
                samples[(y - 2U) * width + x - 2U];
            const uint16_t maximum = left > up ? left : up;
            const uint16_t minimum = left < up ? left : up;

            if (upper_left >= maximum) {
                return minimum;
            }
            if (upper_left <= minimum) {
                return maximum;
            }
            return (uint16_t)((int32_t)left + (int32_t)up -
                (int32_t)upper_left);
        }
        return has_left ? left : (has_up ? up : 0U);
    }
    return 0U;
}

static size_t rice_code_bits(uint32_t value, unsigned int parameter) {
    return (size_t)(value >> parameter) + 1U + (size_t)parameter;
}

static int write_bit(bit_writer *writer, unsigned int bit) {
    const size_t byte_index = writer->bit_count / 8U;
    const unsigned int bit_index = (unsigned int)(writer->bit_count % 8U);

    if (byte_index >= writer->capacity) {
        return 0;
    }
    if (bit_index == 0U) {
        writer->data[byte_index] = 0U;
    }
    if (bit != 0U) {
        writer->data[byte_index] |= (uint8_t)(1U << (7U - bit_index));
    }
    writer->bit_count++;
    return 1;
}

static int write_bits(
    bit_writer *writer,
    uint32_t value,
    unsigned int bit_count
) {
    unsigned int bit;

    for (bit = bit_count; bit > 0U; --bit) {
        if (!write_bit(writer, (unsigned int)((value >> (bit - 1U)) & 1U))) {
            return 0;
        }
    }
    return 1;
}

static int write_rice(
    bit_writer *writer,
    uint32_t value,
    unsigned int parameter
) {
    uint32_t quotient = value >> parameter;
    uint32_t remainder_mask =
        parameter == 0U ? 0U : ((UINT32_C(1) << parameter) - 1U);
    uint32_t remainder = value & remainder_mask;

    while (quotient > 0U) {
        if (!write_bit(writer, 0U)) {
            return 0;
        }
        quotient--;
    }
    if (!write_bit(writer, 1U)) {
        return 0;
    }
    return write_bits(writer, remainder, parameter);
}

static int read_bit(bit_reader *reader, unsigned int *bit) {
    const size_t byte_index = reader->bit_count / 8U;
    const unsigned int bit_index = (unsigned int)(reader->bit_count % 8U);

    if (byte_index >= reader->size) {
        return 0;
    }
    *bit = (unsigned int)((reader->data[byte_index] >>
        (7U - bit_index)) & 1U);
    reader->bit_count++;
    return 1;
}

static int read_bits(
    bit_reader *reader,
    unsigned int bit_count,
    uint32_t *value
) {
    uint32_t result = 0U;
    unsigned int i;

    for (i = 0U; i < bit_count; ++i) {
        unsigned int bit;
        if (!read_bit(reader, &bit)) {
            return 0;
        }
        result = (result << 1U) | (uint32_t)bit;
    }
    *value = result;
    return 1;
}

static int read_rice(
    bit_reader *reader,
    unsigned int parameter,
    uint32_t *value
) {
    uint32_t quotient = 0U;
    uint32_t remainder = 0U;
    unsigned int bit;
    const uint32_t maximum_quotient = R12A_MAX_ZIGZAG >> parameter;

    for (;;) {
        if (!read_bit(reader, &bit)) {
            return 0;
        }
        if (bit != 0U) {
            break;
        }
        if (quotient >= maximum_quotient) {
            return 0;
        }
        quotient++;
    }
    if (!read_bits(reader, parameter, &remainder)) {
        return 0;
    }
    *value = (quotient << parameter) | remainder;
    return *value <= R12A_MAX_ZIGZAG;
}

/* Verify zero padding and advance to the next byte boundary. */
static int finish_bit_reader(
    const bit_reader *reader,
    size_t start_offset,
    size_t *next_offset
) {
    const size_t used_bytes = (reader->bit_count + 7U) / 8U;
    const unsigned int used_in_last =
        (unsigned int)(reader->bit_count % 8U);

    if (used_bytes > reader->size) {
        return 0;
    }
    if (used_in_last != 0U) {
        const unsigned int unused = 8U - used_in_last;
        const uint8_t mask = (uint8_t)((1U << unused) - 1U);
        if ((reader->data[used_bytes - 1U] & mask) != 0U) {
            return 0;
        }
    }
    if (start_offset > SIZE_MAX - used_bytes) {
        return 0;
    }
    *next_offset = start_offset + used_bytes;
    return 1;
}

static void choose_block_coding(
    const uint16_t *samples,
    size_t width,
    size_t x0,
    size_t y0,
    size_t block_width,
    size_t block_height,
    unsigned int *selected_mode,
    unsigned int *selected_parameter,
    size_t *selected_bits
) {
    const size_t sample_count = block_width * block_height;
    size_t best_payload_bytes = (sample_count * 12U + 7U) / 8U;
    unsigned int best_mode = 0U;
    unsigned int best_parameter = 0U;
    size_t best_bits = sample_count * 12U;
    unsigned int mode;

    for (mode = 1U; mode <= 4U; ++mode) {
        unsigned int parameter;
        for (parameter = 0U; parameter <= 13U; ++parameter) {
            size_t bits = 0U;
            size_t y;
            for (y = y0; y < y0 + block_height; ++y) {
                size_t x;
                for (x = x0; x < x0 + block_width; ++x) {
                    const int32_t residual = (int32_t)samples[y * width + x] -
                        (int32_t)predict_sample(samples, x, y, width, mode);
                    bits += rice_code_bits(zigzag_encode(residual), parameter);
                }
            }
            if ((bits + 7U) / 8U < best_payload_bytes) {
                best_payload_bytes = (bits + 7U) / 8U;
                best_mode = mode;
                best_parameter = parameter;
                best_bits = bits;
            }
        }
    }

    *selected_mode = best_mode;
    *selected_parameter = best_parameter;
    *selected_bits = best_bits;
}

tors_r12a_status tors_r12a_encode_with_tile_log2(
    const uint16_t *samples,
    size_t width,
    size_t height,
    unsigned int tile_log2,
    uint8_t *output,
    size_t output_capacity,
    size_t *output_size
) {
    size_t count;
    size_t i;
    size_t offset = R12A_HEADER_SIZE;
    size_t y0;
    size_t tile_size;

    if (samples == NULL || output == NULL || output_size == NULL ||
        !dimensions_valid(width, height, &count) ||
        tile_log2 < R12A_MIN_TILE_LOG2 ||
        tile_log2 > R12A_MAX_TILE_LOG2) {
        return TORS_R12A_INVALID_ARGUMENT;
    }
    tile_size = (size_t)1U << tile_log2;
    *output_size = 0U;
    for (i = 0U; i < count; ++i) {
        if (samples[i] > R12A_MAX_SAMPLE) {
            return TORS_R12A_VALUE_OUT_OF_RANGE;
        }
    }
    if (output_capacity < R12A_HEADER_SIZE) {
        return TORS_R12A_BUFFER_TOO_SMALL;
    }

    output[0] = (uint8_t)'T';
    output[1] = (uint8_t)'R';
    output[2] = (uint8_t)'1';
    output[3] = (uint8_t)'2';
    output[4] = 1U;
    output[5] = (uint8_t)tile_log2;
    output[6] = 0U;
    output[7] = 0U;
    write_u32le(output + 8U, (uint32_t)width);
    write_u32le(output + 12U, (uint32_t)height);

    for (y0 = 0U; y0 < height; y0 += tile_size) {
        size_t x0;
        const size_t block_height =
            height - y0 < tile_size ? height - y0 : tile_size;
        for (x0 = 0U; x0 < width; x0 += tile_size) {
            const size_t block_width =
                width - x0 < tile_size ? width - x0 : tile_size;
            unsigned int mode;
            unsigned int parameter;
            size_t payload_bits;
            size_t needed;
            bit_writer writer;
            size_t y;

            choose_block_coding(samples, width, x0, y0, block_width,
                block_height, &mode, &parameter, &payload_bits);
            needed = 1U + (payload_bits + 7U) / 8U;
            if (offset > output_capacity ||
                needed > output_capacity - offset) {
                return TORS_R12A_BUFFER_TOO_SMALL;
            }

            output[offset++] = (uint8_t)((mode << 4U) | parameter);
            writer.data = output + offset;
            writer.capacity = output_capacity - offset;
            writer.bit_count = 0U;

            for (y = y0; y < y0 + block_height; ++y) {
                size_t x;
                for (x = x0; x < x0 + block_width; ++x) {
                    if (mode == 0U) {
                        if (!write_bits(&writer,
                            (uint32_t)samples[y * width + x], 12U)) {
                            return TORS_R12A_BUFFER_TOO_SMALL;
                        }
                    } else {
                        const int32_t residual =
                            (int32_t)samples[y * width + x] -
                            (int32_t)predict_sample(samples, x, y, width, mode);
                        if (!write_rice(&writer, zigzag_encode(residual),
                            parameter)) {
                            return TORS_R12A_BUFFER_TOO_SMALL;
                        }
                    }
                }
            }
            offset += (writer.bit_count + 7U) / 8U;
        }
    }

    *output_size = offset;
    return TORS_R12A_OK;
}

tors_r12a_status tors_r12a_encode(
    const uint16_t *samples,
    size_t width,
    size_t height,
    uint8_t *output,
    size_t output_capacity,
    size_t *output_size
) {
    return tors_r12a_encode_with_tile_log2(samples, width, height,
        R12A_DEFAULT_TILE_LOG2, output, output_capacity, output_size);
}

tors_r12a_status tors_r12a_decode(
    const uint8_t *encoded,
    size_t encoded_size,
    size_t width,
    size_t height,
    uint16_t *samples,
    size_t sample_capacity
) {
    size_t count;
    size_t offset = R12A_HEADER_SIZE;
    size_t y0;
    size_t tile_size;

    if (encoded == NULL || samples == NULL ||
        !dimensions_valid(width, height, &count)) {
        return TORS_R12A_INVALID_ARGUMENT;
    }
    if (sample_capacity < count) {
        return TORS_R12A_BUFFER_TOO_SMALL;
    }
    if (encoded_size < R12A_HEADER_SIZE ||
        encoded[0] != (uint8_t)'T' || encoded[1] != (uint8_t)'R' ||
        encoded[2] != (uint8_t)'1' || encoded[3] != (uint8_t)'2' ||
        encoded[4] != 1U || encoded[5] < R12A_MIN_TILE_LOG2 ||
        encoded[5] > R12A_MAX_TILE_LOG2 ||
        encoded[6] != 0U || encoded[7] != 0U ||
        read_u32le(encoded + 8U) != (uint32_t)width ||
        read_u32le(encoded + 12U) != (uint32_t)height) {
        return TORS_R12A_CORRUPT_STREAM;
    }

    tile_size = (size_t)1U << encoded[5];
    for (y0 = 0U; y0 < height; y0 += tile_size) {
        size_t x0;
        const size_t block_height =
            height - y0 < tile_size ? height - y0 : tile_size;
        for (x0 = 0U; x0 < width; x0 += tile_size) {
            const size_t block_width =
                width - x0 < tile_size ? width - x0 : tile_size;
            unsigned int mode;
            unsigned int parameter;
            size_t start_offset;
            bit_reader reader;
            size_t y;

            if (offset >= encoded_size) {
                return TORS_R12A_CORRUPT_STREAM;
            }
            mode = (unsigned int)(encoded[offset] >> 4U);
            parameter = (unsigned int)(encoded[offset] & 0x0fU);
            offset++;
            if (mode > 4U || (mode == 0U && parameter != 0U) ||
                (mode != 0U && parameter > 13U)) {
                return TORS_R12A_CORRUPT_STREAM;
            }

            start_offset = offset;
            reader.data = encoded + start_offset;
            reader.size = encoded_size - start_offset;
            reader.bit_count = 0U;

            for (y = y0; y < y0 + block_height; ++y) {
                size_t x;
                for (x = x0; x < x0 + block_width; ++x) {
                    uint32_t value;
                    int32_t reconstructed;

                    if (mode == 0U) {
                        if (!read_bits(&reader, 12U, &value)) {
                            return TORS_R12A_CORRUPT_STREAM;
                        }
                        reconstructed = (int32_t)value;
                    } else {
                        const uint16_t prediction =
                            predict_sample(samples, x, y, width, mode);
                        int32_t residual;
                        if (!read_rice(&reader, parameter, &value)) {
                            return TORS_R12A_CORRUPT_STREAM;
                        }
                        residual = zigzag_decode(value);
                        reconstructed = (int32_t)prediction + residual;
                    }
                    if (reconstructed < 0 ||
                        reconstructed > (int32_t)R12A_MAX_SAMPLE) {
                        return TORS_R12A_CORRUPT_STREAM;
                    }
                    samples[y * width + x] = (uint16_t)reconstructed;
                }
            }

            if (!finish_bit_reader(&reader, start_offset, &offset)) {
                return TORS_R12A_CORRUPT_STREAM;
            }
        }
    }

    if (offset != encoded_size) {
        return TORS_R12A_CORRUPT_STREAM;
    }
    return TORS_R12A_OK;
}


/* Reversible 12-bit big-endian RAW packing helpers used by the file trial. */

tors_r12a_status tors_r12a_unpack_12be(
    const uint8_t *packed, size_t packed_size,
    uint16_t *samples, size_t sample_capacity, size_t sample_count
) {
    size_t i;
    size_t expected;
    if (packed == NULL || samples == NULL || sample_count == 0U ||
        (sample_count & 1U) != 0U || sample_count / 2U > SIZE_MAX / 3U) {
        return TORS_R12A_INVALID_ARGUMENT;
    }
    expected = (sample_count / 2U) * 3U;
    if (packed_size != expected) return TORS_R12A_CORRUPT_STREAM;
    if (sample_capacity < sample_count) return TORS_R12A_BUFFER_TOO_SMALL;
    for (i = 0U; i < sample_count; i += 2U) {
        const size_t p = (i / 2U) * 3U;
        samples[i] = (uint16_t)(((uint16_t)packed[p] << 4U) |
            ((uint16_t)packed[p + 1U] >> 4U));
        samples[i + 1U] = (uint16_t)((((uint16_t)packed[p + 1U] & 15U) << 8U) |
            (uint16_t)packed[p + 2U]);
    }
    return TORS_R12A_OK;
}

tors_r12a_status tors_r12a_pack_12be(
    const uint16_t *samples, size_t sample_count,
    uint8_t *packed, size_t packed_capacity, size_t *packed_size
) {
    size_t expected;
    size_t i;
    if (samples == NULL || packed == NULL || packed_size == NULL ||
        sample_count == 0U || (sample_count & 1U) != 0U ||
        sample_count / 2U > SIZE_MAX / 3U) {
        return TORS_R12A_INVALID_ARGUMENT;
    }
    *packed_size = 0U;
    expected = (sample_count / 2U) * 3U;
    if (packed_capacity < expected) return TORS_R12A_BUFFER_TOO_SMALL;
    for (i = 0U; i < sample_count; i += 2U) {
        const uint16_t a = samples[i];
        const uint16_t b = samples[i + 1U];
        const size_t p = (i / 2U) * 3U;
        if (a > R12A_MAX_SAMPLE || b > R12A_MAX_SAMPLE) {
            return TORS_R12A_VALUE_OUT_OF_RANGE;
        }
        packed[p] = (uint8_t)(a >> 4U);
        packed[p + 1U] = (uint8_t)(((a & 15U) << 4U) | (b >> 8U));
        packed[p + 2U] = (uint8_t)b;
    }
    *packed_size = expected;
    return TORS_R12A_OK;
}
