#include <curl/curl.h>

/* The real-file TORS-JP round trip is run by tors-jp-jpeg-file-trial. */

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

static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    FILE *out;
    unsigned char buffer[16384];
    size_t n;
    int ok = 1;
    if (in == NULL) return 0;
    out = fopen(dst, "wb");
    if (out == NULL) {
        fclose(in);
        return 0;
    }
    while ((n = fread(buffer, 1U, sizeof(buffer), in)) != 0U) {
        if (fwrite(buffer, 1U, n, out) != n) {
            ok = 0;
            break;
        }
    }
    if (ferror(in) || fclose(in) != 0) ok = 0;
    if (fclose(out) != 0) ok = 0;
    return ok;
}


/* Extract APP0-APP15 and COM segments in order, including markers between scans. */
static int extract_metadata_segments(const char *jpeg_path, const char *out_path) {
    FILE *in = fopen(jpeg_path, "rb");
    FILE *out = NULL;
    int a, b, marker, pending = -1, found_eoi = 0;
    unsigned int length, i;
    int ok = 0;
    if (in == NULL) return 0;
    out = fopen(out_path, "wb");
    if (out == NULL) { fclose(in); return 0; }
    if (fgetc(in) != 0xff || fgetc(in) != 0xd8) goto done;
    for (;;) {
        if (pending >= 0) {
            marker = pending;
            pending = -1;
        } else {
            a = fgetc(in);
            if (a == EOF || a != 0xff) goto done;
            do { marker = fgetc(in); } while (marker == 0xff);
            if (marker == EOF || marker == 0x00) goto done;
        }
        if (marker == 0xd9) { found_eoi = 1; break; }
        if (marker == 0xd8) goto done;
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        a = fgetc(in);
        b = fgetc(in);
        if (a == EOF || b == EOF) goto done;
        length = ((unsigned int)a << 8) | (unsigned int)b;
        if (length < 2U) goto done;
        if ((marker >= 0xe0 && marker <= 0xef) || marker == 0xfe) {
            if (fputc(0xff, out) == EOF || fputc(marker, out) == EOF ||
                fputc(a, out) == EOF || fputc(b, out) == EOF) goto done;
            for (i = 2U; i < length; ++i) {
                int value = fgetc(in);
                if (value == EOF || fputc(value, out) == EOF) goto done;
            }
        } else {
            for (i = 2U; i < length; ++i) if (fgetc(in) == EOF) goto done;
        }
        if (marker == 0xda) {
            for (;;) {
                a = fgetc(in);
                if (a == EOF) goto done;
                if (a != 0xff) continue;
                b = fgetc(in);
                if (b == EOF) goto done;
                while (b == 0xff) {
                    b = fgetc(in);
                    if (b == EOF) goto done;
                }
                if (b == 0x00 || (b >= 0xd0 && b <= 0xd7)) continue;
                pending = b;
                break;
            }
        }
    }
    ok = found_eoi && !ferror(in) && !ferror(out);
done:
    if (fclose(in) != 0) ok = 0;
    if (fclose(out) != 0) ok = 0;
    return ok;
}

/* 1 = exact match, 0 = mismatch, -1 = parser or I/O failure. */
static int jpeg_metadata_equal(const char *a, const char *b,
                               const char *meta_a, const char *meta_b) {
    if (!extract_metadata_segments(a, meta_a) ||
        !extract_metadata_segments(b, meta_b)) return -1;
    return files_equal(meta_a, meta_b) ? 1 : 0;
}

/* Read the first JPEG Start Of Frame marker and its basic image geometry. */
static int jpeg_sof_info(const char *path, unsigned int *width,
                         unsigned int *height, unsigned int *components) {
    FILE *f = fopen(path, "rb");
    int a, marker, hi, lo, precision, h_hi, h_lo, w_hi, w_lo, count;
    unsigned int length;
    if (f == NULL) return -1;
    if (fgetc(f) != 0xff || fgetc(f) != 0xd8) {
        fclose(f);
        return -1;
    }
    for (;;) {
        a = fgetc(f);
        if (a == EOF) break;
        if (a != 0xff) continue;
        do {
            marker = fgetc(f);
        } while (marker == 0xff);
        if (marker == EOF || marker == 0xda || marker == 0xd9) break;
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        hi = fgetc(f);
        lo = fgetc(f);
        if (hi == EOF || lo == EOF) break;
        length = ((unsigned int)hi << 8) | (unsigned int)lo;
        if (length < 2U) break;
        if ((marker >= 0xc0 && marker <= 0xc3) ||
            (marker >= 0xc5 && marker <= 0xc7) ||
            (marker >= 0xc9 && marker <= 0xcb) ||
            (marker >= 0xcd && marker <= 0xcf)) {
            if (length < 8U) break;
            precision = fgetc(f);
            h_hi = fgetc(f);
            h_lo = fgetc(f);
            w_hi = fgetc(f);
            w_lo = fgetc(f);
            count = fgetc(f);
            if (precision == EOF || h_hi == EOF || h_lo == EOF ||
                w_hi == EOF || w_lo == EOF || count == EOF) break;
            *height = ((unsigned int)h_hi << 8) | (unsigned int)h_lo;
            *width = ((unsigned int)w_hi << 8) | (unsigned int)w_lo;
            *components = (unsigned int)count;
            fclose(f);
            return marker;
        }
        if (fseek(f, (long)(length - 2U), SEEK_CUR) != 0) break;
    }
    fclose(f);
    return -1;
}

static const char *sof_name(int marker) {
    switch (marker) {
        case 0xc0: return "SOF0_baseline_DCT";
        case 0xc1: return "SOF1_extended_sequential_DCT";
        case 0xc2: return "SOF2_progressive_DCT";
        case 0xc3: return "SOF3_lossless";
        case 0xc5: return "SOF5_differential_sequential_DCT";
        case 0xc6: return "SOF6_differential_progressive_DCT";
        case 0xc7: return "SOF7_differential_lossless";
        case 0xc9: return "SOF9_extended_sequential_arithmetic";
        case 0xca: return "SOF10_progressive_arithmetic";
        case 0xcb: return "SOF11_lossless_arithmetic";
        case 0xcd: return "SOF13_differential_sequential_arithmetic";
        case 0xce: return "SOF14_differential_progressive_arithmetic";
        case 0xcf: return "SOF15_differential_lossless_arithmetic";
        default: return "unknown_or_unreadable";
    }
}

int main(int argc, char **argv) {
    char original[1024], sequential[1024], progressive[1024], best[1024];
    char original_ppm[1024], sequential_ppm[1024], progressive_ppm[1024];
    char original_meta[1024], sequential_meta[1024], progressive_meta[1024];
    char command[8192], report_path[1024];
    CURL *curl = NULL;
    CURLcode cc;
    long status = 0L;
    download_state state;
    unsigned long long original_bytes, sequential_bytes, progressive_bytes;
    int seq_equal, prog_equal, seq_identical, prog_identical, seq_meta, prog_meta, sof;
    const char *best_method = "none";
    unsigned long long best_bytes = 0ULL;
    unsigned int image_width = 0U, image_height = 0U, image_components = 0U;
    FILE *report;
    int rc = EXIT_FAILURE;

    if (argc != 3 || !safe_directory(argv[2])) {
        fprintf(stderr, "Usage: %s <image-url> <safe-output-directory>\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (snprintf(original, sizeof(original), "%s/original.jpg", argv[2]) >= (int)sizeof(original) ||
        snprintf(sequential, sizeof(sequential), "%s/candidate.sequential.jpg", argv[2]) >= (int)sizeof(sequential) ||
        snprintf(progressive, sizeof(progressive), "%s/candidate.progressive.jpg", argv[2]) >= (int)sizeof(progressive) ||
        snprintf(best, sizeof(best), "%s/candidate.jpegtran.jpg", argv[2]) >= (int)sizeof(best) ||
        snprintf(original_ppm, sizeof(original_ppm), "%s/original.ppm", argv[2]) >= (int)sizeof(original_ppm) ||
        snprintf(sequential_ppm, sizeof(sequential_ppm), "%s/sequential.ppm", argv[2]) >= (int)sizeof(sequential_ppm) ||
        snprintf(progressive_ppm, sizeof(progressive_ppm), "%s/progressive.ppm", argv[2]) >= (int)sizeof(progressive_ppm) ||
        snprintf(original_meta, sizeof(original_meta), "%s/original.metadata.bin", argv[2]) >= (int)sizeof(original_meta) ||
        snprintf(sequential_meta, sizeof(sequential_meta), "%s/sequential.metadata.bin", argv[2]) >= (int)sizeof(sequential_meta) ||
        snprintf(progressive_meta, sizeof(progressive_meta), "%s/progressive.metadata.bin", argv[2]) >= (int)sizeof(progressive_meta) ||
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
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "TORS-research/0.3 (JPEG representation experiment)");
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
        "jpegtran -copy all -progressive -optimize -outfile '%s' '%s' && "
        "djpeg -pnm -outfile '%s' '%s' && "
        "djpeg -pnm -outfile '%s' '%s' && "
        "djpeg -pnm -outfile '%s' '%s'",
        sequential, original, progressive, original,
        original_ppm, original, sequential_ppm, sequential,
        progressive_ppm, progressive) >= (int)sizeof(command)) {
        fprintf(stderr, "Command is too long.\n");
        return EXIT_FAILURE;
    }
    if (system(command) != 0) {
        fprintf(stderr, "jpegtran/djpeg processing failed. Ensure libjpeg-turbo tools are installed.\n");
        return EXIT_FAILURE;
    }
    if (!file_size(original, &original_bytes) ||
        !file_size(sequential, &sequential_bytes) ||
        !file_size(progressive, &progressive_bytes)) {
        fprintf(stderr, "Could not measure JPEG files.\n");
        return EXIT_FAILURE;
    }
    seq_equal = files_equal(original_ppm, sequential_ppm);
    prog_equal = files_equal(original_ppm, progressive_ppm);
    seq_identical = files_equal(original, sequential);
    prog_identical = files_equal(original, progressive);
    sof = jpeg_sof_info(original, &image_width, &image_height, &image_components);
    seq_meta = jpeg_metadata_equal(original, sequential, original_meta, sequential_meta);
    prog_meta = jpeg_metadata_equal(original, progressive, original_meta, progressive_meta);
    if (seq_meta < 0 || prog_meta < 0) {
        fprintf(stderr, "JPEG metadata marker audit could not parse one or more files.\\n");
        return EXIT_FAILURE;
    }
    /* Audit streams are temporary; retain only the source and trial artifacts. */
    (void)remove(original_meta);
    (void)remove(sequential_meta);
    (void)remove(progressive_meta);

    if (seq_equal && seq_meta == 1 && sequential_bytes < original_bytes) {
        best_method = "sequential_optimize";
        best_bytes = sequential_bytes;
        if (!copy_file(sequential, best)) {
            fprintf(stderr, "Could not save selected candidate.\n");
            return EXIT_FAILURE;
        }
    }
    if (prog_equal && prog_meta == 1 && progressive_bytes < (best_method[0] == 'n' ? original_bytes : best_bytes)) {
        best_method = "progressive_optimize";
        best_bytes = progressive_bytes;
        if (!copy_file(progressive, best)) {
            fprintf(stderr, "Could not save selected candidate.\n");
            return EXIT_FAILURE;
        }
    }
    if (best_method[0] == 'n') {
        best_method = "original_fallback_no_valid_smaller_candidate";
        best_bytes = original_bytes;
        if (!copy_file(original, best)) return EXIT_FAILURE;
    }

    report = fopen(report_path, "w");
    if (report == NULL) {
        fprintf(stderr, "Could not create report.\n");
        return EXIT_FAILURE;
    }
    fprintf(report, "TORS JPEG experiment 03 - sequential vs progressive lossless representation\n");
    fprintf(report, "source_url=%s\n", argv[1]);
    fprintf(report, "http_status=%ld\n", status);
    fprintf(report, "downloaded_body_bytes=%llu\n", state.bytes);
    fprintf(report, "original_jpeg_bytes=%llu\n", original_bytes);
    fprintf(report, "original_sof_marker=0x%02X\n", sof < 0 ? 0 : sof);
    fprintf(report, "original_jpeg_frame_type=%s\n", sof_name(sof));
    fprintf(report, "image_width=%u\n", image_width);
    fprintf(report, "image_height=%u\n", image_height);
    fprintf(report, "component_count=%u\n", image_components);
    fprintf(report, "sequential_candidate_bytes=%llu\n", sequential_bytes);
    fprintf(report, "sequential_decoded_pixel_exact_match=%s\n", seq_equal ? "PASS" : "FAIL");
    fprintf(report, "sequential_jpeg_bitstream_identical_to_original=%s\n", seq_identical ? "YES" : "NO");
    fprintf(report, "progressive_candidate_bytes=%llu\n", progressive_bytes);
    fprintf(report, "progressive_decoded_pixel_exact_match=%s\n", prog_equal ? "PASS" : "FAIL");
    fprintf(report, "progressive_jpeg_bitstream_identical_to_original=%s\n", prog_identical ? "YES" : "NO");
    fprintf(report, "selected_method=%s\n", best_method);
    fprintf(report, "selected_candidate_bytes=%llu\n", best_bytes);
    fprintf(report, "selected_size_reduction_bytes=%lld\n",
        (long long)original_bytes - (long long)best_bytes);
    fprintf(report, "sequential_metadata_markers_exact_match=%s\n", seq_meta == 1 ? "PASS" : "FAIL");
    fprintf(report, "progressive_metadata_markers_exact_match=%s\n", prog_meta == 1 ? "PASS" : "FAIL");
    fprintf(report, "metadata_audit_scope=APP0-APP15_and_COM_marker_type_length_payload_and_order\n");
    fprintf(report, "metadata_audit_limit=does_not_compare_fill_byte_count_or_non_APP_COM_coding_markers\n");
    fprintf(report, "candidate_acceptance=pixel_exact_and_metadata_exact_and_strictly_smaller\n");
    fprintf(report, "metadata_policy=APPn_COM_segments_must_match_exactly\n");
    fprintf(report, "correctness_scope=decoded_pixel_stream_equality_using_same_djpeg_decoder_plus_APPn_COM_segment_equality\n");
    fprintf(report, "method=lossless_DCT_coefficient_transcode_with_sequential_and_progressive_Huffman_optimization\n");
    fprintf(report, "interpretation=offline_candidate_generation_not_network_savings_until_precomputed_before_delivery\n");
    fclose(report);

    printf("Downloaded: %llu bytes (HTTP %ld)\n", state.bytes, status);
    printf("Original JPEG: %llu bytes (%s, %u x %u, %u components)\n",
        original_bytes, sof_name(sof), image_width, image_height, image_components);
    printf("Sequential candidate: %llu bytes; pixel equality: %s; bitstream identical: %s\n",
        sequential_bytes, seq_equal ? "PASS" : "FAIL", seq_identical ? "YES" : "NO");
    printf("Progressive candidate: %llu bytes; pixel equality: %s; bitstream identical: %s\n",
        progressive_bytes, prog_equal ? "PASS" : "FAIL", prog_identical ? "YES" : "NO");
    printf("Selected: %s (%llu bytes)\n", best_method, best_bytes);
    printf("Note: candidate generation is offline and occurs after download; this run is not network saving.\n");
    rc = (seq_equal && prog_equal) ? EXIT_SUCCESS : EXIT_FAILURE;
    return rc;
}
