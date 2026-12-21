#include "tors/tors_jp.h"

#include <limits.h>
#include <string.h>

static void put_u16le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put_u64le(uint8_t *p, uint64_t v) {
    unsigned i;
    for (i = 0U; i < 8U; ++i) p[i] = (uint8_t)(v >> (i * 8U));
}

static uint16_t get_u16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_u32le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t get_u64le(const uint8_t *p) {
    uint64_t v = 0U;
    unsigned i;
    for (i = 0U; i < 8U; ++i) v |= (uint64_t)p[i] << (i * 8U);
    return v;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t size) {
    size_t i;
    unsigned bit;
    for (i = 0U; i < size; ++i) {
        crc ^= (uint32_t)data[i];
        for (bit = 0U; bit < 8U; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0xedb88320U & mask);
        }
    }
    return crc;
}

static uint32_t container_crc32(const uint8_t *container, size_t header_size,
                                size_t metadata_size, size_t jpeg_size) {
    uint32_t crc = 0xffffffffU;
    /* Cover version, flags, and both declared section lengths. */
    crc = crc32_update(crc, container + 8U, 20U);
    crc = crc32_update(crc, container + header_size, metadata_size);
    crc = crc32_update(crc, container + header_size + metadata_size, jpeg_size);
    return crc ^ 0xffffffffU;
}

tors_jp_status tors_jp_pack(
    const uint8_t *metadata, size_t metadata_size,
    const uint8_t *jpeg, size_t jpeg_size,
    uint8_t *output, size_t output_capacity, size_t *output_size
) {
    size_t total;
    static const uint8_t magic[8] = {'T','O','R','S','J','P','0','1'};
    if (output_size == NULL || output == NULL ||
        (metadata_size != 0U && metadata == NULL) ||
        (jpeg_size != 0U && jpeg == NULL)) return TORS_JP_INVALID_ARGUMENT;
    *output_size = 0U;
    if (metadata_size > SIZE_MAX - TORS_JP_HEADER_SIZE ||
        jpeg_size > SIZE_MAX - TORS_JP_HEADER_SIZE - metadata_size)
        return TORS_JP_SIZE_OVERFLOW;
    total = TORS_JP_HEADER_SIZE + metadata_size + jpeg_size;
    if (output_capacity < total) return TORS_JP_BUFFER_TOO_SMALL;

    memcpy(output, magic, sizeof magic);
    put_u16le(output + 8U, (uint16_t)TORS_JP_VERSION);
    put_u16le(output + 10U, 0U);
    put_u64le(output + 12U, (uint64_t)metadata_size);
    put_u64le(output + 20U, (uint64_t)jpeg_size);
    if (metadata_size != 0U)
        memcpy(output + TORS_JP_HEADER_SIZE, metadata, metadata_size);
    if (jpeg_size != 0U)
        memcpy(output + TORS_JP_HEADER_SIZE + metadata_size, jpeg, jpeg_size);
    put_u32le(output + 28U,
              container_crc32(output, TORS_JP_HEADER_SIZE, metadata_size, jpeg_size));
    *output_size = total;
    return TORS_JP_OK;
}

tors_jp_status tors_jp_unpack(
    const uint8_t *container, size_t container_size,
    uint8_t *metadata, size_t metadata_capacity, size_t *metadata_size,
    uint8_t *jpeg, size_t jpeg_capacity, size_t *jpeg_size
) {
    static const uint8_t magic[8] = {'T','O','R','S','J','P','0','1'};
    uint64_t m64, j64;
    size_t header_size, msize, jsize, expected;
    uint16_t version;
    if (container == NULL || metadata_size == NULL || jpeg_size == NULL)
        return TORS_JP_INVALID_ARGUMENT;
    *metadata_size = 0U;
    *jpeg_size = 0U;
    if (container_size < TORS_JP_V1_HEADER_SIZE ||
        memcmp(container, magic, sizeof magic) != 0)
        return TORS_JP_CORRUPT_CONTAINER;

    version = get_u16le(container + 8U);
    if (get_u16le(container + 10U) != 0U)
        return TORS_JP_CORRUPT_CONTAINER;
    if (version == 1U) {
        header_size = TORS_JP_V1_HEADER_SIZE;
    } else if (version == TORS_JP_VERSION) {
        if (container_size < TORS_JP_HEADER_SIZE)
            return TORS_JP_CORRUPT_CONTAINER;
        header_size = TORS_JP_HEADER_SIZE;
    } else {
        return TORS_JP_CORRUPT_CONTAINER;
    }

    m64 = get_u64le(container + 12U);
    j64 = get_u64le(container + 20U);
    if (m64 > (uint64_t)SIZE_MAX || j64 > (uint64_t)SIZE_MAX)
        return TORS_JP_CORRUPT_CONTAINER;
    msize = (size_t)m64;
    jsize = (size_t)j64;
    if (msize > SIZE_MAX - header_size ||
        jsize > SIZE_MAX - header_size - msize)
        return TORS_JP_CORRUPT_CONTAINER;
    expected = header_size + msize + jsize;
    if (expected != container_size) return TORS_JP_CORRUPT_CONTAINER;
    if (version == TORS_JP_VERSION &&
        get_u32le(container + 28U) !=
            container_crc32(container, header_size, msize, jsize))
        return TORS_JP_CORRUPT_CONTAINER;
    if ((msize != 0U && metadata == NULL) ||
        (jsize != 0U && jpeg == NULL)) return TORS_JP_INVALID_ARGUMENT;
    if (metadata_capacity < msize || jpeg_capacity < jsize)
        return TORS_JP_BUFFER_TOO_SMALL;
    if (msize != 0U) memcpy(metadata, container + header_size, msize);
    if (jsize != 0U)
        memcpy(jpeg, container + header_size + msize, jsize);
    *metadata_size = msize;
    *jpeg_size = jsize;
    return TORS_JP_OK;
}

tors_jp_status tors_jp_tlv_write(
    uint16_t type,
    const uint8_t *value, size_t value_size,
    uint8_t *output, size_t output_capacity, size_t *written
) {
    size_t total;
    if (written == NULL || output == NULL ||
        (value_size != 0U && value == NULL))
        return TORS_JP_INVALID_ARGUMENT;
    *written = 0U;
    if (type == 0U) return TORS_JP_INVALID_ARGUMENT;
    if (value_size > (size_t)UINT32_MAX ||
        value_size > SIZE_MAX - TORS_JP_TLV_HEADER_SIZE)
        return TORS_JP_SIZE_OVERFLOW;
    total = TORS_JP_TLV_HEADER_SIZE + value_size;
    if (output_capacity < total) return TORS_JP_BUFFER_TOO_SMALL;

    put_u16le(output, type);
    put_u32le(output + 2U, (uint32_t)value_size);
    if (value_size != 0U)
        memcpy(output + TORS_JP_TLV_HEADER_SIZE, value, value_size);
    *written = total;
    return TORS_JP_OK;
}

tors_jp_status tors_jp_tlv_next(
    const uint8_t *metadata, size_t metadata_size, size_t *offset,
    uint16_t *type, const uint8_t **value, size_t *value_size
) {
    size_t remaining, record_value_size;
    uint16_t record_type;
    uint32_t length;
    if (offset == NULL || type == NULL || value == NULL || value_size == NULL ||
        (metadata_size != 0U && metadata == NULL))
        return TORS_JP_INVALID_ARGUMENT;

    *type = 0U;
    *value = NULL;
    *value_size = 0U;
    if (*offset > metadata_size) return TORS_JP_CORRUPT_CONTAINER;
    if (*offset == metadata_size) return TORS_JP_END_OF_METADATA;

    remaining = metadata_size - *offset;
    if (remaining < TORS_JP_TLV_HEADER_SIZE)
        return TORS_JP_CORRUPT_CONTAINER;

    record_type = get_u16le(metadata + *offset);
    length = get_u32le(metadata + *offset + 2U);
    if (record_type == 0U) return TORS_JP_CORRUPT_CONTAINER;
    if ((uint64_t)length > (uint64_t)(remaining - TORS_JP_TLV_HEADER_SIZE))
        return TORS_JP_CORRUPT_CONTAINER;

    record_value_size = (size_t)length;
    *type = record_type;
    *value = metadata + *offset + TORS_JP_TLV_HEADER_SIZE;
    *value_size = record_value_size;
    *offset += TORS_JP_TLV_HEADER_SIZE + record_value_size;
    return TORS_JP_OK;
}
