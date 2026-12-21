#include "tors/formats/png/png_inspect.h"

#include <string.h>
#include <zlib.h>

static const uint8_t png_signature[8] = {
    0x89U, 0x50U, 0x4eU, 0x47U, 0x0dU, 0x0aU, 0x1aU, 0x0aU
};

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int valid_chunk_type(const uint8_t *type) {
    unsigned int i;
    for (i = 0U; i < 4U; ++i) {
        if (!((type[i] >= (uint8_t)'A' && type[i] <= (uint8_t)'Z') ||
              (type[i] >= (uint8_t)'a' && type[i] <= (uint8_t)'z')))
            return 0;
    }
    /* The reserved bit in the third chunk-type byte must be zero. */
    return (type[2] & 0x20U) == 0U;
}

static int valid_bit_depth(uint8_t color_type, uint8_t bit_depth) {
    switch (color_type) {
    case 0U: return bit_depth == 1U || bit_depth == 2U ||
        bit_depth == 4U || bit_depth == 8U || bit_depth == 16U;
    case 2U: return bit_depth == 8U || bit_depth == 16U;
    case 3U: return bit_depth == 1U || bit_depth == 2U ||
        bit_depth == 4U || bit_depth == 8U;
    case 4U: return bit_depth == 8U || bit_depth == 16U;
    case 6U: return bit_depth == 8U || bit_depth == 16U;
    default: return 0;
    }
}

tors_png_status tors_png_inspect(const uint8_t *data, size_t size,
    tors_png_report *report) {
    size_t offset = 8U;
    int seen_ihdr = 0;
    int seen_plte = 0;
    int seen_trns = 0;
    uint32_t palette_entries = 0U;
    int seen_idat = 0;
    int ended_idat = 0;
    int seen_iend = 0;

    if (data == NULL || report == NULL) return TORS_PNG_INVALID_ARGUMENT;
    memset(report, 0, sizeof(*report));
    if (size < sizeof(png_signature)) return TORS_PNG_TRUNCATED;
    if (memcmp(data, png_signature, sizeof(png_signature)) != 0)
        return TORS_PNG_BAD_SIGNATURE;

    while (offset < size) {
        uint32_t length;
        const uint8_t *type;
        const uint8_t *payload;
        uint32_t stored_crc;
        uLong calculated_crc;
        size_t chunk_total;

        if (size - offset < 12U) return TORS_PNG_TRUNCATED;
        length = read_be32(data + offset);
        type = data + offset + 4U;
        if (length > 0x7fffffffU) return TORS_PNG_BAD_CHUNK_ORDER;
        if (!valid_chunk_type(type)) return TORS_PNG_BAD_CHUNK_ORDER;
        if ((uint64_t)length + 12U > (uint64_t)(size - offset))
            return TORS_PNG_TRUNCATED;
        chunk_total = (size_t)length + 12U;
        payload = data + offset + 8U;
        stored_crc = read_be32(payload + length);
        calculated_crc = crc32(0L, Z_NULL, 0);
        calculated_crc = crc32(calculated_crc, type, (uInt)(length + 4U));
        if ((uint32_t)calculated_crc != stored_crc) return TORS_PNG_BAD_CRC;

        if (!seen_ihdr) {
            if (memcmp(type, "IHDR", 4U) != 0 || length != 13U)
                return TORS_PNG_BAD_CHUNK_ORDER;
            report->width = read_be32(payload);
            report->height = read_be32(payload + 4U);
            report->bit_depth = payload[8];
            report->color_type = payload[9];
            report->compression_method = payload[10];
            report->filter_method = payload[11];
            report->interlace_method = payload[12];
            if (report->width == 0U || report->height == 0U ||
                report->width > 0x7fffffffU ||
                report->height > 0x7fffffffU ||
                !valid_bit_depth(report->color_type, report->bit_depth) ||
                report->compression_method != 0U ||
                report->filter_method != 0U ||
                report->interlace_method > 1U)
                return TORS_PNG_BAD_IHDR;
            seen_ihdr = 1;
        } else if (memcmp(type, "IHDR", 4U) == 0) {
            return TORS_PNG_BAD_CHUNK_ORDER;
        }

        if (memcmp(type, "PLTE", 4U) == 0) {
            if (seen_plte || seen_idat ||
                (seen_trns && report->color_type == 2U) ||
                length == 0U || length > 768U ||
                (length % 3U) != 0U ||
                report->color_type == 0U || report->color_type == 4U)
                return TORS_PNG_BAD_CHUNK_ORDER;
            if (report->color_type == 3U &&
                length / 3U > (1U << report->bit_depth))
                return TORS_PNG_BAD_CHUNK_ORDER;
            palette_entries = length / 3U;
            seen_plte = 1;
        }

        if (memcmp(type, "tRNS", 4U) == 0) {
            uint32_t i;
            if (seen_trns || seen_idat) return TORS_PNG_BAD_CHUNK_ORDER;
            if (report->color_type == 0U) {
                uint32_t transparent_sample;
                if (length != 2U) return TORS_PNG_BAD_CHUNK_ORDER;
                transparent_sample =
                    ((uint32_t)payload[0] << 8) | payload[1];
                if (transparent_sample >=
                    (report->bit_depth == 16U ? 65536U :
                        (1U << report->bit_depth)))
                    return TORS_PNG_BAD_CHUNK_ORDER;
            } else if (report->color_type == 2U) {
                if (length != 6U) return TORS_PNG_BAD_CHUNK_ORDER;
                if (report->bit_depth == 8U) {
                    for (i = 0U; i < 6U; i += 2U) {
                        uint32_t sample =
                            ((uint32_t)payload[i] << 8) | payload[i + 1U];
                        if (sample > 255U)
                            return TORS_PNG_BAD_CHUNK_ORDER;
                    }
                }
            } else if (report->color_type == 3U) {
                if (!seen_plte || length == 0U ||
                    length > palette_entries)
                    return TORS_PNG_BAD_CHUNK_ORDER;
            } else {
                return TORS_PNG_BAD_CHUNK_ORDER;
            }
            seen_trns = 1;
        }

        if (memcmp(type, "IDAT", 4U) == 0) {
            if (ended_idat) return TORS_PNG_BAD_CHUNK_ORDER;
            if (report->color_type == 3U && !seen_plte)
                return TORS_PNG_BAD_CHUNK_ORDER;
            seen_idat = 1;
            report->idat_payload_bytes += length;
        } else if (seen_idat && memcmp(type, "IEND", 4U) != 0) {
            ended_idat = 1;
        }

        /* Unknown critical chunks cannot safely be skipped by this inspector. */
        if ((type[0] & 0x20U) == 0U &&
            memcmp(type, "IHDR", 4U) != 0 &&
            memcmp(type, "PLTE", 4U) != 0 &&
            memcmp(type, "IDAT", 4U) != 0 &&
            memcmp(type, "IEND", 4U) != 0)
            return TORS_PNG_BAD_CHUNK_ORDER;

        if (memcmp(type, "IEND", 4U) == 0) {
            if (length != 0U || !seen_idat) return TORS_PNG_BAD_CHUNK_ORDER;
            seen_iend = 1;
            report->chunk_count++;
            offset += chunk_total;
            if (offset != size) return TORS_PNG_BAD_CHUNK_ORDER;
            break;
        }

        report->chunk_count++;
        offset += chunk_total;
    }

    if (!seen_iend) return TORS_PNG_MISSING_IEND;
    return TORS_PNG_OK;
}

const char *tors_png_status_string(tors_png_status status) {
    switch (status) {
    case TORS_PNG_OK: return "ok";
    case TORS_PNG_INVALID_ARGUMENT: return "invalid argument";
    case TORS_PNG_BAD_SIGNATURE: return "invalid PNG signature";
    case TORS_PNG_TRUNCATED: return "truncated PNG data";
    case TORS_PNG_BAD_CHUNK_ORDER: return "invalid PNG chunk order or structure";
    case TORS_PNG_BAD_CRC: return "PNG chunk CRC mismatch";
    case TORS_PNG_BAD_IHDR: return "invalid PNG IHDR";
    case TORS_PNG_MISSING_IEND: return "missing PNG IEND";
    default: return "unknown PNG status";
    }
}
