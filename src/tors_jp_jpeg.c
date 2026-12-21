#include "tors/tors_jp_jpeg.h"

#include <string.h>

static void put_u16le(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value & 0xffU);
    p[1] = (uint8_t)(value >> 8);
}

static void put_u32le(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value & 0xffU);
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void put_u64le(uint8_t *p, uint64_t value) {
    unsigned i;
    for (i = 0U; i < 8U; ++i) p[i] = (uint8_t)(value >> (i * 8U));
}

static uint64_t get_u64le(const uint8_t *p) {
    uint64_t value = 0U;
    unsigned i;
    for (i = 0U; i < 8U; ++i) value |= (uint64_t)p[i] << (i * 8U);
    return value;
}

static tors_jp_status append_bytes(
    uint8_t *output, size_t capacity, size_t *used,
    const uint8_t *bytes, size_t length, int emit
) {
    if (length > SIZE_MAX - *used) return TORS_JP_SIZE_OVERFLOW;
    if (emit) {
        if (*used > capacity || length > capacity - *used)
            return TORS_JP_BUFFER_TOO_SMALL;
        if (length != 0U) memcpy(output + *used, bytes, length);
    }
    *used += length;
    return TORS_JP_OK;
}

static tors_jp_status append_marker_record(
    uint8_t *metadata, size_t capacity, size_t *used,
    size_t insertion_offset, const uint8_t *segment, size_t segment_size,
    int emit
) {
    size_t value_size, record_size;
    if (segment_size > SIZE_MAX - 8U) return TORS_JP_SIZE_OVERFLOW;
    value_size = 8U + segment_size;
    if (value_size > (size_t)UINT32_MAX ||
        value_size > SIZE_MAX - TORS_JP_TLV_HEADER_SIZE)
        return TORS_JP_SIZE_OVERFLOW;
    record_size = TORS_JP_TLV_HEADER_SIZE + value_size;
    if (record_size > SIZE_MAX - *used) return TORS_JP_SIZE_OVERFLOW;
    if (emit) {
        uint8_t *record;
        if (*used > capacity || record_size > capacity - *used)
            return TORS_JP_BUFFER_TOO_SMALL;
        record = metadata + *used;
        put_u16le(record, TORS_JP_TLV_JPEG_MARKER);
        put_u32le(record + 2U, (uint32_t)value_size);
        put_u64le(record + TORS_JP_TLV_HEADER_SIZE, (uint64_t)insertion_offset);
        memcpy(record + TORS_JP_TLV_HEADER_SIZE + 8U, segment, segment_size);
    }
    *used += record_size;
    return TORS_JP_OK;
}

static int is_standalone_marker(uint8_t marker) {
    return marker == 0x01U || (marker >= 0xd0U && marker <= 0xd7U);
}

static int is_metadata_marker(uint8_t marker) {
    return (marker >= 0xe0U && marker <= 0xefU) || marker == 0xfeU;
}

static tors_jp_status extract_core(
    const uint8_t *jpeg, size_t jpeg_size,
    uint8_t *stripped, size_t stripped_capacity, size_t *stripped_size,
    uint8_t *metadata, size_t metadata_capacity, size_t *metadata_size,
    int emit
) {
    size_t pos = 2U, payload_used = 0U, metadata_used = 0U;
    int in_scan = 0, resume_scan_after_dnl = 0, found_eoi = 0;
    tors_jp_status status;

    if (jpeg == NULL || jpeg_size < 4U ||
        jpeg[0] != 0xffU || jpeg[1] != 0xd8U)
        return TORS_JP_INVALID_JPEG;

    status = append_bytes(stripped, stripped_capacity, &payload_used,
                          jpeg, 2U, emit);
    if (status != TORS_JP_OK) return status;

    while (pos < jpeg_size) {
        if (in_scan) {
            size_t scan_start = pos;
            size_t marker_start = 0U;
            int marker_found = 0;

            while (pos < jpeg_size) {
                uint8_t code;
                if (jpeg[pos] != 0xffU) {
                    ++pos;
                    continue;
                }
                marker_start = pos;
                while (pos < jpeg_size && jpeg[pos] == 0xffU) ++pos;
                if (pos >= jpeg_size) return TORS_JP_INVALID_JPEG;
                code = jpeg[pos];
                if (code == 0x00U || code == 0x01U ||
                    (code >= 0xd0U && code <= 0xd7U)) {
                    ++pos;
                    continue;
                }

                status = append_bytes(stripped, stripped_capacity, &payload_used,
                                      jpeg + scan_start, marker_start - scan_start, emit);
                if (status != TORS_JP_OK) return status;
                pos = marker_start;
                in_scan = 0;
                resume_scan_after_dnl = (code == 0xdcU);
                marker_found = 1;
                break;
            }
            if (!marker_found) return TORS_JP_INVALID_JPEG;
            continue;
        }

        {
            size_t marker_start = pos;
            size_t length, segment_end, segment_size;
            uint8_t marker;

            if (jpeg[pos] != 0xffU) return TORS_JP_INVALID_JPEG;
            while (pos < jpeg_size && jpeg[pos] == 0xffU) ++pos;
            if (pos >= jpeg_size) return TORS_JP_INVALID_JPEG;
            marker = jpeg[pos++];
            if (marker == 0x00U) return TORS_JP_INVALID_JPEG;

            if (marker == 0xd9U) {
                status = append_bytes(stripped, stripped_capacity, &payload_used,
                                      jpeg + marker_start, jpeg_size - marker_start, emit);
                if (status != TORS_JP_OK) return status;
                found_eoi = 1;
                pos = jpeg_size;
                break;
            }
            if (marker == 0xd8U) return TORS_JP_INVALID_JPEG;

            if (is_standalone_marker(marker)) {
                status = append_bytes(stripped, stripped_capacity, &payload_used,
                                      jpeg + marker_start, pos - marker_start, emit);
                if (status != TORS_JP_OK) return status;
                resume_scan_after_dnl = 0;
                continue;
            }

            if (jpeg_size - pos < 2U) return TORS_JP_INVALID_JPEG;
            length = ((size_t)jpeg[pos] << 8) | (size_t)jpeg[pos + 1U];
            if (length < 2U || length > jpeg_size - pos)
                return TORS_JP_INVALID_JPEG;
            segment_end = pos + length;
            segment_size = segment_end - marker_start;

            if (is_metadata_marker(marker)) {
                status = append_marker_record(metadata, metadata_capacity,
                                               &metadata_used, payload_used,
                                               jpeg + marker_start, segment_size, emit);
            } else {
                status = append_bytes(stripped, stripped_capacity, &payload_used,
                                      jpeg + marker_start, segment_size, emit);
            }
            if (status != TORS_JP_OK) return status;

            pos = segment_end;
            if (marker == 0xdaU) {
                in_scan = 1;
                resume_scan_after_dnl = 0;
            } else if (marker == 0xdcU && resume_scan_after_dnl) {
                in_scan = 1;
                resume_scan_after_dnl = 0;
            } else {
                resume_scan_after_dnl = 0;
            }
        }
    }

    if (!found_eoi) return TORS_JP_INVALID_JPEG;
    *stripped_size = payload_used;
    *metadata_size = metadata_used;
    return TORS_JP_OK;
}

tors_jp_status tors_jp_jpeg_extract(
    const uint8_t *jpeg, size_t jpeg_size,
    uint8_t *stripped, size_t stripped_capacity, size_t *stripped_size,
    uint8_t *metadata_tlv, size_t metadata_capacity, size_t *metadata_size
) {
    size_t needed_stripped = 0U, needed_metadata = 0U;
    size_t emitted_stripped = 0U, emitted_metadata = 0U;
    tors_jp_status status;

    if (stripped_size == NULL || metadata_size == NULL || stripped == NULL)
        return TORS_JP_INVALID_ARGUMENT;
    *stripped_size = 0U;
    *metadata_size = 0U;

    status = extract_core(jpeg, jpeg_size, NULL, 0U, &needed_stripped,
                          NULL, 0U, &needed_metadata, 0);
    if (status != TORS_JP_OK) return status;
    if (stripped_capacity < needed_stripped ||
        metadata_capacity < needed_metadata)
        return TORS_JP_BUFFER_TOO_SMALL;
    if (needed_metadata != 0U && metadata_tlv == NULL)
        return TORS_JP_INVALID_ARGUMENT;

    status = extract_core(jpeg, jpeg_size, stripped, stripped_capacity,
                          &emitted_stripped, metadata_tlv, metadata_capacity,
                          &emitted_metadata, 1);
    if (status != TORS_JP_OK) return status;
    if (emitted_stripped != needed_stripped || emitted_metadata != needed_metadata)
        return TORS_JP_CORRUPT_CONTAINER;
    *stripped_size = emitted_stripped;
    *metadata_size = emitted_metadata;
    return TORS_JP_OK;
}

static int valid_metadata_segment(const uint8_t *segment, size_t segment_size) {
    size_t marker_index = 0U, length;
    uint8_t marker;
    if (segment == NULL || segment_size < 4U || segment[0] != 0xffU)
        return 0;
    while (marker_index < segment_size && segment[marker_index] == 0xffU)
        ++marker_index;
    if (marker_index == 0U || marker_index + 3U > segment_size) return 0;
    marker = segment[marker_index];
    if (!is_metadata_marker(marker)) return 0;
    length = ((size_t)segment[marker_index + 1U] << 8) |
             (size_t)segment[marker_index + 2U];
    if (length < 2U) return 0;
    return length == segment_size - marker_index - 1U;
}

static tors_jp_status measure_restored_size(
    const uint8_t *stripped, size_t stripped_size,
    const uint8_t *metadata, size_t metadata_size,
    size_t *restored_size
) {
    size_t offset = 0U, cursor = 0U, total = 0U;
    tors_jp_status status;
    uint16_t type;
    const uint8_t *value;
    size_t value_size;

    if (stripped_size != 0U && stripped == NULL) return TORS_JP_INVALID_ARGUMENT;
    for (;;) {
        size_t insertion_offset, segment_size, gap;
        uint64_t offset64;

        status = tors_jp_tlv_next(metadata, metadata_size, &offset,
                                  &type, &value, &value_size);
        if (status == TORS_JP_END_OF_METADATA) break;
        if (status != TORS_JP_OK) return TORS_JP_CORRUPT_CONTAINER;
        if (type != TORS_JP_TLV_JPEG_MARKER || value_size < 12U)
            return TORS_JP_CORRUPT_CONTAINER;
        offset64 = get_u64le(value);
        if (offset64 > (uint64_t)SIZE_MAX) return TORS_JP_CORRUPT_CONTAINER;
        insertion_offset = (size_t)offset64;
        segment_size = value_size - 8U;
        if (insertion_offset < cursor || insertion_offset > stripped_size ||
            !valid_metadata_segment(value + 8U, segment_size))
            return TORS_JP_CORRUPT_CONTAINER;

        gap = insertion_offset - cursor;
        if (gap > SIZE_MAX - total || segment_size > SIZE_MAX - total - gap)
            return TORS_JP_SIZE_OVERFLOW;
        total += gap + segment_size;
        cursor = insertion_offset;
    }

    if (stripped_size - cursor > SIZE_MAX - total)
        return TORS_JP_SIZE_OVERFLOW;
    total += stripped_size - cursor;
    *restored_size = total;
    return TORS_JP_OK;
}

tors_jp_status tors_jp_jpeg_restore(
    const uint8_t *stripped, size_t stripped_size,
    const uint8_t *metadata_tlv, size_t metadata_size,
    uint8_t *jpeg, size_t jpeg_capacity, size_t *jpeg_size
) {
    size_t needed = 0U, offset = 0U, cursor = 0U, written = 0U;
    tors_jp_status status;
    uint16_t type;
    const uint8_t *value;
    size_t value_size;

    if (jpeg_size == NULL || (metadata_size != 0U && metadata_tlv == NULL))
        return TORS_JP_INVALID_ARGUMENT;
    *jpeg_size = 0U;
    status = measure_restored_size(stripped, stripped_size,
                                   metadata_tlv, metadata_size, &needed);
    if (status != TORS_JP_OK) return status;
    if (jpeg_capacity < needed) return TORS_JP_BUFFER_TOO_SMALL;
    if (needed != 0U && jpeg == NULL) return TORS_JP_INVALID_ARGUMENT;

    for (;;) {
        size_t insertion_offset, segment_size, gap;
        status = tors_jp_tlv_next(metadata_tlv, metadata_size, &offset,
                                  &type, &value, &value_size);
        if (status == TORS_JP_END_OF_METADATA) break;
        if (status != TORS_JP_OK) return TORS_JP_CORRUPT_CONTAINER;
        insertion_offset = (size_t)get_u64le(value);
        segment_size = value_size - 8U;
        gap = insertion_offset - cursor;
        if (gap != 0U) memcpy(jpeg + written, stripped + cursor, gap);
        written += gap;
        memcpy(jpeg + written, value + 8U, segment_size);
        written += segment_size;
        cursor = insertion_offset;
    }
    if (stripped_size > cursor)
        memcpy(jpeg + written, stripped + cursor, stripped_size - cursor);
    written += stripped_size - cursor;
    *jpeg_size = written;
    return written == needed ? TORS_JP_OK : TORS_JP_CORRUPT_CONTAINER;
}
