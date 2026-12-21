#include "tors/formats/png/png_container.h"

#include "tors/formats/png/png_inspect.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define TPNG_MAGIC "TPNG"
#define TPNG_VERSION_MAJOR 1U
#define TPNG_VERSION_MINOR 0U
#define TPNG_CODEC_RAW 0U
#define TPNG_CODEC_GZIP 1U
#define TPNG_FLAG_EXACT_BYTES 0x01U

static void write_be16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void write_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void write_be64(uint8_t *p, uint64_t value) {
    unsigned int i;
    for (i = 0U; i < 8U; ++i) {
        p[i] = (uint8_t)(value >> (56U - 8U * i));
    }
}

static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t read_be64(const uint8_t *p) {
    uint64_t value = 0U;
    unsigned int i;
    for (i = 0U; i < 8U; ++i) {
        value = (value << 8) | p[i];
    }
    return value;
}

static uint32_t crc32_bytes(const uint8_t *data, size_t size) {
    uLong crc = crc32(0L, Z_NULL, 0);
    size_t offset = 0U;
    while (offset < size) {
        uInt amount = (size - offset > (size_t)UINT_MAX) ?
            UINT_MAX : (uInt)(size - offset);
        crc = crc32(crc, data + offset, amount);
        offset += amount;
    }
    return (uint32_t)crc;
}

static tors_png_container_status gzip_compress(
    const uint8_t *input, size_t input_size,
    uint8_t **compressed, size_t *compressed_size) {
    z_stream stream;
    uLong bound;
    uint8_t *buffer;
    int result;

    *compressed = NULL;
    *compressed_size = 0U;
    if (input_size > (size_t)UINT_MAX) {
        return TORS_PNG_CONTAINER_SIZE_OVERFLOW;
    }

    memset(&stream, 0, sizeof(stream));
    result = deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED,
        MAX_WBITS + 16, 8, Z_DEFAULT_STRATEGY);
    if (result != Z_OK) {
        return result == Z_MEM_ERROR ? TORS_PNG_CONTAINER_OUT_OF_MEMORY :
            TORS_PNG_CONTAINER_COMPRESSION_ERROR;
    }

    bound = deflateBound(&stream, (uLong)input_size);
    if (bound == 0UL || bound > (uLong)UINT_MAX) {
        (void)deflateEnd(&stream);
        return TORS_PNG_CONTAINER_SIZE_OVERFLOW;
    }
    buffer = (uint8_t *)malloc((size_t)bound);
    if (buffer == NULL) {
        (void)deflateEnd(&stream);
        return TORS_PNG_CONTAINER_OUT_OF_MEMORY;
    }

    stream.next_in = (Bytef *)(uintptr_t)input;
    stream.avail_in = (uInt)input_size;
    stream.next_out = buffer;
    stream.avail_out = (uInt)bound;
    result = deflate(&stream, Z_FINISH);
    if (result != Z_STREAM_END || stream.total_in != input_size) {
        free(buffer);
        (void)deflateEnd(&stream);
        return TORS_PNG_CONTAINER_COMPRESSION_ERROR;
    }

    *compressed_size = (size_t)stream.total_out;
    *compressed = buffer;
    (void)deflateEnd(&stream);
    return TORS_PNG_CONTAINER_OK;
}

static tors_png_container_status gzip_decompress(
    const uint8_t *input, size_t input_size,
    uint8_t *output, size_t output_size) {
    z_stream stream;
    int result;

    if (input_size > (size_t)UINT_MAX || output_size > (size_t)UINT_MAX) {
        return TORS_PNG_CONTAINER_SIZE_OVERFLOW;
    }
    memset(&stream, 0, sizeof(stream));
    result = inflateInit2(&stream, MAX_WBITS + 16);
    if (result != Z_OK) {
        return result == Z_MEM_ERROR ? TORS_PNG_CONTAINER_OUT_OF_MEMORY :
            TORS_PNG_CONTAINER_COMPRESSION_ERROR;
    }

    stream.next_in = (Bytef *)(uintptr_t)input;
    stream.avail_in = (uInt)input_size;
    stream.next_out = output;
    stream.avail_out = (uInt)output_size;
    result = inflate(&stream, Z_FINISH);
    if (result != Z_STREAM_END || stream.total_in != input_size ||
        stream.total_out != output_size) {
        (void)inflateEnd(&stream);
        return TORS_PNG_CONTAINER_COMPRESSION_ERROR;
    }
    (void)inflateEnd(&stream);
    return TORS_PNG_CONTAINER_OK;
}

static void fill_report(tors_png_container_report *report,
    tors_png_container_codec codec, uint64_t original_size,
    uint64_t payload_size, uint32_t original_crc) {
    if (report != NULL) {
        report->codec = codec;
        report->original_size = original_size;
        report->payload_size = payload_size;
        report->container_size =
            (uint64_t)TORS_PNG_CONTAINER_HEADER_SIZE + payload_size;
        report->original_crc32 = original_crc;
    }
}

tors_png_container_status tors_png_container_encode(
    const uint8_t *png, size_t png_size,
    uint8_t *output, size_t output_capacity,
    size_t *required_output_bytes,
    tors_png_container_report *report) {
    tors_png_report png_report;
    tors_png_container_status status;
    uint8_t *compressed = NULL;
    size_t compressed_size = 0U;
    size_t payload_size;
    size_t container_size;
    uint8_t codec;
    uint32_t original_crc;

    if (png == NULL || required_output_bytes == NULL || png_size == 0U) {
        return TORS_PNG_CONTAINER_INVALID_ARGUMENT;
    }
    *required_output_bytes = 0U;
    if (png_size > (size_t)UINT_MAX ||
        png_size > SIZE_MAX - TORS_PNG_CONTAINER_HEADER_SIZE) {
        return TORS_PNG_CONTAINER_SIZE_OVERFLOW;
    }
    if (tors_png_inspect(png, png_size, &png_report) != TORS_PNG_OK) {
        return TORS_PNG_CONTAINER_INVALID_PNG;
    }

    status = gzip_compress(png, png_size, &compressed, &compressed_size);
    if (status != TORS_PNG_CONTAINER_OK) {
        return status;
    }

    /* Include the complete envelope when deciding whether compression wins. */
    if (compressed_size <= SIZE_MAX - TORS_PNG_CONTAINER_HEADER_SIZE &&
        compressed_size + TORS_PNG_CONTAINER_HEADER_SIZE < png_size) {
        codec = TPNG_CODEC_GZIP;
        payload_size = compressed_size;
    } else {
        codec = TPNG_CODEC_RAW;
        payload_size = png_size;
    }
    container_size = TORS_PNG_CONTAINER_HEADER_SIZE + payload_size;
    *required_output_bytes = container_size;
    original_crc = crc32_bytes(png, png_size);
    fill_report(report, (tors_png_container_codec)codec, (uint64_t)png_size,
        (uint64_t)payload_size, original_crc);

    if (output == NULL || output_capacity < container_size) {
        free(compressed);
        return TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL;
    }

    memset(output, 0, TORS_PNG_CONTAINER_HEADER_SIZE);
    memcpy(output, TPNG_MAGIC, 4U);
    output[4] = TPNG_VERSION_MAJOR;
    output[5] = TPNG_VERSION_MINOR;
    output[6] = codec;
    output[7] = TPNG_FLAG_EXACT_BYTES;
    write_be16(output + 8U, TORS_PNG_CONTAINER_HEADER_SIZE);
    write_be16(output + 10U, 0U);
    write_be64(output + 12U, (uint64_t)png_size);
    write_be64(output + 20U, (uint64_t)payload_size);
    write_be32(output + 28U, original_crc);
    write_be32(output + 32U, crc32_bytes(output, 32U));

    if (codec == TPNG_CODEC_GZIP) {
        memcpy(output + TORS_PNG_CONTAINER_HEADER_SIZE, compressed,
            compressed_size);
    } else {
        memcpy(output + TORS_PNG_CONTAINER_HEADER_SIZE, png, png_size);
    }
    free(compressed);
    return TORS_PNG_CONTAINER_OK;
}

tors_png_container_status tors_png_container_decode(
    const uint8_t *container, size_t container_size,
    uint8_t *output, size_t output_capacity,
    size_t *required_output_bytes,
    tors_png_container_report *report) {
    uint8_t codec;
    uint64_t original_size64;
    uint64_t payload_size64;
    size_t original_size;
    size_t payload_size;
    uint32_t expected_crc;
    uint32_t header_crc;
    tors_png_container_status status;
    tors_png_report png_report;

    if (container == NULL || required_output_bytes == NULL) {
        return TORS_PNG_CONTAINER_INVALID_ARGUMENT;
    }
    *required_output_bytes = 0U;
    if (container_size < TORS_PNG_CONTAINER_HEADER_SIZE ||
        memcmp(container, TPNG_MAGIC, 4U) != 0 ||
        container[4] != TPNG_VERSION_MAJOR ||
        container[5] != TPNG_VERSION_MINOR ||
        container[7] != TPNG_FLAG_EXACT_BYTES ||
        read_be16(container + 8U) != TORS_PNG_CONTAINER_HEADER_SIZE ||
        read_be16(container + 10U) != 0U) {
        return TORS_PNG_CONTAINER_BAD_HEADER;
    }

    header_crc = read_be32(container + 32U);
    if (header_crc != crc32_bytes(container, 32U)) {
        return TORS_PNG_CONTAINER_BAD_HEADER;
    }

    codec = container[6];
    if (codec != TPNG_CODEC_RAW && codec != TPNG_CODEC_GZIP) {
        return TORS_PNG_CONTAINER_UNSUPPORTED_CODEC;
    }
    original_size64 = read_be64(container + 12U);
    payload_size64 = read_be64(container + 20U);
    if (original_size64 == 0U || original_size64 > (uint64_t)SIZE_MAX ||
        payload_size64 > (uint64_t)SIZE_MAX ||
        payload_size64 != (uint64_t)(container_size -
            TORS_PNG_CONTAINER_HEADER_SIZE)) {
        return TORS_PNG_CONTAINER_BAD_HEADER;
    }

    original_size = (size_t)original_size64;
    payload_size = (size_t)payload_size64;
    expected_crc = read_be32(container + 28U);
    if (codec == TPNG_CODEC_RAW && payload_size != original_size) {
        return TORS_PNG_CONTAINER_BAD_HEADER;
    }
    fill_report(report, (tors_png_container_codec)codec, original_size64,
        payload_size64, expected_crc);
    *required_output_bytes = original_size;

    if (output == NULL || output_capacity < original_size) {
        return TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL;
    }

    if (codec == TPNG_CODEC_RAW) {
        memcpy(output, container + TORS_PNG_CONTAINER_HEADER_SIZE,
            original_size);
    } else {
        status = gzip_decompress(
            container + TORS_PNG_CONTAINER_HEADER_SIZE, payload_size,
            output, original_size);
        if (status != TORS_PNG_CONTAINER_OK) {
            return status;
        }
    }

    if (crc32_bytes(output, original_size) != expected_crc) {
        return TORS_PNG_CONTAINER_BAD_CHECKSUM;
    }
    if (tors_png_inspect(output, original_size, &png_report) != TORS_PNG_OK) {
        return TORS_PNG_CONTAINER_INVALID_PNG;
    }
    return TORS_PNG_CONTAINER_OK;
}

const char *tors_png_container_status_string(
    tors_png_container_status status) {
    switch (status) {
    case TORS_PNG_CONTAINER_OK: return "ok";
    case TORS_PNG_CONTAINER_INVALID_ARGUMENT: return "invalid argument";
    case TORS_PNG_CONTAINER_INVALID_PNG: return "invalid PNG";
    case TORS_PNG_CONTAINER_BAD_HEADER: return "bad TORS-PNG header";
    case TORS_PNG_CONTAINER_BAD_CHECKSUM: return "checksum mismatch";
    case TORS_PNG_CONTAINER_UNSUPPORTED_CODEC: return "unsupported codec";
    case TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL: return "output buffer too small";
    case TORS_PNG_CONTAINER_SIZE_OVERFLOW: return "size overflow";
    case TORS_PNG_CONTAINER_OUT_OF_MEMORY: return "out of memory";
    case TORS_PNG_CONTAINER_COMPRESSION_ERROR: return "compression error";
    default: return "unknown status";
    }
}
