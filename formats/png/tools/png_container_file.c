#include "tors/formats/png/png_container.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int read_file(const char *path, uint8_t **data, size_t *size) {
    FILE *file;
    long length;
    uint8_t *buffer;

    file = fopen(path, "rb");
    if (file == NULL) return 0;
    if (fseek(file, 0L, SEEK_END) != 0) {
        (void)fclose(file);
        return 0;
    }
    length = ftell(file);
    if (length <= 0L || fseek(file, 0L, SEEK_SET) != 0) {
        (void)fclose(file);
        return 0;
    }
    buffer = (uint8_t *)malloc((size_t)length);
    if (buffer == NULL) {
        (void)fclose(file);
        return 0;
    }
    if (fread(buffer, 1U, (size_t)length, file) != (size_t)length) {
        free(buffer);
        (void)fclose(file);
        return 0;
    }
    if (fclose(file) != 0) {
        free(buffer);
        return 0;
    }
    *data = buffer;
    *size = (size_t)length;
    return 1;
}

static int write_file(const char *path, const uint8_t *data, size_t size) {
    FILE *file = fopen(path, "wb");
    int ok;
    if (file == NULL) return 0;
    ok = fwrite(data, 1U, size, file) == size;
    if (fclose(file) != 0) ok = 0;
    return ok;
}

static int encode_file(const char *input_path, const char *output_path) {
    uint8_t *input = NULL;
    uint8_t *output = NULL;
    size_t input_size = 0U, output_size = 0U, capacity;
    tors_png_container_report report;
    tors_png_container_status status;

    if (!read_file(input_path, &input, &input_size)) {
        fprintf(stderr, "cannot read input: %s\n", input_path);
        return 1;
    }
    if (input_size > SIZE_MAX - TORS_PNG_CONTAINER_HEADER_SIZE) {
        free(input);
        fprintf(stderr, "input size overflow\n");
        return 1;
    }
    capacity = input_size + TORS_PNG_CONTAINER_HEADER_SIZE;
    output = (uint8_t *)malloc(capacity);
    if (output == NULL) {
        free(input);
        fprintf(stderr, "out of memory\n");
        return 1;
    }

    status = tors_png_container_encode(input, input_size, output, capacity,
        &output_size, &report);
    if (status != TORS_PNG_CONTAINER_OK) {
        fprintf(stderr, "encode failed: %s\n",
            tors_png_container_status_string(status));
        free(input);
        free(output);
        return 1;
    }
    if (!write_file(output_path, output, output_size)) {
        fprintf(stderr, "cannot write output: %s\n", output_path);
        free(input);
        free(output);
        return 1;
    }

    printf("codec=%s\n",
        report.codec == TORS_PNG_CONTAINER_CODEC_GZIP ? "GZIP" : "RAW");
    printf("original_bytes=%llu\n", (unsigned long long)report.original_size);
    printf("payload_bytes=%llu\n", (unsigned long long)report.payload_size);
    printf("container_bytes=%llu\n", (unsigned long long)report.container_size);
    printf("overhead_bytes=%u\n", TORS_PNG_CONTAINER_HEADER_SIZE);
    free(input);
    free(output);
    return 0;
}

static int decode_file(const char *input_path, const char *output_path) {
    uint8_t *input = NULL;
    uint8_t *output = NULL;
    size_t input_size = 0U, output_size = 0U;
    tors_png_container_report report;
    tors_png_container_status status;

    if (!read_file(input_path, &input, &input_size)) {
        fprintf(stderr, "cannot read input: %s\n", input_path);
        return 1;
    }
    status = tors_png_container_decode(input, input_size, NULL, 0U,
        &output_size, &report);
    if (status != TORS_PNG_CONTAINER_OUTPUT_TOO_SMALL) {
        fprintf(stderr, "container query failed: %s\n",
            tors_png_container_status_string(status));
        free(input);
        return 1;
    }
    output = (uint8_t *)malloc(output_size);
    if (output == NULL) {
        free(input);
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    status = tors_png_container_decode(input, input_size, output, output_size,
        &output_size, &report);
    if (status != TORS_PNG_CONTAINER_OK) {
        fprintf(stderr, "decode failed: %s\n",
            tors_png_container_status_string(status));
        free(input);
        free(output);
        return 1;
    }
    if (!write_file(output_path, output, output_size)) {
        fprintf(stderr, "cannot write output: %s\n", output_path);
        free(input);
        free(output);
        return 1;
    }
    printf("codec=%s\n",
        report.codec == TORS_PNG_CONTAINER_CODEC_GZIP ? "GZIP" : "RAW");
    printf("restored_bytes=%llu\n", (unsigned long long)report.original_size);
    printf("crc32=%08x\n", report.original_crc32);
    free(input);
    free(output);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr,
            "usage: %s encode|decode <input> <output>\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "encode") == 0) {
        return encode_file(argv[2], argv[3]);
    }
    if (strcmp(argv[1], "decode") == 0) {
        return decode_file(argv[2], argv[3]);
    }
    fprintf(stderr, "unknown command: %s\n", argv[1]);
    return 2;
}
