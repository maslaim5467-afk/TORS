#include <curl/curl.h>
#include <zlib.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct download_context {
    FILE *file;
    unsigned long long bytes_written;
} download_context;

static size_t write_download(void *data, size_t size, size_t count, void *user_data) {
    download_context *context = (download_context *)user_data;
    size_t bytes;

    if (size != 0U && count > (size_t)-1 / size) {
        return 0U;
    }
    bytes = size * count;
    if (fwrite(data, 1U, bytes, context->file) != bytes) {
        return 0U;
    }
    context->bytes_written += (unsigned long long)bytes;
    return bytes;
}

static int read_file(const char *path, unsigned char **data, size_t *length) {
    FILE *file = fopen(path, "rb");
    long file_length;
    unsigned char *buffer;

    if (file == NULL) {
        return 0;
    }
    if (fseek(file, 0L, SEEK_END) != 0 || (file_length = ftell(file)) < 0L ||
        fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }
    buffer = (unsigned char *)malloc(file_length == 0L ? 1U : (size_t)file_length);
    if (buffer == NULL) {
        fclose(file);
        return 0;
    }
    if (fread(buffer, 1U, (size_t)file_length, file) != (size_t)file_length) {
        free(buffer);
        fclose(file);
        return 0;
    }
    fclose(file);
    *data = buffer;
    *length = (size_t)file_length;
    return 1;
}

static int write_file(const char *path, const unsigned char *data, size_t length) {
    FILE *file = fopen(path, "wb");
    int ok;

    if (file == NULL) {
        return 0;
    }
    ok = fwrite(data, 1U, length, file) == length;
    if (fclose(file) != 0) {
        ok = 0;
    }
    return ok;
}

int main(int argc, char **argv) {
    const char *url;
    const char *directory;
    char original_path[1024];
    char candidate_path[1024];
    char report_path[1024];
    CURL *curl;
    CURLcode curl_status;
    long http_status = 0L;
    download_context context;
    unsigned char *original = NULL;
    unsigned char *candidate = NULL;
    unsigned char *reconstructed = NULL;
    size_t original_size = 0U;
    uLongf candidate_size;
    uLongf reconstructed_size;
    int exact_match;
    int result = EXIT_FAILURE;
    FILE *report;

    if (argc != 3) {
        (void)fprintf(stderr, "Usage: %s <image-url> <output-directory>\n", argv[0]);
        return EXIT_FAILURE;
    }
    url = argv[1];
    directory = argv[2];
    if (snprintf(original_path, sizeof(original_path), "%s/original.jpg", directory) < 0 ||
        snprintf(candidate_path, sizeof(candidate_path), "%s/candidate.zlib", directory) < 0 ||
        snprintf(report_path, sizeof(report_path), "%s/report.txt", directory) < 0) {
        (void)fprintf(stderr, "Could not construct output paths.\n");
        return EXIT_FAILURE;
    }

    context.file = fopen(original_path, "wb");
    context.bytes_written = 0ULL;
    if (context.file == NULL) {
        (void)fprintf(stderr, "Cannot create %s: %s\n", original_path, strerror(errno));
        return EXIT_FAILURE;
    }
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        (void)fprintf(stderr, "curl_global_init failed.\n");
        fclose(context.file);
        return EXIT_FAILURE;
    }
    curl = curl_easy_init();
    if (curl == NULL) {
        (void)fprintf(stderr, "curl_easy_init failed.\n");
        fclose(context.file);
        curl_global_cleanup();
        return EXIT_FAILURE;
    }

    (void)curl_easy_setopt(curl, CURLOPT_URL, url);
    (void)curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    (void)curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 8L);
    (void)curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    (void)curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    (void)curl_easy_setopt(curl, CURLOPT_USERAGENT, "TORS-research/0.1 (reproducible image experiment)");
    (void)curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_download);
    (void)curl_easy_setopt(curl, CURLOPT_WRITEDATA, &context);

    curl_status = curl_easy_perform(curl);
    (void)curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_status);
    curl_easy_cleanup(curl);
    curl_global_cleanup();

    if (fclose(context.file) != 0) {
        (void)fprintf(stderr, "Could not finish writing original image.\n");
        return EXIT_FAILURE;
    }
    if (curl_status != CURLE_OK || http_status < 200L || http_status >= 300L) {
        (void)fprintf(stderr, "Download failed: %s (HTTP %ld).\n",
            curl_easy_strerror(curl_status), http_status);
        return EXIT_FAILURE;
    }
    if (!read_file(original_path, &original, &original_size)) {
        (void)fprintf(stderr, "Could not read downloaded image.\n");
        goto cleanup;
    }
    if ((uLong)original_size != original_size) {
        (void)fprintf(stderr, "Input is too large for this zlib API on this platform.\n");
        goto cleanup;
    }

    candidate_size = compressBound((uLong)original_size);
    candidate = (unsigned char *)malloc((size_t)candidate_size);
    reconstructed = (unsigned char *)malloc(original_size == 0U ? 1U : original_size);
    if (candidate == NULL || reconstructed == NULL) {
        (void)fprintf(stderr, "Out of memory while preparing compression buffers.\n");
        goto cleanup;
    }

    if (compress2(candidate, &candidate_size, original, (uLong)original_size,
            Z_BEST_COMPRESSION) != Z_OK) {
        (void)fprintf(stderr, "zlib compression failed.\n");
        goto cleanup;
    }
    if (!write_file(candidate_path, candidate, (size_t)candidate_size)) {
        (void)fprintf(stderr, "Could not write candidate stream.\n");
        goto cleanup;
    }

    reconstructed_size = (uLongf)original_size;
    if (uncompress(reconstructed, &reconstructed_size, candidate, candidate_size) != Z_OK) {
        (void)fprintf(stderr, "Candidate decompression failed.\n");
        goto cleanup;
    }
    exact_match = reconstructed_size == (uLongf)original_size &&
        memcmp(original, reconstructed, original_size) == 0;

    report = fopen(report_path, "w");
    if (report == NULL) {
        (void)fprintf(stderr, "Could not write experiment report.\n");
        goto cleanup;
    }
    (void)fprintf(report, "TORS image experiment 01\n");
    (void)fprintf(report, "source_url=%s\n", url);
    (void)fprintf(report, "http_status=%ld\n", http_status);
    (void)fprintf(report, "downloaded_body_bytes=%llu\n", context.bytes_written);
    (void)fprintf(report, "original_file_bytes=%zu\n", original_size);
    (void)fprintf(report, "candidate_zlib_bytes=%lu\n", (unsigned long)candidate_size);
    (void)fprintf(report, "exact_round_trip=%s\n", exact_match ? "PASS" : "FAIL");
    (void)fprintf(report, "size_reduction_bytes=%lld\n",
        (long long)original_size - (long long)candidate_size);
    (void)fprintf(report, "interpretation=offline_lossless_deflate_baseline_not_network_savings\n");
    (void)fclose(report);

    (void)printf("Downloaded: %llu bytes (HTTP %ld)\n", context.bytes_written, http_status);
    (void)printf("Original:   %zu bytes\n", original_size);
    (void)printf("Candidate:  %lu bytes\n", (unsigned long)candidate_size);
    (void)printf("Exact round-trip: %s\n", exact_match ? "PASS" : "FAIL");
    (void)printf("Saved bytes: %lld\n",
        (long long)original_size - (long long)candidate_size);
    (void)printf("Note: candidate compression runs after download; it does not reduce this download.\n");
    result = exact_match ? EXIT_SUCCESS : EXIT_FAILURE;

cleanup:
    free(original);
    free(candidate);
    free(reconstructed);
    return result;
}
