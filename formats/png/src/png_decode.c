#include "tors/formats/png/png_decode.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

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

tors_png_decode_status tors_png_decode_scanlines(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report) {
    tors_png_report info;
    size_t offset = 8U, idat_size, idat_pos = 0U, row_bytes;
    size_t filtered_size, output_size, bpp, y;
    unsigned int channels;
    uint8_t *idat = NULL, *filtered = NULL;
    z_stream zs;
    int zr;
    if (png == NULL || required_output_bytes == NULL)
        return TORS_PNG_DECODE_INVALID_ARGUMENT;
    *required_output_bytes = 0U;
    if (tors_png_inspect(png, png_size, &info) != TORS_PNG_OK)
        return TORS_PNG_DECODE_INVALID_PNG;
    if (info.interlace_method != 0U)
        return TORS_PNG_DECODE_UNSUPPORTED_INTERLACE;
    channels = png_channels(info.color_type);
    if (channels == 0U) return TORS_PNG_DECODE_INVALID_PNG;
    {
        uint64_t bits = (uint64_t)info.width * channels * info.bit_depth;
        uint64_t rb = (bits + 7U) / 8U;
        if (rb > (uint64_t)SIZE_MAX) return TORS_PNG_DECODE_SIZE_OVERFLOW;
        row_bytes = (size_t)rb;
    }
    if (row_bytes == SIZE_MAX ||
        (size_t)info.height > SIZE_MAX / (row_bytes + 1U))
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    filtered_size = (row_bytes + 1U) * (size_t)info.height;
    if (row_bytes != 0U && (size_t)info.height > SIZE_MAX / row_bytes)
        return TORS_PNG_DECODE_SIZE_OVERFLOW;
    output_size = row_bytes * (size_t)info.height;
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
    if (idat == NULL || filtered == NULL) {
        free(idat); free(filtered);
        return TORS_PNG_DECODE_OUT_OF_MEMORY;
    }
    while (offset + 12U <= png_size) {
        uint32_t len = read_be32_decode(png + offset);
        const uint8_t *type = png + offset + 4U;
        if (memcmp(type, "IDAT", 4U) == 0) {
            if (idat_pos > idat_size ||
                (size_t)len > idat_size - idat_pos) {
                free(idat); free(filtered);
                return TORS_PNG_DECODE_INVALID_PNG;
            }
            memcpy(idat + idat_pos, png + offset + 8U, len);
            idat_pos += len;
        }
        offset += (size_t)len + 12U;
        if (memcmp(type, "IEND", 4U) == 0) break;
    }
    if (idat_pos != idat_size) {
        free(idat); free(filtered);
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
        free(filtered);
        return TORS_PNG_DECODE_ZLIB_ERROR;
    }
    bpp = ((size_t)channels * info.bit_depth + 7U) / 8U;
    if (bpp == 0U) bpp = 1U;
    for (y = 0U; y < (size_t)info.height; ++y) {
        const uint8_t *row_in = filtered + y * (row_bytes + 1U);
        uint8_t *row_out = output + y * row_bytes;
        const uint8_t *prev = y == 0U ? NULL : output + (y - 1U) * row_bytes;
        if (!unfilter_row(row_in[0], row_in + 1U, row_out, prev, row_bytes, bpp)) {
            free(filtered);
            return TORS_PNG_DECODE_BAD_FILTER;
        }
    }
    free(filtered);
    return TORS_PNG_DECODE_OK;
}
const char *tors_png_decode_status_string(tors_png_decode_status s) {
    switch (s) {
    case TORS_PNG_DECODE_OK: return "ok";
    case TORS_PNG_DECODE_INVALID_ARGUMENT: return "invalid argument";
    case TORS_PNG_DECODE_INVALID_PNG: return "invalid PNG";
    case TORS_PNG_DECODE_UNSUPPORTED_INTERLACE: return "interlaced PNG unsupported";
    case TORS_PNG_DECODE_OUTPUT_TOO_SMALL: return "output buffer too small";
    case TORS_PNG_DECODE_SIZE_OVERFLOW: return "decoded size exceeds implementation limits";
    case TORS_PNG_DECODE_OUT_OF_MEMORY: return "out of memory";
    case TORS_PNG_DECODE_ZLIB_ERROR: return "invalid or unexpected IDAT zlib stream";
    case TORS_PNG_DECODE_BAD_FILTER: return "invalid PNG scanline filter";
    default: return "unknown PNG decoder status";
    }
}
