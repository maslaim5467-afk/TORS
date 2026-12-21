#include "tors/tors_r12.h"
#include "tors/tors_r12a.h"

#include <curl/curl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RAW_WIDTH 3280U
#define RAW_HEIGHT 3280U
#define RAW_SAMPLE_COUNT ((size_t)RAW_WIDTH * (size_t)RAW_HEIGHT)
#define RAW_BYTE_COUNT ((RAW_SAMPLE_COUNT * 12U) / 8U)
#define RAW_URL "https://raw.githubusercontent.com/imageio/test_images/main/IMG_0001__frame.raw"
#define EXPECTED_GIT_BLOB_SHA1 "28f0c415c8980b89c39c33db2190a9ee7922f55e"
#define R12A_TILE_SIZE 16U
#define R12A_HEADER_BYTES 16U

typedef struct download_buffer {
    uint8_t *data;
    size_t size;
    size_t capacity;
    int overflow;
} download_buffer;

static size_t curl_write_data(
    char *data,
    size_t size,
    size_t member_count,
    void *user_data
) {
    download_buffer *buffer = (download_buffer *)user_data;
    size_t bytes;

    if (member_count != 0U && size > SIZE_MAX / member_count) {
        buffer->overflow = 1;
        return 0U;
    }
    bytes = size * member_count;
    if (bytes > buffer->capacity - buffer->size) {
        buffer->overflow = 1;
        return 0U;
    }
    memcpy(buffer->data + buffer->size, data, bytes);
    buffer->size += bytes;
    return bytes;
}

static int download_raw(
    uint8_t *destination,
    size_t capacity,
    size_t *downloaded,
    long *http_status
) {
    CURL *curl;
    CURLcode result;
    download_buffer buffer;
    long status = 0L;

    buffer.data = destination;
    buffer.size = 0U;
    buffer.capacity = capacity;
    buffer.overflow = 0;

    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        return 0;
    }
    curl = curl_easy_init();
    if (curl == NULL) {
        curl_global_cleanup();
        return 0;
    }

    (void)curl_easy_setopt(curl, CURLOPT_URL, RAW_URL);
    (void)curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    (void)curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 8L);
    (void)curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    (void)curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
    (void)curl_easy_setopt(curl, CURLOPT_TIMEOUT, 300L);
    (void)curl_easy_setopt(curl, CURLOPT_USERAGENT, "TORS-R12A-research/1.0");
    (void)curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_data);
    (void)curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffer);

    result = curl_easy_perform(curl);
    (void)curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    curl_global_cleanup();

    *downloaded = buffer.size;
    *http_status = status;
    return result == CURLE_OK && !buffer.overflow && status == 200L;
}

static int unpack_12bit_be(
    const uint8_t *packed,
    size_t packed_size,
    uint16_t *samples,
    size_t sample_count
) {
    size_t pair;

    if (packed == NULL || samples == NULL ||
        (sample_count & 1U) != 0U ||
        packed_size != (sample_count / 2U) * 3U) {
        return 0;
    }

    for (pair = 0U; pair < sample_count / 2U; ++pair) {
        const size_t byte_offset = pair * 3U;
        samples[pair * 2U] = (uint16_t)(
            ((uint16_t)packed[byte_offset] << 4U) |
            ((uint16_t)packed[byte_offset + 1U] >> 4U)
        );
        samples[pair * 2U + 1U] = (uint16_t)(
            (((uint16_t)packed[byte_offset + 1U] & 0x0fU) << 8U) |
            (uint16_t)packed[byte_offset + 2U]
        );
    }
    return 1;
}

static int pack_12bit_be(
    const uint16_t *samples,
    size_t sample_count,
    uint8_t *packed,
    size_t packed_capacity
) {
    size_t pair;
    const size_t required = (sample_count / 2U) * 3U;

    if (samples == NULL || packed == NULL ||
        (sample_count & 1U) != 0U || packed_capacity < required) {
        return 0;
    }

    for (pair = 0U; pair < sample_count / 2U; ++pair) {
        const uint16_t first = samples[pair * 2U];
        const uint16_t second = samples[pair * 2U + 1U];
        const size_t byte_offset = pair * 3U;

        if (first > 4095U || second > 4095U) {
            return 0;
        }
        packed[byte_offset] = (uint8_t)(first >> 4U);
        packed[byte_offset + 1U] = (uint8_t)(
            ((first & 0x0fU) << 4U) | (second >> 8U)
        );
        packed[byte_offset + 2U] = (uint8_t)second;
    }
    return 1;
}

static int write_file(
    const char *path,
    const uint8_t *data,
    size_t size
) {
    FILE *file = fopen(path, "wb");
    int ok;

    if (file == NULL) {
        return 0;
    }
    ok = fwrite(data, 1U, size, file) == size;
    if (fclose(file) != 0) {
        ok = 0;
    }
    return ok;
}

static double elapsed_seconds(clock_t start, clock_t finish) {
    if (start == (clock_t)-1 || finish == (clock_t)-1) {
        return -1.0;
    }
    return (double)(finish - start) / (double)CLOCKS_PER_SEC;
}

int main(int argc, char **argv) {
    const char *output_directory;
    char original_path[1024];
    char reconstructed_path[1024];
    char report_path[1024];
    uint8_t *raw = NULL;
    uint8_t *repacked = NULL;
    uint8_t *r12_encoded = NULL;
    uint8_t *r12a_encoded = NULL;
    uint16_t *samples = NULL;
    uint16_t *restored = NULL;
    size_t downloaded = 0U;
    long http_status = 0L;
    size_t r12_size = 0U;
    size_t r12a_size = 0U;
    size_t r12_capacity;
    size_t r12a_capacity;
    size_t tile_columns;
    size_t tile_rows;
    size_t tile_count;
    size_t selected_r12a_size;
    size_t selected_r12_size;
    int64_t r12a_saving;
    int64_t r12_saving;
    clock_t start;
    clock_t finish;
    double r12_encode_seconds;
    double r12_decode_seconds;
    double r12a_encode_seconds;
    double r12a_decode_seconds;
    int exit_code = EXIT_FAILURE;
    FILE *report = NULL;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s OUTPUT_DIRECTORY\n", argv[0]);
        return EXIT_FAILURE;
    }
    output_directory = argv[1];

    if (snprintf(original_path, sizeof(original_path), "%s/original.raw",
        output_directory) >= (int)sizeof(original_path) ||
        snprintf(reconstructed_path, sizeof(reconstructed_path),
            "%s/reconstructed.raw", output_directory) >=
            (int)sizeof(reconstructed_path) ||
        snprintf(report_path, sizeof(report_path), "%s/report.txt",
            output_directory) >= (int)sizeof(report_path)) {
        fprintf(stderr, "Output path is too long.\n");
        return EXIT_FAILURE;
    }

    tile_columns = ((size_t)RAW_WIDTH + R12A_TILE_SIZE - 1U) /
        R12A_TILE_SIZE;
    tile_rows = ((size_t)RAW_HEIGHT + R12A_TILE_SIZE - 1U) /
        R12A_TILE_SIZE;
    if (tile_columns > SIZE_MAX / tile_rows) {
        fprintf(stderr, "Tile count overflow.\n");
        goto cleanup;
    }
    tile_count = tile_columns * tile_rows;
    if (RAW_BYTE_COUNT > SIZE_MAX - tile_count - R12A_HEADER_BYTES - 64U) {
        fprintf(stderr, "R12A capacity overflow.\n");
        goto cleanup;
    }
    r12_capacity = RAW_SAMPLE_COUNT * 2U;
    r12a_capacity = RAW_BYTE_COUNT + tile_count + R12A_HEADER_BYTES + 64U;

    raw = (uint8_t *)malloc(RAW_BYTE_COUNT);
    repacked = (uint8_t *)malloc(RAW_BYTE_COUNT);
    samples = (uint16_t *)malloc(RAW_SAMPLE_COUNT * sizeof(uint16_t));
    restored = (uint16_t *)malloc(RAW_SAMPLE_COUNT * sizeof(uint16_t));
    r12_encoded = (uint8_t *)malloc(r12_capacity);
    r12a_encoded = (uint8_t *)malloc(r12a_capacity);
    if (raw == NULL || repacked == NULL || samples == NULL ||
        restored == NULL || r12_encoded == NULL || r12a_encoded == NULL) {
        fprintf(stderr, "Memory allocation failed.\n");
        goto cleanup;
    }

    if (!download_raw(raw, RAW_BYTE_COUNT, &downloaded, &http_status)) {
        fprintf(stderr,
            "RAW download failed: HTTP %ld, received %zu bytes.\n",
            http_status, downloaded);
        goto cleanup;
    }
    if (downloaded != RAW_BYTE_COUNT) {
        fprintf(stderr, "Unexpected RAW size: %zu (expected %zu).\n",
            downloaded, (size_t)RAW_BYTE_COUNT);
        goto cleanup;
    }
    if (!write_file(original_path, raw, downloaded)) {
        fprintf(stderr, "Unable to write downloaded RAW sample.\n");
        goto cleanup;
    }

    if (!unpack_12bit_be(raw, downloaded, samples, RAW_SAMPLE_COUNT)) {
        fprintf(stderr, "12-bit big-endian unpack failed.\n");
        goto cleanup;
    }

    start = clock();
    if (tors_r12_encode(samples, RAW_WIDTH, RAW_HEIGHT, r12_encoded,
        r12_capacity, &r12_size) != TORS_R12_OK) {
        fprintf(stderr, "TORS-R12 encoding failed.\n");
        goto cleanup;
    }
    finish = clock();
    r12_encode_seconds = elapsed_seconds(start, finish);

    start = clock();
    if (tors_r12_decode(r12_encoded, r12_size, RAW_WIDTH, RAW_HEIGHT,
        restored, RAW_SAMPLE_COUNT) != TORS_R12_OK ||
        memcmp(samples, restored,
            RAW_SAMPLE_COUNT * sizeof(uint16_t)) != 0) {
        fprintf(stderr, "TORS-R12 exact sample reconstruction failed.\n");
        goto cleanup;
    }
    finish = clock();
    r12_decode_seconds = elapsed_seconds(start, finish);

    start = clock();
    if (tors_r12a_encode(samples, RAW_WIDTH, RAW_HEIGHT, r12a_encoded,
        r12a_capacity, &r12a_size) != TORS_R12A_OK) {
        fprintf(stderr, "TORS-R12A encoding failed.\n");
        goto cleanup;
    }
    finish = clock();
    r12a_encode_seconds = elapsed_seconds(start, finish);

    start = clock();
    if (tors_r12a_decode(r12a_encoded, r12a_size, RAW_WIDTH, RAW_HEIGHT,
        restored, RAW_SAMPLE_COUNT) != TORS_R12A_OK ||
        memcmp(samples, restored,
            RAW_SAMPLE_COUNT * sizeof(uint16_t)) != 0) {
        fprintf(stderr, "TORS-R12A exact sample reconstruction failed.\n");
        goto cleanup;
    }
    finish = clock();
    r12a_decode_seconds = elapsed_seconds(start, finish);

    if (!pack_12bit_be(restored, RAW_SAMPLE_COUNT, repacked,
        RAW_BYTE_COUNT)) {
        fprintf(stderr, "12-bit big-endian repack failed.\n");
        goto cleanup;
    }
    if (memcmp(raw, repacked, RAW_BYTE_COUNT) != 0) {
        fprintf(stderr,
            "Packed RAW byte-for-byte reconstruction does not match.\n");
        goto cleanup;
    }
    if (!write_file(reconstructed_path, repacked, RAW_BYTE_COUNT)) {
        fprintf(stderr, "Unable to write reconstructed RAW sample.\n");
        goto cleanup;
    }

    selected_r12a_size = r12a_size < RAW_BYTE_COUNT ?
        r12a_size : RAW_BYTE_COUNT;
    selected_r12_size = r12_size + 16U;
    if (selected_r12_size > RAW_BYTE_COUNT) {
        selected_r12_size = RAW_BYTE_COUNT;
    }
    r12a_saving = (int64_t)RAW_BYTE_COUNT - (int64_t)r12a_size;
    r12_saving = (int64_t)RAW_BYTE_COUNT - (int64_t)(r12_size + 16U);

    report = fopen(report_path, "w");
    if (report == NULL) {
        fprintf(stderr, "Unable to create report.\n");
        goto cleanup;
    }
    (void)fprintf(report, "TORS real RAW experiment - R12 and R12A\n");
    (void)fprintf(report, "source_url=%s\n", RAW_URL);
    (void)fprintf(report, "source_git_blob_sha1_expected=%s\n",
        EXPECTED_GIT_BLOB_SHA1);
    (void)fprintf(report, "metadata_source_url=https://raw.githubusercontent.com/imageio/test_images/main/IMG_0001__frame.json\n");
    (void)fprintf(report, "metadata_representation=rawPacked\n");
    (void)fprintf(report, "metadata_width=%u\n", RAW_WIDTH);
    (void)fprintf(report, "metadata_height=%u\n", RAW_HEIGHT);
    (void)fprintf(report, "metadata_bits_per_pixel=12\n");
    (void)fprintf(report, "metadata_endianness=big\n");
    (void)fprintf(report, "metadata_mosaic_tile=r,gr:gb,b\n");
    (void)fprintf(report, "metadata_upper_left_pixel=b\n");
    (void)fprintf(report, "packing=MSB_first_two_12_bit_samples_per_3_bytes\n");
    (void)fprintf(report, "http_status=%ld\n", http_status);
    (void)fprintf(report, "downloaded_body_bytes=%zu\n", downloaded);
    (void)fprintf(report, "original_packed_bytes=%zu\n", (size_t)RAW_BYTE_COUNT);
    (void)fprintf(report, "unpacked_sample_count=%zu\n",
        (size_t)RAW_SAMPLE_COUNT);
    (void)fprintf(report, "unpack_status=PASS\n");
    (void)fprintf(report, "packed_byte_reconstruction=PASS\n");
    (void)fprintf(report, "r12_varint_stream_bytes=%zu\n", r12_size);
    (void)fprintf(report, "r12_estimated_total_with_16_byte_header=%zu\n",
        r12_size + 16U);
    (void)fprintf(report, "r12_selected_with_original_fallback=%zu\n",
        selected_r12_size);
    (void)fprintf(report, "r12_estimated_saving_bytes=%lld\n",
        (long long)r12_saving);
    (void)fprintf(report, "r12_sample_round_trip=PASS\n");
    (void)fprintf(report, "r12_encode_cpu_seconds=%.6f\n",
        r12_encode_seconds);
    (void)fprintf(report, "r12_decode_cpu_seconds=%.6f\n",
        r12_decode_seconds);
    (void)fprintf(report, "r12a_candidate_total_bytes=%zu\n", r12a_size);
    (void)fprintf(report, "r12a_saving_bytes=%lld\n",
        (long long)r12a_saving);
    (void)fprintf(report, "r12a_saving_percent=%.6f\n",
        100.0 * (double)r12a_saving / (double)RAW_BYTE_COUNT);
    (void)fprintf(report, "r12a_selected_with_original_fallback=%zu\n",
        selected_r12a_size);
    (void)fprintf(report, "r12a_compression_success=%s\n",
        r12a_size < RAW_BYTE_COUNT ? "YES" : "NO");
    (void)fprintf(report, "r12a_sample_round_trip=PASS\n");
    (void)fprintf(report, "r12a_encode_cpu_seconds=%.6f\n",
        r12a_encode_seconds);
    (void)fprintf(report, "r12a_decode_cpu_seconds=%.6f\n",
        r12a_decode_seconds);
    (void)fprintf(report, "container_metadata_policy=companion_JSON_is_not_modified_or_embedded_in_this_payload_trial\n");
    (void)fprintf(report, "network_savings=NOT_MEASURED_original_downloaded_before_local_encoding\n");
    if (fclose(report) != 0) {
        report = NULL;
        fprintf(stderr, "Unable to close report cleanly.\n");
        goto cleanup;
    }
    report = NULL;

    puts("TORS real RAW trial completed.");
    printf("original=%zu bytes, R12=%zu bytes (+16-byte header), "
        "R12A=%zu bytes, selected R12A=%zu bytes\n",
        (size_t)RAW_BYTE_COUNT, r12_size + 16U, r12a_size,
        selected_r12a_size);
    puts("R12 exact samples: PASS; R12A exact samples: PASS; "
        "packed RAW byte equality: PASS");
    exit_code = EXIT_SUCCESS;

cleanup:
    if (report != NULL) {
        (void)fclose(report);
    }
    free(raw);
    free(repacked);
    free(samples);
    free(restored);
    free(r12_encoded);
    free(r12a_encoded);
    return exit_code;
}
