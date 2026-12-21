#include "tors/formats/png/png_inspect.h"

#include <stdio.h>
#include <string.h>
#include <zlib.h>

static void put_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static size_t append_chunk(uint8_t *out, size_t offset, const char type[4],
    const uint8_t *payload, uint32_t length) {
    uLong crc;
    put_be32(out + offset, length);
    memcpy(out + offset + 4U, type, 4U);
    if (length != 0U) memcpy(out + offset + 8U, payload, length);
    crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)(out + offset + 4U), 4U + length);
    put_be32(out + offset + 8U + length, (uint32_t)crc);
    return offset + 12U + length;
}

static void refresh_ihdr_crc(uint8_t *png) {
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, png + 12U, 17U);
    put_be32(png + 29U, (uint32_t)crc);
}


static size_t insert_before_idat(uint8_t *png, size_t size,
    const char type[4], const uint8_t *payload, uint32_t length) {
    uint8_t temporary[256];
    size_t offset = 8U, inserted;
    while (offset + 12U <= size) {
        uint32_t chunk_length =
            ((uint32_t)png[offset] << 24) |
            ((uint32_t)png[offset + 1U] << 16) |
            ((uint32_t)png[offset + 2U] << 8) | png[offset + 3U];
        if (memcmp(png + offset + 4U, "IDAT", 4U) == 0) break;
        offset += (size_t)chunk_length + 12U;
    }
    if (offset + 12U > size || size + length + 12U > sizeof(temporary))
        return 0U;
    memcpy(temporary, png, offset);
    inserted = append_chunk(temporary, offset, type, payload, length);
    memcpy(temporary + inserted, png + offset, size - offset);
    memcpy(png, temporary, inserted + size - offset);
    return inserted + size - offset;
}

static size_t make_png(uint8_t *out) {
    static const uint8_t signature[8] =
        {0x89U, 0x50U, 0x4eU, 0x47U, 0x0dU, 0x0aU, 0x1aU, 0x0aU};
    uint8_t ihdr[13] = {0U};
    const uint8_t compressed_stub[2] = {0x78U, 0x9cU};
    size_t offset = 8U;
    memcpy(out, signature, sizeof(signature));
    put_be32(ihdr, 2U);
    put_be32(ihdr + 4U, 3U);
    ihdr[8] = 8U;
    ihdr[9] = 2U;
    offset = append_chunk(out, offset, "IHDR", ihdr, 13U);
    offset = append_chunk(out, offset, "IDAT", compressed_stub, 2U);
    offset = append_chunk(out, offset, "IEND", NULL, 0U);
    return offset;
}

int main(void) {
    uint8_t png[128];
    size_t size = make_png(png);
    tors_png_report report;

    if (tors_png_inspect(png, size, &report) != TORS_PNG_OK ||
        report.width != 2U || report.height != 3U ||
        report.bit_depth != 8U || report.color_type != 2U ||
        report.chunk_count != 3U || report.idat_payload_bytes != 2U) {
        fprintf(stderr, "valid PNG structure test failed\n");
        return 1;
    }

    png[29] ^= 0x01U;
    if (tors_png_inspect(png, size, &report) != TORS_PNG_BAD_CRC) {
        fprintf(stderr, "CRC rejection test failed\n");
        return 1;
    }

    size = make_png(png);
    if (tors_png_inspect(png, size - 1U, &report) != TORS_PNG_TRUNCATED) {
        fprintf(stderr, "truncation rejection test failed\n");
        return 1;
    }

    size = make_png(png);
    png[24U] = 4U; /* Illegal bit depth for truecolor (color type 2). */
    refresh_ihdr_crc(png);
    if (tors_png_inspect(png, size, &report) != TORS_PNG_BAD_IHDR) {
        fprintf(stderr, "illegal IHDR bit-depth test failed\n");
        return 1;
    }

    size = make_png(png);
    memcpy(png + 37U, "ABcD", 4U); /* Reserved bit set in third type byte. */
    {
        uLong crc = crc32(0L, Z_NULL, 0);
        crc = crc32(crc, png + 37U, 6U);
        put_be32(png + 43U, (uint32_t)crc);
    }
    if (tors_png_inspect(png, size, &report) != TORS_PNG_BAD_CHUNK_ORDER) {
        fprintf(stderr, "invalid chunk-type test failed\n");
        return 1;
    }


    /* Truecolor tRNS requires exactly six bytes and must be unique. */
    {
        static const uint8_t valid_key[6] = {0U, 1U, 0U, 2U, 0U, 3U};
        static const uint8_t short_key[5] = {0U, 1U, 0U, 2U, 0U};
        static const uint8_t palette[3] = {1U, 2U, 3U};
        size = make_png(png);
        size = insert_before_idat(png, size, "tRNS",
            valid_key, sizeof(valid_key));
        if (size == 0U ||
            tors_png_inspect(png, size, &report) != TORS_PNG_OK) {
            fprintf(stderr, "valid truecolor tRNS test failed\n");
            return 1;
        }
        size = make_png(png);
        size = insert_before_idat(png, size, "tRNS",
            short_key, sizeof(short_key));
        if (size == 0U ||
            tors_png_inspect(png, size, &report) != TORS_PNG_BAD_CHUNK_ORDER) {
            fprintf(stderr, "invalid truecolor tRNS length test failed\n");
            return 1;
        }
        size = make_png(png);
        size = insert_before_idat(png, size, "tRNS",
            valid_key, sizeof(valid_key));
        size = insert_before_idat(png, size, "tRNS",
            valid_key, sizeof(valid_key));
        if (size == 0U ||
            tors_png_inspect(png, size, &report) != TORS_PNG_BAD_CHUNK_ORDER) {
            fprintf(stderr, "duplicate tRNS test failed\n");
            return 1;
        }
    }

    /* If truecolor PLTE is present, it must precede tRNS. */
    {
        static const uint8_t key[6] = {0U, 0U, 0U, 0U, 0U, 0U};
        size = make_png(png);
        size = insert_before_idat(png, size, "tRNS", key, sizeof(key));
        size = insert_before_idat(png, size, "PLTE", palette, sizeof(palette));
        if (size == 0U ||
            tors_png_inspect(png, size, &report) != TORS_PNG_BAD_CHUNK_ORDER) {
            fprintf(stderr, "PLTE before tRNS ordering test failed\\n");
            return 1;
        }
    }

    /* Alpha-bearing color types must not contain a tRNS chunk. */
    {
        static const uint8_t key[6] = {0U, 0U, 0U, 0U, 0U, 0U};
        size = make_png(png);
        png[25U] = 6U; /* RGBA */
        refresh_ihdr_crc(png);
        size = insert_before_idat(png, size, "tRNS", key, sizeof(key));
        if (size == 0U ||
            tors_png_inspect(png, size, &report) != TORS_PNG_BAD_CHUNK_ORDER) {
            fprintf(stderr, "tRNS forbidden for RGBA test failed\n");
            return 1;
        }
    }

    puts("TORS PNG inspector tests: PASS");
    return 0;
}
