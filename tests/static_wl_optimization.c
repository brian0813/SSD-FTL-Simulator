#include "performance.h"
#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>
#include <stddef.h>

#define UPDATE_COUNT 1200
#define EXPECTED_CASES (64 * 5)
#define OUTPUT_FILE "static_wl_optimization.csv"

static int run_case(FILE *csv, int type, int active, int hot, int percent, uint32_t seed, int interval)
{
    PerformanceConfig config = {0};
    PerformanceResult result = {0};
    StaticWLDiagnostics debug = {0};

    config.workload.type = type;
    config.workload.active_lpn_count = active;
    config.workload.hot_lpn_count = hot;
    config.workload.hot_write_percent = percent;
    config.workload.seed = seed;
    config.update_count = UPDATE_COUNT;
    config.enable_static_wl = interval > 0;

    if (!performance_run_with_interval(&config, interval, &result, &debug)) {
        return 0;
    }

    uint64_t expected_attempts = interval > 0 ? (uint64_t)(UPDATE_COUNT / interval) : 0;

    if (debug.attempts != expected_attempts ||
        debug.attempts != debug.successes + debug.no_candidate + debug.no_free_page ||
        debug.successes != result.perf.wl_cycles ||
        result.perf.host_writes != UPDATE_COUNT ||
        result.perf.nand_programs != result.perf.host_writes + result.perf.gc_migrations + result.perf.wl_migrations ||
        result.total_erases != result.perf.gc_cycles + result.perf.wl_cycles ||
        debug.peak_wear_gap < result.wear_gap) {
        return 0;
    }

    uint64_t total = 0;
    uint32_t min = result.block_erase_counts[0];
    uint32_t max = min;

    for (int block = 0; block < NAND_BLOCK_COUNT; block++) {
        uint32_t count = result.block_erase_counts[block];
        total += count;

        if (count < min) {
            min = count;
        }

        if (count > max) {
            max = count;
        }
    }

    if (total != result.total_erases || max - min != result.wear_gap) {
        return 0;
    }

    const char *name = type == WORKLOAD_SEQUENTIAL ? "sequential" : (type == WORKLOAD_UNIFORM_RANDOM ? "uniform_random" : "hot_cold");

    fprintf(csv, "%s,%d,%d,%d,%" PRIu32 ",%d,", name, active, hot, percent, seed, interval);

    fprintf(csv, "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
            debug.attempts, debug.successes, debug.no_candidate, debug.no_free_page);

    fprintf(csv, "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
            result.perf.gc_cycles, result.perf.wl_cycles, result.perf.gc_migrations,
            result.perf.wl_migrations, result.total_erases);

    fprintf(csv, "%.6f,%" PRIu32 ",%.6f,%" PRIu32 ",%.6f",
            result.write_amplification, result.wear_gap, result.erase_stddev,
            debug.peak_wear_gap, debug.mean_wear_gap);

    for (int block = 0; block < NAND_BLOCK_COUNT; block++) {
        fprintf(csv, ",%" PRIu32, result.block_erase_counts[block]);
    }

    fprintf(csv, "\n");

    return !ferror(csv);
}

int main(void)
{
    const int intervals[] = {0, 1, 4, 16, 64};
    const int active_counts[] = {2, 4, 6, 8};
    const int percentages[] = {50, 70, 90, 99};
    const uint32_t seeds[] = {12345U, 54321U, 2026U};

    FILE *csv = fopen(OUTPUT_FILE, "w");

    if (csv == NULL) {
        return 1;
    }

    fprintf(csv, "workload_type,active_lpn_count,hot_lpn_count,hot_write_percent,seed,check_interval,attempts,successes,no_candidate,no_free_page,gc_cycles,wl_cycles,gc_migrations,wl_migrations,total_erases,write_amplification,wear_gap,erase_stddev,peak_wear_gap,mean_wear_gap");

    for (int block = 0; block < NAND_BLOCK_COUNT; block++) {
        fprintf(csv, ",block_%d_erases", block);
    }

    fprintf(csv, "\n");

    int completed = 0;
    int ok = 1;

    for (size_t m = 0; m < sizeof(intervals) / sizeof(intervals[0]) && ok; m++) {
        for (size_t a = 0; a < sizeof(active_counts) / sizeof(active_counts[0]) && ok; a++) {
            int active = active_counts[a];
            int hot = active == 2 ? 1 : 2;
            int interval = intervals[m];

            ok = run_case(csv, WORKLOAD_SEQUENTIAL, active, 0, 0, seeds[0], interval);
            completed += ok;

            for (size_t s = 0; s < sizeof(seeds) / sizeof(seeds[0]) && ok; s++) {
                ok = run_case(csv, WORKLOAD_UNIFORM_RANDOM, active, 0, 0, seeds[s], interval);
                completed += ok;
            }

            for (size_t p = 0; p < sizeof(percentages) / sizeof(percentages[0]) && ok; p++) {
                for (size_t s = 0; s < sizeof(seeds) / sizeof(seeds[0]) && ok; s++) {
                    ok = run_case(csv, WORKLOAD_HOT_COLD, active, hot, percentages[p], seeds[s], interval);
                    completed += ok;
                }
            }
        }
    }

    int write_failed = ferror(csv);
    int close_status = fclose(csv);

    if (!ok || completed != EXPECTED_CASES || write_failed || close_status != 0) {
        fprintf(stderr, "Static WL optimization failed after %d cases.\n", completed);
        remove(OUTPUT_FILE);
        return 1;
    }

    printf("Completed cases: %d/%d\n", completed, EXPECTED_CASES);
    printf("Output file: %s\n", OUTPUT_FILE);

    return 0;
}