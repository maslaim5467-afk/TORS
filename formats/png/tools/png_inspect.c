#include "tors/formats/png/png_inspect.h"

#include <stdio.h>
#include <stdlib.h>

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    long length;
    uint8_t *data;
    if (file == NULL) return NULL;
    if (fseek(file, 0L, SEEK_END) != 0 || (length = ftell(file)) < 0L ||
        fseek(file, 0L, SEEK_SET) != 0) {
        (void)fclose(file);
        return NULL;
    }
    data = (uint8_t *)malloc(length == 0L ? 1U : (size_t)length);
    if (data == NULL || fread(data, 1U, (size_t)length, file) != (size_t)length) {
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
    uint8_t *data;
    size_t size = 0U;
    tors_png_report report;
    tors_png_status status;
    if (argc != 2) {
        fprintf(stderr, "Usage: %s image.png\n", argv[0]);
        return EXIT_FAILURE;
    }
    data = read_file(argv[1], &size);
    if (data == NULL) {
        fprintf(stderr, "Could not read input file: %s\n", argv[1]);
        return EXIT_FAILURE;
    }
    status = tors_png_inspect(data, size, &report);
    free(data);
    if (status != TORS_PNG_OK) {
        fprintf(stderr, "PNG inspection failed: %s\n",
            tors_png_status_string(status));
        return EXIT_FAILURE;
    }
    printf("format=PNG\nwidth=%u\nheight=%u\nbit_depth=%u\n",
        report.width, report.height, (unsigned int)report.bit_depth);
    printf("color_type=%u\ninterlace=%u\nchunks=%u\n",
        (unsigned int)report.color_type,
        (unsigned int)report.interlace_method, report.chunk_count);
    printf("idat_payload_bytes=%llu\nstructure_and_crc=PASS\n",
        (unsigned long long)report.idat_payload_bytes);
    printf("pixel_decode=NOT_PERFORMED\n");
    return EXIT_SUCCESS;
}
