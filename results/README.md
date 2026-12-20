# Experimental Results

This directory contains performance evaluation results,
workload analysis, and supporting data for the SSD FTL Simulator.

## Directory Structure

| Directory | Description |
|---|---|
| [performance/](performance/) | Workload analysis, GC and static WL comparisons, and performance visualizations. |
| [report_data/](report_data/) | Experiment datasets, statistical summaries, and figures used in the formal performance reports. |

## 1. Performance Analysis

### CSV Files

| File | Description |
|---|---|
| performance_summary.csv | Summary of performance metrics across workloads and logical occupancy levels. |
| strategy_comparison.csv | Comparison between GC-only and GC + Static WL strategies. |

### Visualizations

| File | Description |
|---|---|
| block_erase_comparison.png | Block erase count distribution. |
| erase_stddev_vs_hot_write.png | Erase count standard deviation under different hot-write ratios. |
| migration_comparison.png | GC and WL data migration comparison. |
| wa_vs_hot_write.png | Write amplification under different hot-write ratios. |
| wa_vs_occupancy.png | Write amplification versus logical occupancy. |
| wear_gap_vs_hot_write.png | Wear gap under different hot-write ratios. |

## 2. Report Data

### CSV Files

| File | Description |
|---|---|
| performance_sweep.csv | GC-only parameter sweep (64 cases). |
| performance_comparison.csv | GC and static WL comparison (128 cases). |
| static_wl_optimization.csv | Static WL interval sweep (320 cases). |
| interval_summary.csv | Statistical summary of five static WL intervals. |
| occupancy_summary.csv | Statistical summary across logical occupancy levels. |

### Visualizations

| File | Description |
|---|---|
| wa_by_occupancy.png | Write amplification across logical occupancy levels. |
| wear_gap_by_occupancy.png | Wear gap comparison across logical occupancy levels. |
| wl_interval_tradeoff.png | Trade-off analysis of static WL check intervals. |

Some report datasets were reconstructed from saved experiment
results. See the detailed reports for data provenance and
validation procedures.

## 3. Validation Summary

- Functional tests: 77/77 PASS
- GC stress test: 1,000,000 successful updates
- Parameter sweep: 64/64 PASS
- GC and Static WL comparison: 128/128 PASS
- Static WL interval sweep: 320/320 PASS

## 4. Detailed Documentation

- [Performance Results & Limitations](../PERFORMANCE_RESULTS.md)
- [Detailed Performance Analysis (English)](../docs/performance_results.md)
- [Detailed Performance Analysis (Traditional Chinese)](../docs/performance_results_zh-TW.md)