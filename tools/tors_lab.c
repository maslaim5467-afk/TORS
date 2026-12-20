#include "tors/tors_core.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static int parse_bytes(const char *text, uint64_t *value) {
    char *end = NULL;
    unsigned long long parsed;

    if (text == NULL || value == NULL || text[0] == '\0' || text[0] == '-') {
        return 0;
    }

    errno = 0;
    parsed = strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') {
        return 0;
    }

    *value = (uint64_t)parsed;
    return 1;
}

int main(int argc, char **argv) {
    uint64_t baseline_bytes;
    uint64_t optimized_bytes;
    tors_comparison comparison;

    if (argc != 3) {
        fprintf(stderr, "Usage: %s <baseline-bytes> <optimized-bytes>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (!parse_bytes(argv[1], &baseline_bytes) ||
        !parse_bytes(argv[2], &optimized_bytes)) {
        fprintf(stderr, "Error: byte counts must be non-negative integers.\n");
        return EXIT_FAILURE;
    }

    if (tors_compare_transfers(
            baseline_bytes,
            optimized_bytes,
            &comparison
        ) != TORS_STATUS_OK) {
        fprintf(stderr, "Error: could not compare transfer measurements.\n");
        return EXIT_FAILURE;
    }

    printf("Baseline:       %" PRIu64 " bytes\n", comparison.baseline_bytes);
    printf("Optimized:      %" PRIu64 " bytes\n", comparison.optimized_bytes);
    printf("Bytes avoided:  %" PRIu64 " bytes\n", comparison.bytes_avoided);
    printf("Extra bytes:    %" PRIu64 " bytes\n", comparison.extra_bytes);
    printf("Reduction:      %.2f%%\n", comparison.reduction_percent);

    return EXIT_SUCCESS;
}
