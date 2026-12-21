# SSD FTL Simulator

A personal C project that models the core mechanisms of an SSD Flash Translation Layer (FTL), including NAND flash constraints, logical-to-physical mapping, out-of-place updates, garbage collection, and static wear leveling.

The simulator also includes deterministic workload generation, performance analysis, and automated regression testing. It is an in-memory educational model, not production SSD firmware.

## Highlights

- Page-level logical-to-physical (L2P) mapping and circular free-page allocation.
- Out-of-place updates with invalid-page tracking and mapping consistency checks.
- Garbage collection (GC) with valid-page migration, safe block erase, and wear-aware victim tie-breaking.
- Static wear leveling (WL) with configurable check intervals and free-space checks.
- Sequential, uniform-random, and hot/cold workloads with reproducible random seeds.
- **77/77 functional tests passed and 1,000,000 successful GC stress-test updates.**
- Performance evaluation across 64 workload configurations and five WL check intervals.

## FTL Architecture

```mermaid
flowchart TD
    H["Host read / write"] --> F["FTL: L2P mapping"]
    F --> R["Read mapped physical page"]
    F --> W["Out-of-place write"]
    W --> A["Free-page allocation"]
    A --> P["Program new physical page"]
    P --> U["Update L2P and invalidate old page"]
    P --> N["NAND model: read / program / erase"]
    A -.-> G["Garbage collection when needed"]
    G --> M["Valid-page migration"]
    U -.-> S["Scheduled static WL check after successful write"]
    S --> M
    M --> N
    M -.-> F
    R --> N
```

GC reclaims space by relocating valid pages before erasing a victim block. Static WL additionally attempts to redistribute wear by relocating data from suitable low-wear blocks, even when that data is not frequently updated. A scheduled WL check may be skipped when its conditions are not satisfied.

### NAND Geometry

| Parameter | Value |
|---|---:|
| Blocks | 3 |
| Pages per block | 4 |
| Physical pages | 12 |
| Logical pages | 8 |
| Additional physical capacity | 4 pages |

Pages transition from ERASED to PROGRAMMED to INVALID; only a block erase restores them to ERASED. Logical occupancy is the number of active LPNs divided by 8, not physical occupancy.

## Validation Results

Windows / VS Code / MinGW regression results recorded on 2026-12-17:

| Test | Result |
|---|---:|
| Functional tests | 77/77 PASS |
| Build and execution targets | 6/6 PASS |
| GC stress test (500 runs × 2,000 updates) | 1,000,000 successful updates |
| GC stress no-free-page responses | 0 |
| Parameter sweep | 64/64 PASS |
| GC vs. static WL comparison | 128/128 PASS |
| Static WL interval sweep | 320/320 PASS |

The three experiment CSVs contain 512 data rows in total, including overlapping configurations.

## Performance Evaluation

Each workload configuration uses 1,200 measured host updates after initial prefill. Workloads cover four logical occupancy levels (25%, 50%, 75%, 100%), sequential and uniform-random access, hot/cold access with four hot-write probabilities, and deterministic seeds for random workloads.

### Write Amplification and Logical Occupancy

![Write amplification versus logical occupancy](results/report_data/wa_by_occupancy.png)

Write amplification (WA) is the number of NAND page programs divided by successful host writes. Higher logical occupancy generally increases valid-page migration overhead during GC in this model.

### Static Wear Leveling Optimization

Five check intervals were evaluated: 0 (disabled), 1, 4, 16, and 64 successful host updates.

| WL check interval | Mean WA | Mean final wear gap |
|---:|---:|---:|
| 0 (GC only) | 2.0345 | 35.8281 |
| 1 | 2.0447 | 28.0000 |
| 4 | 2.0410 | 27.7969 |
| 16 | 2.0439 | 28.6094 |
| 64 | 2.0388 | 31.6563 |

![Static WL interval trade-off](results/report_data/wl_interval_tradeoff.png)

Interval 4 has the lowest mean final wear gap among the tested settings:

- **22.42% lower mean final wear gap** relative to GC only.
- **0.32% higher mean WA** relative to GC only.
- **75% fewer WL checks** compared with interval 1.

Interval 1 achieves slightly better mean sampled and peak wear gaps. Interval 4 is therefore a promising trade-off for this experiment, not a universally optimal strategy or a change to the implemented default. Check counts are not measured CPU execution time.

See [Performance Results & Limitations](PERFORMANCE_RESULTS.md) for methodology, additional results, and data provenance.

## Repository Structure

```text
SSD-FTL-Simulator/
├── .vscode/                    VS Code build and debug configuration
├── docs/                       English and Traditional Chinese reports
├── results/
│   ├── performance/            Workload analysis and visualizations
│   ├── report_data/            Report datasets, summaries, and figures
│   └── README.md               Results directory guide
├── tests/                      Test, workload, and analysis utilities
├── nand.c / nand.h             NAND model and interfaces
├── ftl.c / ftl.h               FTL mapping, GC, and WL
├── main.c                      Main functional test entry point
├── performance_sweep.csv       Parameter sweep output
├── performance_comparison.csv  Policy comparison output
├── static_wl_optimization.csv  WL interval sweep output
├── run_regression.ps1          Windows regression workflow
├── PERFORMANCE_RESULTS.md      Performance results and limitations
└── README.md                   Project overview
```

## Build and Run (Windows)

### Requirements

- Windows, VS Code, and MinGW GCC with C11 support.
- PowerShell.
- Python 3 with pandas, NumPy, and Matplotlib for optional analysis.

From the repository root, confirm GCC is available:

```powershell
gcc --version
```

Run the existing regression workflow:

```powershell
.\run_regression.ps1
```

Alternatively, use the configured VS Code build and debug targets in `.vscode/`. Verify the regression summary before interpreting results.

### Regenerate Performance Visualizations

After generating the experiment CSVs, install the Python dependencies if needed:

```powershell
python -m pip install pandas numpy matplotlib
python .\tests\performance_analysis.py
```

The analysis script writes its output under `results/performance/`.

### Verify CSV Row Counts

```powershell
(Import-Csv .\performance_sweep.csv).Count
(Import-Csv .\performance_comparison.csv).Count
(Import-Csv .\static_wl_optimization.csv).Count
```

Expected counts: 64, 128, and 320. Row counts alone do not replace regression validation.

## Documentation

- [Performance Results & Limitations](PERFORMANCE_RESULTS.md)
- [Detailed Performance Analysis (English)](docs/performance_results.md)
- [Detailed Performance Analysis (Traditional Chinese)](docs/performance_results_zh-TW.md)
- [Experimental Results Guide](results/README.md)

## Limitations and Future Work

- Small NAND geometry and one 32-bit value per page.
- In-memory mapping without persistent metadata or power-loss recovery.
- Synchronous, single-threaded execution without NAND timing, multi-channel parallelism, or controller queues.
- No physical endurance, ECC, bad-block, or NVMe/SATA protocol model.
- Page operation counts are not real-device throughput, latency, or IOPS.
- Future work: larger geometries, configurable spare capacity, adaptive WL triggers, longer and more realistic workloads, and persistent metadata recovery.
