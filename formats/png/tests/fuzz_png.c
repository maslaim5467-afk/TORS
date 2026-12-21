#include "tors/formats/png/png_decode.h"

#include <stdint.h>
#include <stdlib.h>

#define TORS_PNG_FUZZ_MAX_INPUT (1024U * 1024U)
#define TORS_PNG_FUZZ_MAX_PIXELS 262144U
#define TORS_PNG_FUZZ_MAX_SCANLINE_BYTES (8U * 1024U * 1024U)
#define TORS_PNG_FUZZ_MAX_RGBA_BYTES (1024U * 1024U)
#define TORS_PNG_FUZZ_MAX_RGBA16_BYTES (2U * 1024U * 1024U)

/*
 * libFuzzer entry point. Inputs are capped before inspection, and dimensions
 * are capped before decoding so malformed headers cannot trigger unbounded
 * allocations during fuzzing.
 */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    tors_png_report report;
    tors_png_decode_status status;
    uint64_t pixels;
    size_t required = 0U;
    uint8_t *output;

    if (data == NULL || size == 0U || size > TORS_PNG_FUZZ_MAX_INPUT)
        return 0;
    if (tors_png_inspect(data, size, &report) != TORS_PNG_OK)
        return 0;

    pixels = (uint64_t)report.width * report.height;
    if (pixels == 0U || pixels > TORS_PNG_FUZZ_MAX_PIXELS)
        return 0;

    status = tors_png_decode_scanlines(data, size, NULL, 0U,
        &required, NULL);
    if (status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL &&
        required <= TORS_PNG_FUZZ_MAX_SCANLINE_BYTES) {
        output = (uint8_t *)malloc(required == 0U ? 1U : required);
        if (output != NULL) {
            (void)tors_png_decode_scanlines(data, size, output, required,
                &required, NULL);
            free(output);
        }
    }

    required = 0U;
    status = tors_png_decode_rgba8(data, size, NULL, 0U,
        &required, NULL);
    if (status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL &&
        required <= TORS_PNG_FUZZ_MAX_RGBA_BYTES) {
        output = (uint8_t *)malloc(required == 0U ? 1U : required);
        if (output != NULL) {
            (void)tors_png_decode_rgba8(data, size, output, required,
                &required, NULL);
            free(output);
        }
    }
    required = 0U;
    status = tors_png_decode_rgba16(data, size, NULL, 0U,
        &required, NULL);
    if (status == TORS_PNG_DECODE_OUTPUT_TOO_SMALL &&
        required <= TORS_PNG_FUZZ_MAX_RGBA16_BYTES) {
        output = (uint8_t *)malloc(required == 0U ? 1U : required);
        if (output != NULL) {
            (void)tors_png_decode_rgba16(data, size, output, required,
                &required, NULL);
            free(output);
        }
    }
    return 0;
}
