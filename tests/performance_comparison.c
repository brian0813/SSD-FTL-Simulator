#include "performance.h"
#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>
#include <stddef.h>

#define SWEEP_UPDATE_COUNT 1200
#define STATIC_WL_MODE_COUNT 2
#define SWEEP_EXPECTED_CASE_COUNT (64 * STATIC_WL_MODE_COUNT)
#define SWEEP_OUTPUT_FILE "performance_comparison.csv"

static const char *get_workload_name(int type)
{
    switch (type) {
        case WORKLOAD_SEQUENTIAL:
            return "sequential";

        case WORKLOAD_UNIFORM_RANDOM:
            return "uniform_random";

        case WORKLOAD_HOT_COLD:
            return "hot_cold";

        default:
            return "unknown";
    }
}

static void write_csv_header(FILE *csv)
{
    fprintf(csv, "workload_type,");
    fprintf(csv, "active_lpn_count,logical_occupancy_percent,");
    fprintf(csv, "hot_lpn_count,hot_write_percent,seed,");
    fprintf(csv, "static_wl_enabled,");
    fprintf(csv, "host_writes,nand_programs,");
    fprintf(csv, "gc_cycles,wl_cycles,");
    fprintf(csv, "gc_migrations,wl_migrations,");
    fprintf(csv, "total_erases,write_amplification,");
    fprintf(csv, "wear_gap,average_erase_count,erase_stddev");

    for (int block = 0; block < NAND_BLOCK_COUNT; block++) {
        fprintf(csv, ",block_%d_erases", block);
    }

    fprintf(csv, "\n");
}

static void write_csv_result(FILE *csv, const PerformanceConfig *config, const PerformanceResult *result)
{
    int occupancy = config->workload.active_lpn_count * 100 / FTL_LOGICAL_PAGE_COUNT;

    fprintf(csv, "%s,", get_workload_name(config->workload.type));
    fprintf(csv, "%d,%d,", config->workload.active_lpn_count, occupancy);
    fprintf(csv, "%d,%d,", config->workload.hot_lpn_count, config->workload.hot_write_percent);
    fprintf(csv, "%" PRIu32 ",", config->workload.seed);
    fprintf(csv, "%d,", config->enable_static_wl);

    fprintf(csv, "%" PRIu64 ",", result->perf.host_writes);
    fprintf(csv, "%" PRIu64 ",", result->perf.nand_programs);
    fprintf(csv, "%" PRIu64 ",", result->perf.gc_cycles);
    fprintf(csv, "%" PRIu64 ",", result->perf.wl_cycles);
    fprintf(csv, "%" PRIu64 ",", result->perf.gc_migrations);
    fprintf(csv, "%" PRIu64 ",", result->perf.wl_migrations);

    fprintf(csv, "%" PRIu64 ",", result->total_erases);
    fprintf(csv, "%.6f,", result->write_amplification);
    fprintf(csv, "%" PRIu32 ",", result->wear_gap);
    fprintf(csv, "%.6f,", result->average_erase_count);
    fprintf(csv, "%.6f", result->erase_stddev);

    for (int block = 0; block < NAND_BLOCK_COUNT; block++) {
        fprintf(csv, ",%" PRIu32, result->block_erase_counts[block]);
    }

    fprintf(csv, "\n");
}

static int run_case(FILE *csv, int type, int active_lpn_count, int hot_lpn_count, int hot_write_percent, uint32_t seed, int enable_static_wl)
{
    PerformanceConfig config = {0};
    PerformanceResult result = {0};

    config.workload.type = type;
    config.workload.active_lpn_count = active_lpn_count;
    config.workload.hot_lpn_count = hot_lpn_count;
    config.workload.hot_write_percent = hot_write_percent;
    config.workload.seed = seed;

    config.update_count = SWEEP_UPDATE_COUNT;
    config.enable_static_wl = enable_static_wl;

    if (!performance_run(&config, &result)) {
        fprintf(stderr, "Performance case failed.\n");
        fprintf(stderr, "Workload: %s\n", get_workload_name(type));
        fprintf(stderr, "Active LPN: %d\n", active_lpn_count);
        fprintf(stderr, "Hot LPN: %d\n", hot_lpn_count);
        fprintf(stderr, "Hot write percent: %d\n", hot_write_percent);
        fprintf(stderr, "Seed: %" PRIu32 "\n", seed);
        fprintf(stderr, "Static WL: %d\n", enable_static_wl);

        return 0;
    }

    write_csv_result(csv, &config, &result);

    if (ferror(csv)) {
        fprintf(stderr, "Failed to write CSV result.\n");
        return 0;
    }

    return 1;
}

static int run_sweep(FILE *csv)
{
    const int active_lpn_counts[] = {2, 4, 6, 8};
    const int hot_write_percents[] = {50, 70, 90, 99};
    const uint32_t seeds[] = {12345U, 54321U, 2026U};

    const size_t active_count = sizeof(active_lpn_counts) / sizeof(active_lpn_counts[0]);
    const size_t hot_percent_count = sizeof(hot_write_percents) / sizeof(hot_write_percents[0]);
    const size_t seed_count = sizeof(seeds) / sizeof(seeds[0]);

    int completed_cases = 0;

    for (int mode = 0; mode < STATIC_WL_MODE_COUNT; mode++) {
        printf("Running mode: %s\n", mode == 0 ? "GC Only" : "GC + Static WL");

        for (size_t a = 0; a < active_count; a++) {
            int active_lpn_count = active_lpn_counts[a];
            int hot_lpn_count = active_lpn_count == 2 ? 1 : 2;

            if (!run_case(csv, WORKLOAD_SEQUENTIAL, active_lpn_count, 0, 0, seeds[0], mode)) {
                return -1;
            }

            completed_cases++;

            for (size_t s = 0; s < seed_count; s++) {
                if (!run_case(csv, WORKLOAD_UNIFORM_RANDOM, active_lpn_count, 0, 0, seeds[s], mode)) {
                    return -1;
                }

                completed_cases++;
            }

            for (size_t h = 0; h < hot_percent_count; h++) {
                for (size_t s = 0; s < seed_count; s++) {
                    if (!run_case(csv, WORKLOAD_HOT_COLD, active_lpn_count, hot_lpn_count, hot_write_percents[h], seeds[s], mode)) {
                        return -1;
                    }

                    completed_cases++;
                }
            }
        }
    }

    return completed_cases;
}

int main(void)
{
    FILE *csv = fopen(SWEEP_OUTPUT_FILE, "w");

    if (csv == NULL) {
        fprintf(stderr, "Failed to open %s.\n", SWEEP_OUTPUT_FILE);
        return 1;
    }

    write_csv_header(csv);

    int completed_cases = run_sweep(csv);
    int write_failed = ferror(csv);
    int close_status = fclose(csv);

    if (completed_cases != SWEEP_EXPECTED_CASE_COUNT ||
        write_failed ||
        close_status != 0) {
        fprintf(stderr, "Performance comparison failed.\n");

        if (remove(SWEEP_OUTPUT_FILE) != 0) {
            fprintf(stderr, "Warning: incomplete CSV may remain.\n");
        }

        return 1;
    }

    printf("SSD FTL Simulator - GC / Static WL Comparison\n");
    printf("----------------------------------------\n");
    printf("Completed cases : %d/%d\n", completed_cases, SWEEP_EXPECTED_CASE_COUNT);
    printf("Updates per case: %d\n", SWEEP_UPDATE_COUNT);
    printf("Total updates   : %d\n", completed_cases * SWEEP_UPDATE_COUNT);
    printf("Static WL       : Disabled and Enabled\n");
    printf("Output file     : %s\n", SWEEP_OUTPUT_FILE);
    printf("Performance comparison completed successfully.\n");

    return 0;
}
