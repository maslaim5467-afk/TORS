#include "tors/tors_jp.h"

#include <limits.h>
#include <string.h>

static void put_u16le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)(v >> 8);
}

static void put_u64le(uint8_t *p, uint64_t v) {
    unsigned i;
    for (i = 0U; i < 8U; ++i) p[i] = (uint8_t)(v >> (i * 8U));
}

static uint16_t get_u16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint64_t get_u64le(const uint8_t *p) {
    uint64_t v = 0U;
    unsigned i;
    for (i = 0U; i < 8U; ++i) v |= (uint64_t)p[i] << (i * 8U);
    return v;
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
    if (metadata_size > UINT64_MAX || jpeg_size > UINT64_MAX)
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
    size_t msize, jsize, expected;
    if (container == NULL || metadata_size == NULL || jpeg_size == NULL)
        return TORS_JP_INVALID_ARGUMENT;
    *metadata_size = 0U;
    *jpeg_size = 0U;
    if (container_size < TORS_JP_HEADER_SIZE ||
        memcmp(container, magic, sizeof magic) != 0 ||
        get_u16le(container + 8U) != TORS_JP_VERSION ||
        get_u16le(container + 10U) != 0U)
        return TORS_JP_CORRUPT_CONTAINER;
    m64 = get_u64le(container + 12U);
    j64 = get_u64le(container + 20U);
    if (m64 > (uint64_t)SIZE_MAX || j64 > (uint64_t)SIZE_MAX)
        return TORS_JP_CORRUPT_CONTAINER;
    msize = (size_t)m64;
    jsize = (size_t)j64;
    if (msize > SIZE_MAX - TORS_JP_HEADER_SIZE ||
        jsize > SIZE_MAX - TORS_JP_HEADER_SIZE - msize)
        return TORS_JP_CORRUPT_CONTAINER;
    expected = TORS_JP_HEADER_SIZE + msize + jsize;
    if (expected != container_size) return TORS_JP_CORRUPT_CONTAINER;
    if ((msize != 0U && metadata == NULL) ||
        (jsize != 0U && jpeg == NULL)) return TORS_JP_INVALID_ARGUMENT;
    if (metadata_capacity < msize || jpeg_capacity < jsize)
        return TORS_JP_BUFFER_TOO_SMALL;
    if (msize != 0U) memcpy(metadata, container + TORS_JP_HEADER_SIZE, msize);
    if (jsize != 0U)
        memcpy(jpeg, container + TORS_JP_HEADER_SIZE + msize, jsize);
    *metadata_size = msize;
    *jpeg_size = jsize;
    return TORS_JP_OK;
}
