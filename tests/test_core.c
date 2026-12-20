#include "tors/tors_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        failures++; \
    } \
} while (0)

static void test_reduction(void) {
    tors_comparison result;

    CHECK(tors_compare_transfers(1000, 700, &result) == TORS_STATUS_OK);
    CHECK(result.bytes_avoided == 300);
    CHECK(result.extra_bytes == 0);
    CHECK(fabs(result.reduction_percent - 30.0) < 0.000001);
}

static void test_increase(void) {
    tors_comparison result;

    CHECK(tors_compare_transfers(1000, 1200, &result) == TORS_STATUS_OK);
    CHECK(result.bytes_avoided == 0);
    CHECK(result.extra_bytes == 200);
    CHECK(fabs(result.reduction_percent - (-20.0)) < 0.000001);
}

static void test_zero_baseline(void) {
    tors_comparison result;

    CHECK(tors_compare_transfers(0, 100, &result) == TORS_STATUS_OK);
    CHECK(result.bytes_avoided == 0);
    CHECK(result.extra_bytes == 100);
    CHECK(result.reduction_percent == 0.0);
}

static void test_null_result(void) {
    CHECK(tors_compare_transfers(100, 50, NULL) == TORS_STATUS_INVALID_ARGUMENT);
}

int main(void) {
    test_reduction();
    test_increase();
    test_zero_baseline();
    test_null_result();

    if (failures != 0) {
        fprintf(stderr, "%d test(s) failed.\n", failures);
        return EXIT_FAILURE;
    }

    puts("All TORS core tests passed.");
    return EXIT_SUCCESS;
}
