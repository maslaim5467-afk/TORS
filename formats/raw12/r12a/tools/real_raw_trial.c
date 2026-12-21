#include "tors/tors_r12.h"
#include "tors/formats/raw12/r12a.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>
#include <zstd.h>

#define W 3280U
#define H 3280U
#define N ((size_t)W * (size_t)H)
#define RAW_BYTES ((N / 2U) * 3U)
#define RAW_BLOB "28f0c415c8980b89c39c33db2190a9ee7922f55e"
#define JSON_BLOB "6c5c85d75427b2759c9732dffbbf9db8736aa8c6"

static uint8_t *read_all(const char *path, size_t *length) {
    FILE *f = fopen(path, "rb");
    long n;
    uint8_t *p;
    if (f == NULL) return NULL;
    if (fseek(f, 0L, SEEK_END) != 0 || (n = ftell(f)) < 0L ||
        fseek(f, 0L, SEEK_SET) != 0) { fclose(f); return NULL; }
    p = (uint8_t *)malloc(n == 0L ? 1U : (size_t)n);
    if (p == NULL || fread(p, 1U, (size_t)n, f) != (size_t)n) {
        free(p); fclose(f); return NULL;
    }
    if (fclose(f) != 0) { free(p); return NULL; }
    *length = (size_t)n;
    return p;
}

static int write_all(const char *path, const uint8_t *p, size_t n) {
    FILE *f = fopen(path, "wb");
    int ok;
    if (f == NULL) return 0;
    ok = fwrite(p, 1U, n, f) == n;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int path_join(char *out, size_t cap, const char *dir, const char *name) {
    int n = snprintf(out, cap, "%s/%s", dir, name);
    return n >= 0 && (size_t)n < cap;
}

static int metadata_ok(const uint8_t *p, size_t n) {
    char *s = (char *)malloc(n + 1U);
    int ok;
    if (s == NULL) return 0;
    memcpy(s, p, n); s[n] = '\0';
    ok = strstr(s, "\"width\" : 3280") != NULL &&
         strstr(s, "\"height\" : 3280") != NULL &&
         strstr(s, "\"representation\" : \"rawPacked\"") != NULL &&
         strstr(s, "\"endianness\" : \"big\"") != NULL &&
         strstr(s, "\"bitsPerPixel\" : 12") != NULL &&
         strstr(s, "\"upperLeftPixel\" : \"b\"") != NULL;
    free(s);
    return ok;
}

int main(int argc, char **argv) {
    uint8_t *raw = NULL, *json = NULL, *repacked = NULL;
    uint8_t *r12 = NULL, *r12a = NULL, *r12a_best = NULL, *zbuf = NULL;
    uint8_t *zstd_work = NULL, *zstd_best = NULL;
    uint16_t *samples = NULL, *decoded = NULL;
    size_t raw_n = 0U, json_n = 0U, repacked_n = 0U;
    size_t r12_n = 0U, r12a_n[4] = {0U, 0U, 0U, 0U};
    size_t r12a_best_n = 0U, r12a_cap, r12_cap, i, tile_index;
    const unsigned int r12a_tile_logs[4] = {3U, 4U, 5U, 6U};
    unsigned int r12a_best_tile_log2 = 4U;
    double r12a_encode_s[4] = {0.0, 0.0, 0.0, 0.0};
    double r12a_decode_s[4] = {0.0, 0.0, 0.0, 0.0};
    uLongf z_n;
    uLong z_cap;
    uLongf z_restore_n;
    size_t zstd_cap, zstd_best_n = 0U, zstd_n[4] = {0U, 0U, 0U, 0U};
    const int zstd_levels[4] = {1, 3, 9, 19};
    double zstd_encode_s[4] = {0.0, 0.0, 0.0, 0.0};
    double zstd_decode_s[4] = {0.0, 0.0, 0.0, 0.0};
    int zstd_best_level = 0;
    uint16_t minv = 4095U, maxv = 0U;
    unsigned long long sum = 0ULL;
    clock_t t0, t1;
    double z_s, z_dec_s, r12_dec_s;
    char path[1024];
    FILE *report = NULL;
    size_t base_total, r12a_total, z_total, zstd_total, selected_total;
    size_t selected_payload;
    const char *selected;
    int status = EXIT_FAILURE;

    if (argc != 4) {
        fprintf(stderr, "Usage: %s input.raw input.json output-dir\n", argv[0]);
        return EXIT_FAILURE;
    }
    raw = read_all(argv[1], &raw_n);
    json = read_all(argv[2], &json_n);
    if (raw == NULL || json == NULL || raw_n != RAW_BYTES ||
        !metadata_ok(json, json_n)) {
        fprintf(stderr, "Input files or RAW metadata do not match fixture.\n");
        goto done;
    }

    samples = (uint16_t *)malloc(N * sizeof(uint16_t));
    decoded = (uint16_t *)malloc(N * sizeof(uint16_t));
    repacked = (uint8_t *)malloc(RAW_BYTES);
    r12_cap = N * 2U;
    r12 = (uint8_t *)malloc(r12_cap);
    r12a_cap = RAW_BYTES + (((size_t)W + 7U) / 8U) *
        (((size_t)H + 7U) / 8U) + 16U;
    r12a = (uint8_t *)malloc(r12a_cap);
    r12a_best = (uint8_t *)malloc(r12a_cap);
    z_cap = compressBound((uLong)raw_n);
    zbuf = (uint8_t *)malloc((size_t)z_cap);
    zstd_cap = ZSTD_compressBound(raw_n);
    zstd_work = (uint8_t *)malloc(zstd_cap);
    zstd_best = (uint8_t *)malloc(zstd_cap);
    if (samples == NULL || decoded == NULL || repacked == NULL ||
        r12 == NULL || r12a == NULL || r12a_best == NULL || zbuf == NULL ||
        zstd_work == NULL || zstd_best == NULL) {
        fprintf(stderr, "Allocation failure.\n"); goto done;
    }

    if (tors_r12a_unpack_12be(raw, raw_n, samples, N, N) != TORS_R12A_OK)
        { fprintf(stderr, "12-bit unpack failed.\n"); goto done; }
    for (i = 0U; i < N; ++i) {
        if (samples[i] < minv) minv = samples[i];
        if (samples[i] > maxv) maxv = samples[i];
        sum += samples[i];
    }
    if (tors_r12a_pack_12be(samples, N, repacked, RAW_BYTES, &repacked_n)
        != TORS_R12A_OK || repacked_n != raw_n ||
        memcmp(raw, repacked, raw_n) != 0) {
        fprintf(stderr, "Initial RAW byte round-trip failed.\n"); goto done;
    }

    if (tors_r12_encode(samples, W, H, r12, r12_cap, &r12_n) != TORS_R12_OK)
        { fprintf(stderr, "R12 encode failed.\n"); goto done; }
    t0 = clock();
    if (tors_r12_decode(r12, r12_n, W, H, decoded, N) != TORS_R12_OK ||
        memcmp(samples, decoded, N * sizeof(uint16_t)) != 0) {
        fprintf(stderr, "R12 exact sample round-trip failed.\n"); goto done;
    }
    t1 = clock(); r12_dec_s = (double)(t1 - t0) / CLOCKS_PER_SEC;

    for (tile_index = 0U; tile_index < 4U; ++tile_index) {
        t0 = clock();
        if (tors_r12a_encode_with_tile_log2(samples, W, H,
            r12a_tile_logs[tile_index], r12a, r12a_cap, &r12a_n[tile_index])
            != TORS_R12A_OK) {
            fprintf(stderr, "R12A encode failed for tile size %u.\n",
                1U << r12a_tile_logs[tile_index]);
            goto done;
        }
        t1 = clock();
        r12a_encode_s[tile_index] = (double)(t1 - t0) / CLOCKS_PER_SEC;

        t0 = clock();
        if (tors_r12a_decode(r12a, r12a_n[tile_index], W, H, decoded, N)
            != TORS_R12A_OK) {
            fprintf(stderr, "R12A decode failed for tile size %u.\n",
                1U << r12a_tile_logs[tile_index]);
            goto done;
        }
        t1 = clock();
        r12a_decode_s[tile_index] = (double)(t1 - t0) / CLOCKS_PER_SEC;

        if (memcmp(samples, decoded, N * sizeof(uint16_t)) != 0 ||
            tors_r12a_pack_12be(decoded, N, repacked, RAW_BYTES, &repacked_n)
                != TORS_R12A_OK ||
            repacked_n != raw_n || memcmp(raw, repacked, raw_n) != 0) {
            fprintf(stderr, "R12A exact reconstruction failed for tile size %u.\n",
                1U << r12a_tile_logs[tile_index]);
            goto done;
        }
        if (r12a_best_n == 0U || r12a_n[tile_index] < r12a_best_n) {
            r12a_best_n = r12a_n[tile_index];
            r12a_best_tile_log2 = r12a_tile_logs[tile_index];
            memcpy(r12a_best, r12a, r12a_best_n);
        }
    }

    z_n = z_cap;
    t0 = clock();
    if (compress2(zbuf, &z_n, raw, (uLong)raw_n, Z_BEST_COMPRESSION) != Z_OK)
        { fprintf(stderr, "zlib compression failed.\n"); goto done; }
    t1 = clock(); z_s = (double)(t1 - t0) / CLOCKS_PER_SEC;

    z_restore_n = (uLongf)raw_n;
    t0 = clock();
    if (uncompress(repacked, &z_restore_n, zbuf, z_n) != Z_OK ||
        z_restore_n != (uLongf)raw_n || memcmp(raw, repacked, raw_n) != 0) {
        fprintf(stderr, "zlib exact round-trip failed.\n"); goto done;
    }
    t1 = clock(); z_dec_s = (double)(t1 - t0) / CLOCKS_PER_SEC;

    for (i = 0U; i < 4U; ++i) {
        size_t restored_n;
        t0 = clock();
        zstd_n[i] = ZSTD_compress(zstd_work, zstd_cap, raw, raw_n,
            zstd_levels[i]);
        t1 = clock();
        if (ZSTD_isError(zstd_n[i])) {
            fprintf(stderr, "Zstandard level %d compression failed: %s\n",
                zstd_levels[i], ZSTD_getErrorName(zstd_n[i]));
            goto done;
        }
        zstd_encode_s[i] = (double)(t1 - t0) / CLOCKS_PER_SEC;

        t0 = clock();
        restored_n = ZSTD_decompress(repacked, raw_n, zstd_work, zstd_n[i]);
        t1 = clock();
        if (ZSTD_isError(restored_n) || restored_n != raw_n ||
            memcmp(raw, repacked, raw_n) != 0) {
            fprintf(stderr, "Zstandard level %d exact round-trip failed.\n",
                zstd_levels[i]);
            goto done;
        }
        zstd_decode_s[i] = (double)(t1 - t0) / CLOCKS_PER_SEC;

        if (zstd_best_n == 0U || zstd_n[i] < zstd_best_n) {
            zstd_best_n = zstd_n[i];
            zstd_best_level = zstd_levels[i];
            memcpy(zstd_best, zstd_work, zstd_best_n);
        }
    }

    if (!path_join(path, sizeof(path), argv[3], "candidate.r12a") ||
        !write_all(path, r12a_best, r12a_best_n)) goto done;
    if (!path_join(path, sizeof(path), argv[3], "candidate.zlib") ||
        !write_all(path, zbuf, (size_t)z_n)) goto done;
    if (!path_join(path, sizeof(path), argv[3], "candidate.zstd") ||
        !write_all(path, zstd_best, zstd_best_n)) goto done;
    if (!path_join(path, sizeof(path), argv[3], "raw-repacked-check.bin") ||
        !write_all(path, repacked, repacked_n)) goto done;
    if (!path_join(path, sizeof(path), argv[3], "report.txt")) goto done;
    report = fopen(path, "w");
    if (report == NULL) goto done;

    base_total = raw_n + json_n;
    r12a_total = r12a_best_n + json_n;
    z_total = (size_t)z_n + json_n;
    zstd_total = zstd_best_n + json_n;
    selected = "original_RAW_fallback";
    selected_payload = raw_n;
    if (r12a_best_n < selected_payload) {
        selected = "TORS-R12A";
        selected_payload = r12a_best_n;
    }
    if ((size_t)z_n < selected_payload) {
        selected = "zlib_best_compression";
        selected_payload = (size_t)z_n;
    }
    if (zstd_best_n < selected_payload) {
        selected = "Zstandard";
        selected_payload = zstd_best_n;
    }
    selected_total = selected_payload + json_n;

    fprintf(report, "TORS real RAW experiment — R12A\n");
    fprintf(report, "source_repository=imageio/test_images\n");
    fprintf(report, "source_raw=IMG_0001__frame.raw\nsource_metadata=IMG_0001__frame.json\n");
    fprintf(report, "source_raw_git_blob_sha=%s\nsource_metadata_git_blob_sha=%s\n",
        RAW_BLOB, JSON_BLOB);
    fprintf(report, "dimensions=%ux%u\nsample_count=%zu\n", W, H, N);
    fprintf(report, "representation=rawPacked\nbits_per_sample=12\nbyte_order=big_endian\n");
    fprintf(report, "mosaic=r,gr:gb,b\nupper_left_pixel=b\n");
    fprintf(report, "raw_payload_bytes=%zu\nmetadata_sidecar_bytes=%zu\n", raw_n, json_n);
    fprintf(report, "sample_min=%u\nsample_max=%u\nsample_mean=%.6f\n",
        (unsigned int)minv, (unsigned int)maxv, (double)sum / (double)N);
    fprintf(report, "raw_unpack_repack_byte_exact=PASS\n");
    fprintf(report, "previous_r12_varint_bytes=%zu\n", r12_n);
    fprintf(report, "previous_r12_sample_round_trip_exact=PASS\n");
    fprintf(report, "previous_r12_decode_cpu_seconds=%.6f\n", r12_dec_s);
    fprintf(report, "r12a_tile_sweep=8,16,32,64\n");
    for (tile_index = 0U; tile_index < 4U; ++tile_index) {
        fprintf(report, "r12a_tile_%u_bytes=%zu\n",
            1U << r12a_tile_logs[tile_index], r12a_n[tile_index]);
        fprintf(report, "r12a_tile_%u_encode_cpu_seconds=%.6f\n",
            1U << r12a_tile_logs[tile_index], r12a_encode_s[tile_index]);
        fprintf(report, "r12a_tile_%u_decode_cpu_seconds=%.6f\n",
            1U << r12a_tile_logs[tile_index], r12a_decode_s[tile_index]);
        fprintf(report, "r12a_tile_%u_round_trip_exact=PASS\n",
            1U << r12a_tile_logs[tile_index]);
    }
    fprintf(report, "r12a_best_tile_log2=%u\nr12a_best_tile_size=%u\n",
        r12a_best_tile_log2, 1U << r12a_best_tile_log2);
    fprintf(report, "r12a_candidate_bytes=%zu\n", r12a_best_n);
    fprintf(report, "r12a_sample_round_trip_exact=PASS\nr12a_packed_raw_round_trip_exact=PASS\n");
    fprintf(report, "zlib_level=9\nzlib_candidate_bytes=%lu\n", (unsigned long)z_n);
    fprintf(report, "zlib_encode_cpu_seconds=%.6f\nzlib_decode_cpu_seconds=%.6f\n",
        z_s, z_dec_s);
    fprintf(report, "zlib_exact_round_trip=PASS\n");
    fprintf(report, "zstd_version=%s\n", ZSTD_versionString());
    fprintf(report, "zstd_tested_levels=1,3,9,19\n");
    for (i = 0U; i < 4U; ++i) {
        fprintf(report, "zstd_level_%d_bytes=%zu\n", zstd_levels[i], zstd_n[i]);
        fprintf(report, "zstd_level_%d_encode_cpu_seconds=%.6f\n",
            zstd_levels[i], zstd_encode_s[i]);
        fprintf(report, "zstd_level_%d_decode_cpu_seconds=%.6f\n",
            zstd_levels[i], zstd_decode_s[i]);
        fprintf(report, "zstd_level_%d_exact_round_trip=PASS\n", zstd_levels[i]);
    }
    fprintf(report, "zstd_best_level=%d\nzstd_best_candidate_bytes=%zu\n",
        zstd_best_level, zstd_best_n);
    fprintf(report, "baseline_payload_plus_metadata_bytes=%zu\n", base_total);
    fprintf(report, "r12a_payload_plus_metadata_bytes=%zu\n", r12a_total);
    fprintf(report, "zlib_payload_plus_metadata_bytes=%zu\n", z_total);
    fprintf(report, "zstd_payload_plus_metadata_bytes=%zu\n", zstd_total);
    fprintf(report, "best_selected_method=%s\nselected_payload_plus_metadata_bytes=%zu\n",
        selected, selected_total);
    fprintf(report, "selected_total_saving_bytes=%zu\nselected_total_saving_percent=%.6f\n",
        base_total - selected_total,
        100.0 * (double)(base_total - selected_total) / (double)base_total);
    fprintf(report, "metadata_policy=unchanged_JSON_sidecar_included_in_totals\n");
    fprintf(report, "experiment_scope=offline_actual_RAW_payload_codec_test\n");
    fprintf(report, "network_savings_claim=NO_original_download_precedes_encoding\n");
    if (fclose(report) != 0) { report = NULL; goto done; }
    report = NULL;
    status = EXIT_SUCCESS;

done:
    if (report != NULL) fclose(report);
    free(raw); free(json); free(repacked); free(r12); free(r12a); free(r12a_best); free(zbuf);
    free(zstd_work); free(zstd_best);
    free(samples); free(decoded);
    return status;
}
