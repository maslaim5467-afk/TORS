#include <curl/curl.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    FILE *file;
    unsigned long long bytes;
} download_state;

static size_t receive_body(void *ptr, size_t size, size_t count, void *userdata) {
    download_state *state = (download_state *)userdata;
    size_t total;
    if (size != 0U && count > (size_t)-1 / size) return 0U;
    total = size * count;
    if (fwrite(ptr, 1U, total, state->file) != total) return 0U;
    state->bytes += (unsigned long long)total;
    return total;
}

static int safe_directory(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    if (*p == '\0') return 0;
    for (; *p != '\0'; ++p) {
        if (!(isalnum(*p) || *p == '/' || *p == '_' || *p == '-' || *p == '.')) return 0;
    }
    return 1;
}

static int file_size(const char *path, unsigned long long *size) {
    FILE *f = fopen(path, "rb");
    long end;
    if (f == NULL) return 0;
    if (fseek(f, 0L, SEEK_END) != 0 || (end = ftell(f)) < 0L) {
        fclose(f);
        return 0;
    }
    fclose(f);
    *size = (unsigned long long)end;
    return 1;
}

static int files_equal(const char *a, const char *b) {
    FILE *fa = fopen(a, "rb");
    FILE *fb = fopen(b, "rb");
    unsigned char ba[16384], bb[16384];
    size_t na, nb;
    int equal = 1;
    if (fa == NULL || fb == NULL) {
        if (fa != NULL) fclose(fa);
        if (fb != NULL) fclose(fb);
        return 0;
    }
    do {
        na = fread(ba, 1U, sizeof(ba), fa);
        nb = fread(bb, 1U, sizeof(bb), fb);
        if (na != nb || memcmp(ba, bb, na) != 0) {
            equal = 0;
            break;
        }
    } while (na != 0U);
    if (ferror(fa) || ferror(fb)) equal = 0;
    fclose(fa);
    fclose(fb);
    return equal;
}

int main(int argc, char **argv) {
    char original[1024], candidate[1024], original_ppm[1024], candidate_ppm[1024];
    char command[4096], report_path[1024];
    CURL *curl = NULL;
    CURLcode cc;
    long status = 0L;
    download_state state;
    unsigned long long original_bytes, candidate_bytes;
    int pixels_equal;
    FILE *report;
    int rc = EXIT_FAILURE;

    if (argc != 3 || !safe_directory(argv[2])) {
        fprintf(stderr, "Usage: %s <image-url> <safe-output-directory>\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (snprintf(original, sizeof(original), "%s/original.jpg", argv[2]) >= (int)sizeof(original) ||
        snprintf(candidate, sizeof(candidate), "%s/candidate.jpegtran.jpg", argv[2]) >= (int)sizeof(candidate) ||
        snprintf(original_ppm, sizeof(original_ppm), "%s/original.ppm", argv[2]) >= (int)sizeof(original_ppm) ||
        snprintf(candidate_ppm, sizeof(candidate_ppm), "%s/candidate.ppm", argv[2]) >= (int)sizeof(candidate_ppm) ||
        snprintf(report_path, sizeof(report_path), "%s/jpegtran-report.txt", argv[2]) >= (int)sizeof(report_path)) {
        fprintf(stderr, "Output path is too long.\n");
        return EXIT_FAILURE;
    }

    state.file = fopen(original, "wb");
    state.bytes = 0ULL;
    if (state.file == NULL) {
        fprintf(stderr, "Cannot create %s: %s\n", original, strerror(errno));
        return EXIT_FAILURE;
    }
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK || (curl = curl_easy_init()) == NULL) {
        fprintf(stderr, "Could not initialize libcurl.\n");
        fclose(state.file);
        return EXIT_FAILURE;
    }
    curl_easy_setopt(curl, CURLOPT_URL, argv[1]);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "TORS-research/0.2 (JPEG lossless optimization experiment)");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &state);
    cc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    curl_global_cleanup();
    if (fclose(state.file) != 0 || cc != CURLE_OK || status < 200L || status >= 300L) {
        fprintf(stderr, "Download failed: %s (HTTP %ld).\n", curl_easy_strerror(cc), status);
        return EXIT_FAILURE;
    }

    if (snprintf(command, sizeof(command),
        "jpegtran -copy all -optimize -outfile '%s' '%s' && "
        "djpeg -pnm -outfile '%s' '%s' && "
        "djpeg -pnm -outfile '%s' '%s'",
        candidate, original, original_ppm, original, candidate_ppm, candidate) >= (int)sizeof(command)) {
        fprintf(stderr, "Command is too long.\n");
        return EXIT_FAILURE;
    }
    if (system(command) != 0) {
        fprintf(stderr, "jpegtran/djpeg processing failed. Ensure libjpeg-turbo tools are installed.\n");
        return EXIT_FAILURE;
    }
    if (!file_size(original, &original_bytes) || !file_size(candidate, &candidate_bytes)) {
        fprintf(stderr, "Could not measure JPEG files.\n");
        return EXIT_FAILURE;
    }
    pixels_equal = files_equal(original_ppm, candidate_ppm);

    report = fopen(report_path, "w");
    if (report == NULL) {
        fprintf(stderr, "Could not create report.\n");
        return EXIT_FAILURE;
    }
    fprintf(report, "TORS JPEG experiment 02 - lossless Huffman optimization\n");
    fprintf(report, "source_url=%s\n", argv[1]);
    fprintf(report, "http_status=%ld\n", status);
    fprintf(report, "downloaded_body_bytes=%llu\n", state.bytes);
    fprintf(report, "original_jpeg_bytes=%llu\n", original_bytes);
    fprintf(report, "candidate_jpeg_bytes=%llu\n", candidate_bytes);
    fprintf(report, "decoded_pixel_exact_match=%s\n", pixels_equal ? "PASS" : "FAIL");
    fprintf(report, "size_reduction_bytes=%lld\n", (long long)original_bytes - (long long)candidate_bytes);
    fprintf(report, "metadata_policy=jpegtran_copy_all\n");
    fprintf(report, "method=jpegtran_lossless_dct_coefficient_transcode_with_huffman_optimization\n");
    fprintf(report, "interpretation=offline_candidate_generation_not_network_savings_until_precomputed_before_delivery\n");
    fclose(report);

    printf("Downloaded: %llu bytes (HTTP %ld)\n", state.bytes, status);
    printf("Original JPEG:  %llu bytes\n", original_bytes);
    printf("Candidate JPEG: %llu bytes\n", candidate_bytes);
    printf("Decoded pixel equality: %s\n", pixels_equal ? "PASS" : "FAIL");
    printf("Size reduction: %lld bytes\n", (long long)original_bytes - (long long)candidate_bytes);
    printf("Note: candidate is generated after download; this run is not network saving.\n");
    rc = pixels_equal ? EXIT_SUCCESS : EXIT_FAILURE;
    return rc;
}
