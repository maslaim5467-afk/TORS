#include "tors/tors_r12.h"
#include "tors/formats/raw12/r12a.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH 256U
#define HEIGHT 256U
#define SAMPLE_COUNT ((size_t)WIDTH * (size_t)HEIGHT)

static uint32_t next_random(uint32_t *state) {
    *state ^= *state << 13U;
    *state ^= *state >> 17U;
    *state ^= *state << 5U;
    return *state;
}

static void fill_pattern(uint16_t *samples, unsigned int pattern) {
    static const uint16_t phase_base[4] = {180U, 380U, 590U, 790U};
    uint32_t random_state = UINT32_C(0x6d2b79f5);
    size_t y;

    for (y = 0U; y < HEIGHT; ++y) {
        size_t x;
        for (x = 0U; x < WIDTH; ++x) {
            uint16_t value;
            if (pattern == 2U) {
                value = (uint16_t)(next_random(&random_state) & 4095U);
            } else {
                const size_t phase = (x & 1U) + 2U * (y & 1U);
                uint32_t generated = (uint32_t)phase_base[phase] +
                    (uint32_t)(x / 2U) * 2U + (uint32_t)(y / 2U) * 3U;
                if (pattern == 1U && x >= WIDTH / 2U) {
                    generated += 500U;
                }
                if (pattern == 1U && y >= (HEIGHT * 3U) / 4U) {
                    generated += 350U;
                }
                value = (uint16_t)generated;
            }
            samples[y * WIDTH + x] = value;
        }
    }
}

static int run_pattern(const char *name, unsigned int pattern) {
    uint16_t *original = NULL;
    uint16_t *restored = NULL;
    uint8_t *old_encoded = NULL;
    uint8_t *new_encoded = NULL;
    size_t old_size = 0U;
    size_t new_size = 0U;
    const size_t packed_12_size = (SAMPLE_COUNT * 12U + 7U) / 8U;
    const size_t tile_count = ((WIDTH + 15U) / 16U) * ((HEIGHT + 15U) / 16U);
    const size_t new_capacity = packed_12_size + tile_count + 128U;
    int success = 0;

    original = (uint16_t *)malloc(SAMPLE_COUNT * sizeof(uint16_t));
    restored = (uint16_t *)malloc(SAMPLE_COUNT * sizeof(uint16_t));
    old_encoded = (uint8_t *)malloc(SAMPLE_COUNT * 2U);
    new_encoded = (uint8_t *)malloc(new_capacity);
    if (original == NULL || restored == NULL || old_encoded == NULL ||
        new_encoded == NULL) {
        fprintf(stderr, "Allocation failed for pattern %s.\n", name);
        goto cleanup;
    }

    fill_pattern(original, pattern);
    if (tors_r12_encode(original, WIDTH, HEIGHT, old_encoded,
        SAMPLE_COUNT * 2U, &old_size) != TORS_R12_OK) {
        fprintf(stderr, "TORS-R12 encode failed for pattern %s.\n", name);
        goto cleanup;
    }
    if (tors_r12a_encode(original, WIDTH, HEIGHT, new_encoded,
        new_capacity, &new_size) != TORS_R12A_OK) {
        fprintf(stderr, "TORS-R12A encode failed for pattern %s.\n", name);
        goto cleanup;
    }
    if (tors_r12a_decode(new_encoded, new_size, WIDTH, HEIGHT, restored,
        SAMPLE_COUNT) != TORS_R12A_OK ||
        memcmp(original, restored, SAMPLE_COUNT * sizeof(uint16_t)) != 0) {
        fprintf(stderr, "TORS-R12A exact reconstruction failed for %s.\n", name);
        goto cleanup;
    }

    {
        const size_t selected_size =
            new_size < packed_12_size ? new_size : packed_12_size;
        const double saving_percent =
            100.0 * (double)(packed_12_size - selected_size) /
            (double)packed_12_size;
        printf("pattern=%s packed12_baseline=%zu old_r12_varint=%zu "
            "r12a_candidate=%zu selected_with_original_fallback=%zu "
            "r12a_round_trip=PASS selected_saving_percent=%.3f\n",
            name, packed_12_size, old_size, new_size, selected_size,
            saving_percent);
    }
    success = 1;

cleanup:
    free(original);
    free(restored);
    free(old_encoded);
    free(new_encoded);
    return success;
}

int main(void) {
    puts("TORS-R12A synthetic benchmark v1");
    printf("dimensions=%ux%u samples=%zu block=16x16\n",
        WIDTH, HEIGHT, SAMPLE_COUNT);
    if (!run_pattern("smooth_gradient", 0U) ||
        !run_pattern("piecewise_edges", 1U) ||
        !run_pattern("deterministic_noise", 2U)) {
        return EXIT_FAILURE;
    }
    puts("Note: synthetic in-memory benchmark only; not a real RAW-file or network-transfer result.");
    return EXIT_SUCCESS;
}
