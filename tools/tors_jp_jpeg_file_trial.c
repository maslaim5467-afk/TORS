#include "tors/tors_jp.h"
#include "tors/tors_jp_jpeg.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int make_path(char *out, size_t capacity, const char *dir, const char *name) {
    int n = snprintf(out, capacity, "%s/%s", dir, name);
    return n >= 0 && (size_t)n < capacity;
}

static int read_file(const char *path, uint8_t **data, size_t *size) {
    FILE *f = fopen(path, "rb");
    long end;
    uint8_t *buffer;
    size_t got;
    if (f == NULL) return 0;
    if (fseek(f, 0L, SEEK_END) != 0 || (end = ftell(f)) < 0L ||
        fseek(f, 0L, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }
    if ((unsigned long)end > (unsigned long)SIZE_MAX) {
        fclose(f);
        return 0;
    }
    *size = (size_t)end;
    buffer = (uint8_t *)malloc(*size == 0U ? 1U : *size);
    if (buffer == NULL) {
        fclose(f);
        return 0;
    }
    got = fread(buffer, 1U, *size, f);
    {
        int failed = got != *size || ferror(f);
        if (fclose(f) != 0) failed = 1;
        if (failed) {
            free(buffer);
            return 0;
        }
    }
    *data = buffer;
    return 1;
}

static int write_file(const char *path, const uint8_t *data, size_t size) {
    FILE *f = fopen(path, "wb");
    int ok;
    if (f == NULL) return 0;
    ok = size == 0U || fwrite(data, 1U, size, f) == size;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int equal_bytes(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    return an == bn && (an == 0U || memcmp(a, b, an) == 0);
}

int main(int argc, char **argv) {
    char path_original[1024], path_stripped[1024], path_metadata[1024];
    char path_container[1024], path_restored[1024], path_report[1024];
    uint8_t *original = NULL, *stripped = NULL, *metadata = NULL;
    uint8_t *container = NULL, *unpacked_stripped = NULL, *unpacked_metadata = NULL;
    uint8_t *restored = NULL;
    size_t original_size = 0U, stripped_size = 0U, metadata_size = 0U;
    size_t container_size = 0U, unpacked_stripped_size = 0U;
    size_t unpacked_metadata_size = 0U, restored_size = 0U;
    size_t metadata_capacity, container_capacity;
    FILE *report = NULL;
    tors_jp_status status;
    int rc = EXIT_FAILURE;

    if (argc != 3) {
        fprintf(stderr, "Usage: %s <input.jpg> <output-directory>\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (!make_path(path_original, sizeof path_original, argv[2], "original.jpg") ||
        !make_path(path_stripped, sizeof path_stripped, argv[2], "tors-jp-stripped.bin") ||
        !make_path(path_metadata, sizeof path_metadata, argv[2], "tors-jp-metadata.tlv") ||
        !make_path(path_container, sizeof path_container, argv[2], "tors-jp.container") ||
        !make_path(path_restored, sizeof path_restored, argv[2], "restored.jpg") ||
        !make_path(path_report, sizeof path_report, argv[2], "tors-jp-report.txt")) {
        fprintf(stderr, "Output path too long.\n");
        return EXIT_FAILURE;
    }
    if (!read_file(argv[1], &original, &original_size)) {
        fprintf(stderr, "Cannot read %s: %s\n", argv[1], strerror(errno));
        goto done;
    }
    if (original_size > (SIZE_MAX - 128U) / 6U) {
        fprintf(stderr, "Input too large for bounded working buffers.\n");
        goto done;
    }
    metadata_capacity = original_size * 5U + 64U;
    stripped = (uint8_t *)malloc(original_size == 0U ? 1U : original_size);
    metadata = (uint8_t *)malloc(metadata_capacity);
    unpacked_stripped = (uint8_t *)malloc(original_size == 0U ? 1U : original_size);
    unpacked_metadata = (uint8_t *)malloc(metadata_capacity);
    restored = (uint8_t *)malloc(original_size == 0U ? 1U : original_size);
    container_capacity = TORS_JP_HEADER_SIZE + metadata_capacity + original_size;
    container = (uint8_t *)malloc(container_capacity);
    if (stripped == NULL || metadata == NULL || unpacked_stripped == NULL ||
        unpacked_metadata == NULL || restored == NULL || container == NULL) {
        fprintf(stderr, "Memory allocation failed.\n");
        goto done;
    }

    status = tors_jp_jpeg_extract(original, original_size,
                                  stripped, original_size, &stripped_size,
                                  metadata, metadata_capacity, &metadata_size);
    if (status != TORS_JP_OK) {
        fprintf(stderr, "JPEG extraction failed: status=%d\n", (int)status);
        goto done;
    }
    status = tors_jp_pack(metadata, metadata_size, stripped, stripped_size,
                          container, container_capacity, &container_size);
    if (status != TORS_JP_OK) {
        fprintf(stderr, "TORS-JP pack failed: status=%d\n", (int)status);
        goto done;
    }
    status = tors_jp_unpack(container, container_size,
                            unpacked_metadata, metadata_capacity, &unpacked_metadata_size,
                            unpacked_stripped, original_size, &unpacked_stripped_size);
    if (status != TORS_JP_OK) {
        fprintf(stderr, "TORS-JP unpack failed: status=%d\n", (int)status);
        goto done;
    }
    if (!equal_bytes(metadata, metadata_size, unpacked_metadata, unpacked_metadata_size) ||
        !equal_bytes(stripped, stripped_size, unpacked_stripped, unpacked_stripped_size)) {
        fprintf(stderr, "Container payload round-trip mismatch.\n");
        goto done;
    }
    status = tors_jp_jpeg_restore(unpacked_stripped, unpacked_stripped_size,
                                  unpacked_metadata, unpacked_metadata_size,
                                  restored, original_size, &restored_size);
    if (status != TORS_JP_OK) {
        fprintf(stderr, "JPEG restore failed: status=%d\n", (int)status);
        goto done;
    }
    if (!equal_bytes(original, original_size, restored, restored_size)) {
        fprintf(stderr, "Restored JPEG is not byte-for-byte identical.\n");
        goto done;
    }

    if (!write_file(path_original, original, original_size) ||
        !write_file(path_stripped, stripped, stripped_size) ||
        !write_file(path_metadata, metadata, metadata_size) ||
        !write_file(path_container, container, container_size) ||
        !write_file(path_restored, restored, restored_size)) {
        fprintf(stderr, "Could not write experiment artifacts.\n");
        goto done;
    }
    report = fopen(path_report, "w");
    if (report == NULL) {
        fprintf(stderr, "Could not write report.\n");
        goto done;
    }
    fprintf(report, "TORS-JP real JPEG marker extraction experiment\n");
    fprintf(report, "input_path=%s\n", argv[1]);
    fprintf(report, "original_jpeg_bytes=%zu\n", original_size);
    fprintf(report, "stripped_jpeg_bytes=%zu\n", stripped_size);
    fprintf(report, "metadata_tlv_bytes=%zu\n", metadata_size);
    fprintf(report, "container_header_bytes=%u\n", (unsigned)TORS_JP_HEADER_SIZE);
    fprintf(report, "container_total_bytes=%zu\n", container_size);
    fprintf(report, "container_overhead_vs_original_bytes=%lld\n",
            (long long)container_size - (long long)original_size);
    fprintf(report, "container_round_trip_exact=PASS\n");
    fprintf(report, "jpeg_reconstruction_byte_exact=PASS\n");
    fprintf(report, "sha256_verification=performed_by_workflow_sha256sum\n");
    fprintf(report, "network_savings=NOT_MEASURED_offline_candidate_created_after_download\n");
    fprintf(report, "compression_success=%s\n",
            container_size < original_size ? "YES" : "NO");
    if (fclose(report) != 0) {
        report = NULL;
        goto done;
    }
    report = NULL;
    printf("TORS-JP JPEG trial: original=%zu container=%zu restored=%zu exact=PASS\n",
           original_size, container_size, restored_size);
    rc = EXIT_SUCCESS;

done:
    if (report != NULL) fclose(report);
    free(original);
    free(stripped);
    free(metadata);
    free(container);
    free(unpacked_stripped);
    free(unpacked_metadata);
    free(restored);
    return rc;
}
