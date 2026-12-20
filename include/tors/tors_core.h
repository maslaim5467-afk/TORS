#ifndef TORS_CORE_H
#define TORS_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum tors_status {
    TORS_STATUS_OK = 0,
    TORS_STATUS_INVALID_ARGUMENT = 1
} tors_status;

typedef struct tors_comparison {
    uint64_t baseline_bytes;
    uint64_t optimized_bytes;
    uint64_t bytes_avoided;
    uint64_t extra_bytes;
    double reduction_percent;
} tors_comparison;

/*
 * Compare two byte counts measured at the same network layer.
 *
 * reduction_percent is positive when the optimized transfer is smaller,
 * zero when equal, and negative when it is larger.
 * If baseline_bytes is zero, reduction_percent is defined as zero.
 */
tors_status tors_compare_transfers(
    uint64_t baseline_bytes,
    uint64_t optimized_bytes,
    tors_comparison *result
);

#ifdef __cplusplus
}
#endif

#endif
