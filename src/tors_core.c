#include "tors/tors_core.h"

tors_status tors_compare_transfers(
    uint64_t baseline_bytes,
    uint64_t optimized_bytes,
    tors_comparison *result
) {
    if (result == 0) {
        return TORS_STATUS_INVALID_ARGUMENT;
    }

    result->baseline_bytes = baseline_bytes;
    result->optimized_bytes = optimized_bytes;
    result->bytes_avoided = 0;
    result->extra_bytes = 0;
    result->reduction_percent = 0.0;

    if (optimized_bytes < baseline_bytes) {
        result->bytes_avoided = baseline_bytes - optimized_bytes;
    } else if (optimized_bytes > baseline_bytes) {
        result->extra_bytes = optimized_bytes - baseline_bytes;
    }

    if (baseline_bytes > 0) {
        result->reduction_percent =
            ((double)baseline_bytes - (double)optimized_bytes) /
            (double)baseline_bytes * 100.0;
    }

    return TORS_STATUS_OK;
}
