#ifndef TORS_FORMATS_PNG_PNG_INSPECT_H
#define TORS_FORMATS_PNG_PNG_INSPECT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum tors_png_status {
    TORS_PNG_OK = 0,
    TORS_PNG_INVALID_ARGUMENT,
    TORS_PNG_BAD_SIGNATURE,
    TORS_PNG_TRUNCATED,
    TORS_PNG_BAD_CHUNK_ORDER,
    TORS_PNG_BAD_CRC,
    TORS_PNG_BAD_IHDR,
    TORS_PNG_MISSING_IEND
} tors_png_status;

typedef struct tors_png_report {
    uint32_t width;
    uint32_t height;
    uint32_t chunk_count;
    uint64_t idat_payload_bytes;
    uint8_t bit_depth;
    uint8_t color_type;
    uint8_t compression_method;
    uint8_t filter_method;
    uint8_t interlace_method;
} tors_png_report;

/* Inspect PNG container structure and chunk CRCs; does not decode image pixels. */
tors_png_status tors_png_inspect(const uint8_t *data, size_t size,
    tors_png_report *report);

const char *tors_png_status_string(tors_png_status status);

#ifdef __cplusplus
}
#endif

#endif
