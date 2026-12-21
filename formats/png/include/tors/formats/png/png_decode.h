#ifndef TORS_FORMATS_PNG_PNG_DECODE_H
#define TORS_FORMATS_PNG_PNG_DECODE_H
#include <stddef.h>
#include <stdint.h>
#include "tors/formats/png/png_inspect.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum tors_png_decode_status {
    TORS_PNG_DECODE_OK = 0,
    TORS_PNG_DECODE_INVALID_ARGUMENT,
    TORS_PNG_DECODE_INVALID_PNG,
    TORS_PNG_DECODE_UNSUPPORTED_INTERLACE,
    TORS_PNG_DECODE_OUTPUT_TOO_SMALL,
    TORS_PNG_DECODE_SIZE_OVERFLOW,
    TORS_PNG_DECODE_OUT_OF_MEMORY,
    TORS_PNG_DECODE_ZLIB_ERROR,
    TORS_PNG_DECODE_BAD_FILTER
} tors_png_decode_status;
/*
 * Decodes non-interlaced and Adam7 PNGs to unfiltered packed raster scanlines.
 * No per-row filter bytes or color conversion are emitted; sub-byte samples
 * remain packed and 16-bit samples retain PNG big-endian byte order.
 */
tors_png_decode_status tors_png_decode_scanlines(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report);
/*
 * Decode to tightly packed RGBA8 pixels. Palette indices are expanded,
 * tRNS transparency is applied, and 16-bit samples are rounded to 8-bit.
 * The output size is width * height * 4 bytes.
 */
tors_png_decode_status tors_png_decode_rgba8(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report);
/*
 * Decode to tightly packed RGBA16 pixels. Each channel is serialized as
 * two big-endian bytes, in R, G, B, A order, independent of host byte order.
 * 16-bit source samples are preserved exactly; 8-bit and lower-depth samples
 * are expanded to the full 0..65535 range. Palette entries and palette alpha
 * are expanded from 8 to 16 bits. tRNS keys are matched against source samples.
 * The output size is width * height * 8 bytes.
 */
tors_png_decode_status tors_png_decode_rgba16(
    const uint8_t *png, size_t png_size, uint8_t *output,
    size_t output_capacity, size_t *required_output_bytes,
    tors_png_report *report);
const char *tors_png_decode_status_string(tors_png_decode_status status);
#ifdef __cplusplus
}
#endif
#endif
