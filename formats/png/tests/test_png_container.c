#include "tors/formats/png/png_container.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void write_be32_test(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static int append_chunk(uint8_t **png, size_t *png_size,
    const char type[4], const uint8_t *payload, size_t payload_size) {
    uint8_t *next;
    size_t new_size;
    uLong crc;

    if (payload_size > 0x7fffffffU ||
        *png_size > SIZE_MAX - 12U ||
        payload_size > SIZE_MAX - *png_size - 12U) return 0;
    new_size = *png_size + payload_size + 12U;
    next = (uint8_t *)realloc(*png, new_size);
    if (next == NULL) return 0;
    *png = next;
    write_be32_test(next + *png_size, (uint32_t)payload_size);
    memcpy(next + *png_size + 4U, type, 4U);
    if (payload_size != 0U) {
        memcpy(next + *png_size + 8U, payload, payload_size);
    }
    crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, next + *png_size + 4U, 4U);
    if (payload_size != 0U) {
        crc = crc32(crc, payload, (uInt)payload_size);
    }
    write_be32_test(next + *png_size + 8U + payload_size, (uint32_t)crc);
    *png_size = new_size;
    return 1;
}

static int make_png(uint8_t **png, size_t *png_size, int with_text) {
    static const uint8_t signature[8] = {
        137U, 80U, 78U, 71U, 13U, 10U, 26U, 10U
    };
    uint8_t ihdr[13] = {
        0U, 0U, 0U, 1U, 0U, 0U, 0U, 1U, 8U, 2U, 0U, 0U, 0U
    };
    uint8_t scanline[4] = {0U, 255U, 0U, 0U};
    uint8_t *idat;
    uLongf idat_size = compressBound(sizeof(scanline));
    uint8_t *text = NULL;
    size_t text_size = 0U;
    int ok = 0;

    *png = (uint8_t *)malloc(sizeof(signature));
    if (*png == NULL) return 0;
    memcpy(*png, signature, sizeof(signature));
    *png_size = sizeof(signature);

    if (!append_chunk(png, png_size, "IHDR", ihdr, sizeof(ihdr))) goto done;
    if (with_text) {
        text_size = 8U + 4096U;
        text = (uint8_t *)malloc(text_size);
        if (text == NULL) goto done;
        memcpy(text, "Comment", 7U);
        text[7] = 0U;
        memset(text + 8U, 'A', 4096U);
        if (!append_chunk(png, png_size, "tEXt", text, text_size)) goto done;
    }

    idat = (uint8_t *)malloc((size_t)idat_size);
    if (idat == NULL) goto done;
    if (compress2(idat, &idat_size, scanline, sizeof(scanline),
        Z_BEST_COMPRESSION) != Z_OK) {
        free(idat);
        goto done;
    }
    if (!append_chunk(png, png_size, "IDAT", idat, (size_t)idat_size)) {
        free(idat);
        goto done;
    }
    free(idat);
    if (!append_chunk(png, png_size, "IEND", NULL, 0U)) goto done;
    ok = 1;

done:
    free(text);
    if (!ok) {
        free(*png);
        *png = NULL;
        *png_size = 0U;
    }
    return ok;
}

static int round_trip_case(int with_text,
    tors_png_container_codec expected_codec) {
    uint8_t *png = NULL, *container = NULL, *restored = NULL;
    size_t png_size = 0U, container_size = 0U, restored_size = 0U;
    tors_png_container_report report;
    tors_png_container_status status;
    int ok = 0;

    if (!make_png(&png, &png_size, with_text)) goto done;
    container = (uint8_t *)malloc(png_size +
        TORS_PNG_CONTAINER_HEADER_SIZE);
    restored = (uint8_t *)malloc(png_size);
    if (container == NULL || restored == NULL) goto done;

    status = tors_png_container_encode(png, png_size, container,
        png_size + TORS_PNG_CONTAINER_HEADER_SIZE, &container_size, &report);
    if (status != TORS_PNG_CONTAINER_OK || report.codec != expected_codec)
        goto done;
    status = tors_png_container_decode(container, container_size, restored,
        png_size, &restored_size, &report);
    if (status != TORS_PNG_CONTAINER_OK || restored_size != png_size ||
        memcmp(png, restored, png_size) != 0) goto done;
    ok = 1;

done:
    free(png);
    free(container);
    free(restored);
    return ok;
}

int main(void) {
    uint8_t *png = NULL, *container = NULL, *restored = NULL;
    uint8_t *bad = NULL;
    size_t png_size = 0U, container_size = 0U, restored_size = 0U;
    tors_png_container_report report;
    tors_png_container_status status;

    if (!round_trip_case(0, TORS_PNG_CONTAINER_CODEC_RAW)) {
        fprintf(stderr, "RAW fallback round-trip failed\n");
        return 1;
    }
    if (!round_trip_case(1, TORS_PNG_CONTAINER_CODEC_GZIP)) {
        fprintf(stderr, "GZIP selection round-trip failed\n");
        return 1;
    }

    if (!make_png(&png, &png_size, 0)) return 1;
    container = (uint8_t *)malloc(png_size + TORS_PNG_CONTAINER_HEADER_SIZE);
    restored = (uint8_t *)malloc(png_size);
    if (container == NULL || restored == NULL) return 1;
    status = tors_png_container_encode(png, png_size, container,
        png_size + TORS_PNG_CONTAINER_HEADER_SIZE, &container_size, &report);
    if (status != TORS_PNG_CONTAINER_OK) return 1;

    status = tors_png_container_decode(container, container_size, NULL, 0U,
        &restored_size, &report);
    if (status != TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL ||
        restored_size != png_size) {
        fprintf(stderr, "decode size-query test failed\n");
        return 1;
    }

    bad = (uint8_t *)malloc(container_size);
    if (bad == NULL) return 1;
    memcpy(bad, container, container_size);
    bad[32] ^= 1U;
    status = tors_png_container_decode(bad, container_size, restored,
        png_size, &restored_size, NULL);
    if (status != TORS_PNG_CONTAINER_BAD_HEADER) {
        fprintf(stderr, "header CRC rejection test failed\n");
        return 1;
    }

    memcpy(bad, container, container_size);
    bad[container_size - 1U] ^= 1U;
    status = tors_png_container_decode(bad, container_size, restored,
        png_size, &restored_size, NULL);
    if (status != TORS_PNG_CONTAINER_BAD_CHECKSUM) {
        fprintf(stderr, "payload checksum rejection test failed: %s\n",
            tors_png_container_status_string(status));
        return 1;
    }

    memcpy(bad, container, container_size);
    bad[0] = (uint8_t)'X';
    status = tors_png_container_decode(bad, container_size, restored,
        png_size, &restored_size, NULL);
    if (status != TORS_PNG_CONTAINER_BAD_HEADER) {
        fprintf(stderr, "magic rejection test failed\n");
        return 1;
    }

    free(png);
    free(container);
    free(restored);
    free(bad);
    puts("TORS-PNG container tests passed");
    return 0;
}
