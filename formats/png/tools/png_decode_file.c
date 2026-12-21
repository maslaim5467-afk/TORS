#include "tors/formats/png/png_decode.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    long length;
    uint8_t *data;

    if (file == NULL) return NULL;
    if (fseek(file, 0L, SEEK_END) != 0 || (length = ftell(file)) < 0L ||
        fseek(file, 0L, SEEK_SET) != 0 ||
        (uintmax_t)length > (uintmax_t)SIZE_MAX) {
        (void)fclose(file);
        return NULL;
    }

    data = (uint8_t *)malloc(length == 0L ? 1U : (size_t)length);
    if (data == NULL ||
        fread(data, 1U, (size_t)length, file) != (size_t)length) {
        free(data);
        (void)fclose(file);
        return NULL;
    }
    if (fclose(file) != 0) {
        free(data);
        return NULL;
    }
    *size = (size_t)length;
    return data;
}

int main(int argc, char **argv) {
    uint8_t *png, *pixels;
    size_t png_size = 0U, output_size = 0U;
    tors_png_report report;
    tors_png_decode_status status;
    FILE *output;

    if (argc != 3) {
        fprintf(stderr, "Usage: %s input.png output.scanlines\n", argv[0]);
        return EXIT_FAILURE;
    }
    png = read_file(argv[1], &png_size);
    if (png == NULL) {
        fprintf(stderr, "Could not read PNG input: %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    status = tors_png_decode_scanlines(png, png_size, NULL, 0U,
        &output_size, &report);
    if (status != TORS_PNG_DECODE_OUTPUT_TOO_SMALL) {
        fprintf(stderr, "PNG decode sizing failed: %s\n",
            tors_png_decode_status_string(status));
        free(png);
        return EXIT_FAILURE;
    }

    pixels = (uint8_t *)malloc(output_size == 0U ? 1U : output_size);
    if (pixels == NULL) {
        fprintf(stderr, "Could not allocate %zu decoded bytes\n", output_size);
        free(png);
        return EXIT_FAILURE;
    }
    status = tors_png_decode_scanlines(png, png_size, pixels, output_size,
        &output_size, &report);
    free(png);
    if (status != TORS_PNG_DECODE_OK) {
        fprintf(stderr, "PNG decode failed: %s\n",
            tors_png_decode_status_string(status));
        free(pixels);
        return EXIT_FAILURE;
    }

    output = fopen(argv[2], "wb");
    if (output == NULL ||
        fwrite(pixels, 1U, output_size, output) != output_size) {
        fprintf(stderr, "Could not write decoded output: %s\n", argv[2]);
        free(pixels);
        if (output != NULL) (void)fclose(output);
        return EXIT_FAILURE;
    }
    if (fclose(output) != 0) {
        fprintf(stderr, "Could not close decoded output: %s\n", argv[2]);
        free(pixels);
        return EXIT_FAILURE;
    }

    printf("decode=PASS\nwidth=%u\nheight=%u\nbit_depth=%u\n",
        report.width, report.height, (unsigned int)report.bit_depth);
    printf("color_type=%u\ninterlace=%u\npacked_scanline_bytes=%zu\n",
        (unsigned int)report.color_type,
        (unsigned int)report.interlace_method, output_size);
    free(pixels);
    return EXIT_SUCCESS;
}
