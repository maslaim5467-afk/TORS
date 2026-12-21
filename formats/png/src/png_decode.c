#include "tors/formats/png/png_decode.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct png_decode_pass {
    uint32_t x_start;
    uint32_t y_start;
    uint32_t x_step;
    uint32_t y_step;
    uint32_t width;
    uint32_t height;
    size_t row_bytes;
} png_decode_pass;

static const uint32_t adam7_x_start[7] = {0U, 4U, 0U, 2U, 0U, 1U, 0U};
static const uint32_t adam7_y_start[7] = {0U, 0U, 4U, 0U, 2U, 0U, 1U};
static const uint32_t adam7_x_step[7] = {8U, 8U, 4U, 4U, 2U, 2U, 1U};
static const uint32_t adam7_y_step[7] = {8U, 8U, 8U, 4U, 4U, 2U, 2U};

static uint32_t read_be32_decode(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static unsigned int png_channels(uint8_t type) {
    switch (type) {
    case 0U: return 1U;
    case 2U: return 3U;
    case 3U: return 1U;
    case 4U: return 2U;
    case 6U: return 4U;
    default: return 0U;
    }
}

static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = p - (int)a, pb = p - (int)b, pc = p - (int)c;
    if (pa < 0) pa = -pa;
    if (pb < 0) pb = -pb;
    if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static int unfilter_row(uint8_t filter, const uint8_t *src, uint8_t *dst,
    const uint8_t *prev, size_t n, size_t bpp) {
    size_t i;
    for (i = 0U; i < n; ++i) {
        uint8_t left = i >= bpp ? dst[i - bpp] : 0U;
        uint8_t up = prev != NULL ? prev[i] : 0U;
        uint8_t ul = (prev != NULL && i >= bpp) ? prev[i - bpp] : 0U;
        uint8_t pred;
        switch (filter) {
        case 0U: pred = 0U; break;
        case 1U: pred = left; break;
        case 2U: pred = up; break;
        case 3U: pred = (uint8_t)(((unsigned int)left + up) / 2U); break;
        case 4U: pred = paeth(left, up, ul); break;
        default: return 0;
        }
        dst[i] = (uint8_t)(src[i] + pred);
    }
    return 1;
}

static int calculate_row_bytes(uint32_t width, unsigned int channels,
    uint8_t bit_depth, size_t *row_bytes) {
    uint64_t bits = (uint64_t)width * channels * bit_depth;
    uint64_t bytes = (bits + 7U) / 8U;
    if (bytes > (uint64_t)SIZE_MAX) return 0;
    *row_bytes = (size_t)bytes;
    return 1;
}

static uint32_t pass_extent(uint32_t extent, uint32_t start,
    uint32_t step) {
    uint64_t remaining;
    if (extent <= start) return 0U;
    remaining = (uint64_t)extent - start;
    return (uint32_t)((remaining + step - 1U) / step);
}

/* Scatter one reconstructed pass row into the final non-interlaced layout. */
static int scatter_pass_row(uint8_t *output, size_t output_row_bytes,
    uint32_t image_width, uint32_t dest_y, const png_decode_pass *pass,
    unsigned int channels, uint8_t bit_depth, const uint8_t *source) {
    uint32_t x;
    size_t dest_row_offset = (size_t)dest_y * output_row_bytes;

    if (bit_depth >= 8U) {
        size_t pixel_bytes = (size_t)channels * (bit_depth / 8U);
        for (x = 0U; x < pass->width; ++x) {
            uint32_t dest_x = pass->x_start + x * pass->x_step;
            size_t source_offset = (size_t)x * pixel_bytes;
            size_t dest_offset = (size_t)dest_x * pixel_bytes;
            if (dest_x >= image_width ||
                source_offset > pass->row_bytes ||
                pixel_bytes > pass->row_bytes - source_offset ||
                dest_offset > output_row_bytes ||
                pixel_bytes > output_row_bytes - dest_offset)
                return 0;
            memcpy(output + dest_row_offset + dest_offset,
                source + source_offset, pixel_bytes);
        }
    } else {
        uint8_t mask = (uint8_t)((1U << bit_depth) - 1U);
        for (x = 0U; x < pass->width; ++x) {
            uint32_t dest_x = pass->x_start + x * pass->x_step;
            uint64_t source_bit = (uint64_t)x * bit_depth;
            uint64_t dest_bit = (uint64_t)dest_x * bit_depth;
            size_t source_byte = (size_t)(source_bit / 8U);
            size_t dest_byte = (size_t)(dest_bit / 8U);
            unsigned int source_shift =
                8U - bit_depth - (unsigned int)(source_bit % 8U);
            unsigned int dest_shift =
                8U - bit_depth - (unsigned int)(dest_bit % 8U);
            uint8_t sample;
            if (dest_x >= image_width || source_byte >= pass->row_bytes ||
                dest_byte >= output_row_bytes) return 0;
            sample = (uint8_t)((source[source_byte] >> source_shift) & mask);
            output[dest_row_offset + dest_byte] = (uint8_t)(
                (output[dest_row_offset + dest_byte] &
                    (uint8_t)~(uint8_t)(mask << dest_shift)) |
                (uint8_t)(sample << dest_shift));
        }
    }
    return 1;
}

tors_png_decode_status tors_png_decode_scanlines(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report) {
    static const uint32_t single_start[1] = {0U};
    static const uint32_t single_step[1] = {1U};
    tors_png_report info;
    png_decode_pass passes[7];
    size_t offset = 8U, idat_size, idat_pos = 0U, row_bytes;
    size_t filtered_size = 0U, output_size, max_pass_row_bytes = 0U;
    size_t filtered_pos = 0U, p, y, bpp;
    unsigned int channels;
    size_t pass_count;
    uint8_t *idat = NULL, *filtered = NULL;
    uint8_t *previous = NULL, *current = NULL;
    z_stream zs;
    int zr;

    if (png == NULL || required_output_bytes == NULL)
        return TORS_PNG_DECODE_INVALID_ARGUMENT;
    *required_output_bytes = 0U;
    if (tors_png_inspect(png, png_size, &info) != TORS_PNG_OK)
        return TORS_PNG_DECODE_INVALID_PNG;
    if (info.interlace_method > 1U)
        return TORS_PNG_DECODE_UNSUPPORTED_INTERLACE;

    channels = png_channels(info.color_type);
    if (channels == 0U) return TORS_PNG_DECODE_INVALID_PNG;
    if (!calculate_row_bytes(info.width, channels, info.bit_depth,
        &row_bytes)) return TORS_PNG_DECODE_SIZE_OVERFLOW;
    if (row_bytes == SIZE_MAX ||
        (size_t)info.height > SIZE_MAX / (row_bytes + 1U) ||
        (size_t)info.height > SIZE_MAX / row_bytes)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    output_size = row_bytes * (size_t)info.height;

    memset(passes, 0, sizeof(passes));
    if (info.interlace_method == 0U) {
        pass_count = 1U;
        passes[0].x_start = single_start[0];
        passes[0].y_start = single_start[0];
        passes[0].x_step = single_step[0];
        passes[0].y_step = single_step[0];
        passes[0].width = info.width;
        passes[0].height = info.height;
        passes[0].row_bytes = row_bytes;
    } else {
        pass_count = 7U;
        for (p = 0U; p < pass_count; ++p) {
            size_t segment_size;
            passes[p].x_start = adam7_x_start[p];
            passes[p].y_start = adam7_y_start[p];
            passes[p].x_step = adam7_x_step[p];
            passes[p].y_step = adam7_y_step[p];
            passes[p].width = pass_extent(info.width,
                passes[p].x_start, passes[p].x_step);
            passes[p].height = pass_extent(info.height,
                passes[p].y_start, passes[p].y_step);
            if (passes[p].width == 0U || passes[p].height == 0U)
                continue;
            if (!calculate_row_bytes(passes[p].width, channels,
                info.bit_depth, &passes[p].row_bytes))
                return TORS_PNG_DECODE_SIZE_OVERFLOW;
            if (passes[p].row_bytes == SIZE_MAX ||
                (size_t)passes[p].height >
                    SIZE_MAX / (passes[p].row_bytes + 1U))
                return TORS_PNG_DECODE_SIZE_OVERFLOW;
            segment_size = (passes[p].row_bytes + 1U) *
                (size_t)passes[p].height;
            if (segment_size > SIZE_MAX - filtered_size)
                return TORS_PNG_DECODE_SIZE_OVERFLOW;
            filtered_size += segment_size;
            if (passes[p].row_bytes > max_pass_row_bytes)
                max_pass_row_bytes = passes[p].row_bytes;
        }
    }
    if (info.interlace_method == 0U)
        filtered_size = (row_bytes + 1U) * (size_t)info.height;
    if (max_pass_row_bytes == 0U) max_pass_row_bytes = row_bytes;

    *required_output_bytes = output_size;
    if (report != NULL) *report = info;
    if (output == NULL || output_capacity < output_size)
        return TORS_PNG_DECODE_OUTPUT_TOO_SMALL;
    if (filtered_size > UINT_MAX || info.idat_payload_bytes > SIZE_MAX ||
        info.idat_payload_bytes > UINT_MAX)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;

    idat_size = (size_t)info.idat_payload_bytes;
    idat = (uint8_t *)malloc(idat_size == 0U ? 1U : idat_size);
    filtered = (uint8_t *)malloc(filtered_size == 0U ? 1U : filtered_size);
    previous = (uint8_t *)malloc(max_pass_row_bytes);
    current = (uint8_t *)malloc(max_pass_row_bytes);
    if (idat == NULL || filtered == NULL || previous == NULL ||
        current == NULL) {
        free(idat); free(filtered); free(previous); free(current);
        return TORS_PNG_DECODE_OUT_OF_MEMORY;
    }

    while (offset + 12U <= png_size) {
        uint32_t len = read_be32_decode(png + offset);
        const uint8_t *type = png + offset + 4U;
        if (memcmp(type, "IDAT", 4U) == 0) {
            if (idat_pos > idat_size ||
                (size_t)len > idat_size - idat_pos) {
                free(idat); free(filtered); free(previous); free(current);
                return TORS_PNG_DECODE_INVALID_PNG;
            }
            memcpy(idat + idat_pos, png + offset + 8U, len);
            idat_pos += len;
        }
        offset += (size_t)len + 12U;
        if (memcmp(type, "IEND", 4U) == 0) break;
    }
    if (idat_pos != idat_size) {
        free(idat); free(filtered); free(previous); free(current);
        return TORS_PNG_DECODE_INVALID_PNG;
    }

    memset(&zs, 0, sizeof(zs));
    zs.next_in = idat;
    zs.avail_in = (uInt)idat_size;
    zs.next_out = filtered;
    zs.avail_out = (uInt)filtered_size;
    zr = inflateInit(&zs);
    if (zr == Z_OK) {
        zr = inflate(&zs, Z_FINISH);
        if (zr != Z_STREAM_END || zs.total_out != filtered_size ||
            zs.total_in != idat_size) zr = Z_DATA_ERROR;
        (void)inflateEnd(&zs);
    }
    free(idat);
    if (zr != Z_STREAM_END) {
        free(filtered); free(previous); free(current);
        return zr == Z_MEM_ERROR ? TORS_PNG_DECODE_OUT_OF_MEMORY :
            TORS_PNG_DECODE_ZLIB_ERROR;
    }

    bpp = ((size_t)channels * info.bit_depth + 7U) / 8U;
    if (bpp == 0U) bpp = 1U;
    memset(output, 0, output_size);
    for (p = 0U; p < pass_count; ++p) {
        size_t pass_bpp;
        int have_previous = 0;
        uint8_t *prev_row = previous;
        uint8_t *cur_row = current;
        if (passes[p].width == 0U || passes[p].height == 0U) continue;
        pass_bpp = bpp;
        for (y = 0U; y < (size_t)passes[p].height; ++y) {
            uint8_t filter = filtered[filtered_pos];
            uint32_t dest_y = passes[p].y_start +
                (uint32_t)y * passes[p].y_step;
            const uint8_t *prior = have_previous ? prev_row : NULL;
            if (!unfilter_row(filter, filtered + filtered_pos + 1U,
                cur_row, prior, passes[p].row_bytes, pass_bpp)) {
                free(filtered); free(previous); free(current);
                return TORS_PNG_DECODE_BAD_FILTER;
            }
            if (!scatter_pass_row(output, row_bytes, info.width, dest_y,
                &passes[p], channels, info.bit_depth, cur_row)) {
                free(filtered); free(previous); free(current);
                return TORS_PNG_DECODE_INVALID_PNG;
            }
            filtered_pos += passes[p].row_bytes + 1U;
            {
                uint8_t *swap = prev_row;
                prev_row = cur_row;
                cur_row = swap;
            }
            have_previous = 1;
        }
    }
    free(filtered); free(previous); free(current);
    if (filtered_pos != filtered_size)
        return TORS_PNG_DECODE_INVALID_PNG;
    return TORS_PNG_DECODE_OK;
}


static uint16_t read_be16_decode(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint16_t read_sample(const uint8_t *row, uint32_t x,
    unsigned int channel, unsigned int channels, uint8_t bit_depth) {
    if (bit_depth < 8U) {
        uint64_t bit_offset = (uint64_t)x * bit_depth;
        unsigned int shift = 8U - bit_depth -
            (unsigned int)(bit_offset % 8U);
        return (uint16_t)((row[(size_t)(bit_offset / 8U)] >> shift) &
            ((1U << bit_depth) - 1U));
    }
    {
        size_t bytes_per_sample = bit_depth / 8U;
        size_t offset = ((size_t)x * channels + channel) *
            bytes_per_sample;
        if (bit_depth == 8U) return row[offset];
        return read_be16_decode(row + offset);
    }
}

static uint8_t sample_to_u8(uint16_t sample, uint8_t bit_depth) {
    if (bit_depth == 8U) return (uint8_t)sample;
    if (bit_depth == 16U) {
        return (uint8_t)(((uint32_t)sample * 255U + 32767U) / 65535U);
    }
    return (uint8_t)(((uint32_t)sample * 255U) /
        ((1U << bit_depth) - 1U));
}

static uint16_t sample_to_u16(uint16_t sample, uint8_t bit_depth) {
    if (bit_depth == 16U) return sample;
    if (bit_depth == 8U) return (uint16_t)((uint32_t)sample * 257U);
    return (uint16_t)(((uint32_t)sample * 65535U) /
        ((1U << bit_depth) - 1U));
}

static void write_be16_decode(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

tors_png_decode_status tors_png_decode_rgba16(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report) {
    tors_png_report info;
    uint8_t palette[768];
    uint8_t palette_alpha[256];
    size_t palette_entries = 0U, transparency_count = 0U;
    uint16_t transparent_gray = 0U;
    uint16_t transparent_red = 0U, transparent_green = 0U;
    uint16_t transparent_blue = 0U;
    int has_trns = 0;
    size_t offset = 8U, raw_size = 0U, raw_row_bytes;
    size_t rgba_row_bytes, rgba_size, y, x;
    uint64_t rgba_row_bytes_64;
    uint8_t *raw = NULL;
    tors_png_decode_status status;
    unsigned int channels;

    if (png == NULL || required_output_bytes == NULL)
        return TORS_PNG_DECODE_INVALID_ARGUMENT;
    *required_output_bytes = 0U;
    if (tors_png_inspect(png, png_size, &info) != TORS_PNG_OK)
        return TORS_PNG_DECODE_INVALID_PNG;
    rgba_row_bytes_64 = (uint64_t)info.width * 8U;
    if (rgba_row_bytes_64 > (uint64_t)SIZE_MAX)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    rgba_row_bytes = (size_t)rgba_row_bytes_64;
    if ((size_t)info.height > SIZE_MAX / rgba_row_bytes)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    rgba_size = rgba_row_bytes * (size_t)info.height;
    *required_output_bytes = rgba_size;
    if (report != NULL) *report = info;
    if (output == NULL || output_capacity < rgba_size)
        return TORS_PNG_DECODE_OUTPUT_TOO_SMALL;

    memset(palette, 0, sizeof(palette));
    memset(palette_alpha, 255, sizeof(palette_alpha));
    while (offset + 12U <= png_size) {
        uint32_t length = read_be32_decode(png + offset);
        const uint8_t *type = png + offset + 4U;
        const uint8_t *payload = png + offset + 8U;
        if (memcmp(type, "PLTE", 4U) == 0) {
            palette_entries = (size_t)length / 3U;
            memcpy(palette, payload, length);
        } else if (memcmp(type, "tRNS", 4U) == 0) {
            has_trns = 1;
            if (info.color_type == 0U) {
                transparent_gray = read_be16_decode(payload);
            } else if (info.color_type == 2U) {
                transparent_red = read_be16_decode(payload);
                transparent_green = read_be16_decode(payload + 2U);
                transparent_blue = read_be16_decode(payload + 4U);
            } else if (info.color_type == 3U) {
                transparency_count = length;
                memcpy(palette_alpha, payload, length);
            }
        }
        offset += (size_t)length + 12U;
        if (memcmp(type, "IEND", 4U) == 0) break;
    }

    status = tors_png_decode_scanlines(png, png_size, NULL, 0U,
        &raw_size, NULL);
    if (status != TORS_PNG_DECODE_OUTPUT_TOO_SMALL) return status;
    raw = (uint8_t *)malloc(raw_size == 0U ? 1U : raw_size);
    if (raw == NULL) return TORS_PNG_DECODE_OUT_OF_MEMORY;
    status = tors_png_decode_scanlines(png, png_size, raw, raw_size,
        &raw_size, NULL);
    if (status != TORS_PNG_DECODE_OK) {
        free(raw);
        return status;
    }

    channels = png_channels(info.color_type);
    raw_row_bytes = raw_size / (size_t)info.height;
    for (y = 0U; y < (size_t)info.height; ++y) {
        const uint8_t *row = raw + y * raw_row_bytes;
        uint8_t *rgba = output + y * rgba_row_bytes;
        for (x = 0U; x < (size_t)info.width; ++x) {
            uint16_t red = 0U, green = 0U, blue = 0U, alpha = 65535U;
            uint16_t sample[4] = {0U, 0U, 0U, 65535U};
            switch (info.color_type) {
            case 0U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                red = green = blue = sample_to_u16(sample[0],
                    info.bit_depth);
                if (has_trns && sample[0] == transparent_gray)
                    alpha = 0U;
                break;
            case 2U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                sample[1] = read_sample(row, (uint32_t)x, 1U,
                    channels, info.bit_depth);
                sample[2] = read_sample(row, (uint32_t)x, 2U,
                    channels, info.bit_depth);
                red = sample_to_u16(sample[0], info.bit_depth);
                green = sample_to_u16(sample[1], info.bit_depth);
                blue = sample_to_u16(sample[2], info.bit_depth);
                if (has_trns && sample[0] == transparent_red &&
                    sample[1] == transparent_green &&
                    sample[2] == transparent_blue)
                    alpha = 0U;
                break;
            case 3U: {
                uint16_t index = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                if ((size_t)index >= palette_entries) {
                    free(raw);
                    return TORS_PNG_DECODE_INVALID_PNG;
                }
                red = (uint16_t)((uint16_t)palette[(size_t)index * 3U] * 257U);
                green = (uint16_t)((uint16_t)palette[(size_t)index * 3U + 1U] * 257U);
                blue = (uint16_t)((uint16_t)palette[(size_t)index * 3U + 2U] * 257U);
                if ((size_t)index < transparency_count)
                    alpha = (uint16_t)((uint16_t)palette_alpha[index] * 257U);
                break;
            }
            case 4U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                sample[1] = read_sample(row, (uint32_t)x, 1U,
                    channels, info.bit_depth);
                red = green = blue = sample_to_u16(sample[0],
                    info.bit_depth);
                alpha = sample_to_u16(sample[1], info.bit_depth);
                break;
            case 6U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                sample[1] = read_sample(row, (uint32_t)x, 1U,
                    channels, info.bit_depth);
                sample[2] = read_sample(row, (uint32_t)x, 2U,
                    channels, info.bit_depth);
                sample[3] = read_sample(row, (uint32_t)x, 3U,
                    channels, info.bit_depth);
                red = sample_to_u16(sample[0], info.bit_depth);
                green = sample_to_u16(sample[1], info.bit_depth);
                blue = sample_to_u16(sample[2], info.bit_depth);
                alpha = sample_to_u16(sample[3], info.bit_depth);
                break;
            default:
                free(raw);
                return TORS_PNG_DECODE_INVALID_PNG;
            }
            write_be16_decode(rgba + x * 8U, red);
            write_be16_decode(rgba + x * 8U + 2U, green);
            write_be16_decode(rgba + x * 8U + 4U, blue);
            write_be16_decode(rgba + x * 8U + 6U, alpha);
        }
    }
    free(raw);
    return TORS_PNG_DECODE_OK;
}


tors_png_decode_status tors_png_decode_rgba8(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report) {
    tors_png_report info;
    uint8_t palette[768];
    uint8_t palette_alpha[256];
    size_t palette_entries = 0U, transparency_count = 0U;
    uint16_t transparent_gray = 0U;
    uint16_t transparent_red = 0U, transparent_green = 0U;
    uint16_t transparent_blue = 0U;
    int has_trns = 0;
    size_t offset = 8U, raw_size = 0U, raw_row_bytes;
    size_t rgba_row_bytes, rgba_size, y, x;
    uint64_t rgba_row_bytes_64;
    uint8_t *raw = NULL;
    tors_png_decode_status status;
    unsigned int channels;

    if (png == NULL || required_output_bytes == NULL)
        return TORS_PNG_DECODE_INVALID_ARGUMENT;
    *required_output_bytes = 0U;
    if (tors_png_inspect(png, png_size, &info) != TORS_PNG_OK)
        return TORS_PNG_DECODE_INVALID_PNG;
    rgba_row_bytes_64 = (uint64_t)info.width * 4U;
    if (rgba_row_bytes_64 > (uint64_t)SIZE_MAX)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    rgba_row_bytes = (size_t)rgba_row_bytes_64;
    if ((size_t)info.height > SIZE_MAX / rgba_row_bytes)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    rgba_size = rgba_row_bytes * (size_t)info.height;
    *required_output_bytes = rgba_size;
    if (report != NULL) *report = info;
    if (output == NULL || output_capacity < rgba_size)
        return TORS_PNG_DECODE_OUTPUT_TOO_SMALL;

    memset(palette, 0, sizeof(palette));
    memset(palette_alpha, 255, sizeof(palette_alpha));
    while (offset + 12U <= png_size) {
        uint32_t length = read_be32_decode(png + offset);
        const uint8_t *type = png + offset + 4U;
        const uint8_t *payload = png + offset + 8U;
        if (memcmp(type, "PLTE", 4U) == 0) {
            palette_entries = (size_t)length / 3U;
            memcpy(palette, payload, length);
        } else if (memcmp(type, "tRNS", 4U) == 0) {
            has_trns = 1;
            if (info.color_type == 0U) {
                transparent_gray = read_be16_decode(payload);
            } else if (info.color_type == 2U) {
                transparent_red = read_be16_decode(payload);
                transparent_green = read_be16_decode(payload + 2U);
                transparent_blue = read_be16_decode(payload + 4U);
            } else if (info.color_type == 3U) {
                transparency_count = length;
                memcpy(palette_alpha, payload, length);
            }
        }
        offset += (size_t)length + 12U;
        if (memcmp(type, "IEND", 4U) == 0) break;
    }

    status = tors_png_decode_scanlines(png, png_size, NULL, 0U,
        &raw_size, NULL);
    if (status != TORS_PNG_DECODE_OUTPUT_TOO_SMALL) return status;
    raw = (uint8_t *)malloc(raw_size == 0U ? 1U : raw_size);
    if (raw == NULL) return TORS_PNG_DECODE_OUT_OF_MEMORY;
    status = tors_png_decode_scanlines(png, png_size, raw, raw_size,
        &raw_size, NULL);
    if (status != TORS_PNG_DECODE_OK) {
        free(raw);
        return status;
    }

    channels = png_channels(info.color_type);
    raw_row_bytes = raw_size / (size_t)info.height;
    for (y = 0U; y < (size_t)info.height; ++y) {
        const uint8_t *row = raw + y * raw_row_bytes;
        uint8_t *rgba = output + y * rgba_row_bytes;
        for (x = 0U; x < (size_t)info.width; ++x) {
            uint16_t sample[4] = {0U, 0U, 0U, 65535U};
            uint8_t red, green, blue, alpha = 255U;
            switch (info.color_type) {
            case 0U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                red = green = blue = sample_to_u8(sample[0],
                    info.bit_depth);
                if (has_trns && sample[0] == transparent_gray)
                    alpha = 0U;
                break;
            case 2U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                sample[1] = read_sample(row, (uint32_t)x, 1U,
                    channels, info.bit_depth);
                sample[2] = read_sample(row, (uint32_t)x, 2U,
                    channels, info.bit_depth);
                red = sample_to_u8(sample[0], info.bit_depth);
                green = sample_to_u8(sample[1], info.bit_depth);
                blue = sample_to_u8(sample[2], info.bit_depth);
                if (has_trns && sample[0] == transparent_red &&
                    sample[1] == transparent_green &&
                    sample[2] == transparent_blue)
                    alpha = 0U;
                break;
            case 3U: {
                uint16_t index = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                if ((size_t)index >= palette_entries) {
                    free(raw);
                    return TORS_PNG_DECODE_INVALID_PNG;
                }
                red = palette[(size_t)index * 3U];
                green = palette[(size_t)index * 3U + 1U];
                blue = palette[(size_t)index * 3U + 2U];
                if ((size_t)index < transparency_count)
                    alpha = palette_alpha[index];
                break;
            }
            case 4U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                sample[1] = read_sample(row, (uint32_t)x, 1U,
                    channels, info.bit_depth);
                red = green = blue = sample_to_u8(sample[0],
                    info.bit_depth);
                alpha = sample_to_u8(sample[1], info.bit_depth);
                break;
            case 6U:
                sample[0] = read_sample(row, (uint32_t)x, 0U,
                    channels, info.bit_depth);
                sample[1] = read_sample(row, (uint32_t)x, 1U,
                    channels, info.bit_depth);
                sample[2] = read_sample(row, (uint32_t)x, 2U,
                    channels, info.bit_depth);
                sample[3] = read_sample(row, (uint32_t)x, 3U,
                    channels, info.bit_depth);
                red = sample_to_u8(sample[0], info.bit_depth);
                green = sample_to_u8(sample[1], info.bit_depth);
                blue = sample_to_u8(sample[2], info.bit_depth);
                alpha = sample_to_u8(sample[3], info.bit_depth);
                break;
            default:
                free(raw);
                return TORS_PNG_DECODE_INVALID_PNG;
            }
            rgba[x * 4U] = red;
            rgba[x * 4U + 1U] = green;
            rgba[x * 4U + 2U] = blue;
            rgba[x * 4U + 3U] = alpha;
        }
    }
    free(raw);
    return TORS_PNG_DECODE_OK;
}

const char *tors_png_decode_status_string(tors_png_decode_status s) {
    switch (s) {
    case TORS_PNG_DECODE_OK: return "ok";
    case TORS_PNG_DECODE_INVALID_ARGUMENT: return "invalid argument";
    case TORS_PNG_DECODE_INVALID_PNG: return "invalid PNG";
    case TORS_PNG_DECODE_UNSUPPORTED_INTERLACE: return "unsupported PNG interlace method";
    case TORS_PNG_DECODE_OUTPUT_TOO_SMALL: return "output buffer too small";
    case TORS_PNG_DECODE_SIZE_OVERFLOW: return "decoded size exceeds implementation limits";
    case TORS_PNG_DECODE_OUT_OF_MEMORY: return "out of memory";
    case TORS_PNG_DECODE_ZLIB_ERROR: return "invalid or unexpected IDAT zlib stream";
    case TORS_PNG_DECODE_BAD_FILTER: return "invalid PNG scanline filter";
    default: return "unknown PNG decoder status";
    }
}
