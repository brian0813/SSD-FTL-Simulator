# Performance Results & Limitations

## 1. Validation

The Windows / VS Code / MinGW regression log dated 2026-12-17 reports:

| Test | Result |
|---|---:|
| Stage 1–6 functional tests | 77/77 PASS |
| Build and execution targets | 6/6 PASS |
| GC stress (500 runs × 2,000 updates) | 1,000,000 successful updates |
| GC stress no-free-page responses | 0 |
| Parameter sweep | 64/64 PASS |
| GC vs. static WL comparison | 128/128 PASS |
| Static WL interval sweep | 320/320 PASS |
| CSV validation | 3 files, 512/512 cases |

The results below use the available original experiment CSVs from the project, not the earlier supplemental Linux reference experiment. Their 64 sweep configurations match the GC-only comparison rows; the paired strategy summary matches the comparison counters; and interval 0 and 1 match the corresponding comparison runs. Program, migration, erase, wear-gap and interval-attempt accounting were checked. The regression log and CSVs are separate saved records, not a newly executed Windows regression.

## 2. Experimental design

| Parameter | Setting |
|---|---|
| NAND geometry | 3 blocks × 4 pages = 12 physical pages |
| Logical capacity | 8 logical pages |
| Active LPNs | 2, 4, 6, 8 (25%, 50%, 75%, 100% logical occupancy) |
| Workloads | Sequential, uniform random, hot/cold |
| Hot-write percentage | 50%, 70%, 90%, 99% (hot/cold only) |
| Random seeds | 12345, 54321, 2026 |
| Measured host updates per run | 1,200 (initial prefill excluded) |
| Policies | Wear-aware GC only; GC + explicit static WL |
| Static WL check interval | 0 (disabled), 1, 4, 16, 64 host updates |

Logical occupancy is the active LPN count divided by 8, not the percentage of physical pages used. The GC baseline already includes wear-aware victim tie-breaking. Static WL checks occur after successful host writes according to the selected interval. The same deterministic access sequence and initial setup are used for matched policy comparisons.

The workload grid contains 4 sequential, 12 uniform-random and 48 hot/cold configurations. There are 64 baseline runs, 128 policy runs (64 matched pairs) and 320 interval runs (64 configurations × 5 intervals).

## 3. Metrics

| Metric | Definition |
|---|---|
| Page write amplification (WA) | NAND page programs / successful host writes |
| Wear gap | Maximum block erase count − minimum block erase count |
| Erase standard deviation | Population standard deviation of block erase counts |
| GC / WL migrations | Number of successfully migrated pages |
| GC / WL cycles | Number of completed collection operations |
| Peak wear gap | Maximum wear gap sampled after a measured update and any scheduled WL check |
| Mean wear gap | Average wear gap over these samples |

For successful runs, NAND programs = host writes + GC migrations + WL migrations. Total block erases = GC cycles + WL cycles in these experiments. WL attempts = successes + no candidate + no free page. A rejected WL attempt is not the same as a failed host write.

## 4. GC-only vs. GC + static WL

The following are arithmetic means over 16 matched configurations at each occupancy (one sequential, three uniform-random, twelve hot/cold).

| Logical occupancy | WA: GC only | WA: GC + WL | Wear gap: GC only | Wear gap: GC + WL |
|---|---:|---:|---:|---:|
| 25% | 1.0000 | 1.0149 | 10.8125 | 3.0000 |
| 50% | 1.2457 | 1.2512 | 12.2500 | 2.8750 |
| 75% | 1.8947 | 1.9142 | 16.8125 | 3.0000 |
| 100% | 3.9975 | 3.9986 | 103.4375 | 103.1250 |

| Metric across 64 matched pairs | Lower | Unchanged | Higher |
|---|---:|---:|---:|
| Final wear gap | 40 | 20 | 4 |
| WA | 2 | 19 | 43 |
| Total erases | 2 | 23 | 39 |

Observations:

- Average WA increases with logical occupancy as GC must preserve more valid pages in this small model.
- At 25–75% occupancy, static WL substantially reduces mean final wear gap, at the cost of some additional page programs and/or erases.
- At 100% occupancy, static WL has little effect on mean final wear gap, even when many WL collections succeed. Available migration space and the choice of destination blocks constrain effectiveness.
- Static WL does not guarantee improved wear balance in every workload or a reduction in WA.

At full logical occupancy, the sequential GC-only case has 1,200 host writes, 4,797 NAND programs, 3,597 migrated pages and 1,199 GC cycles. WA = 4,797 / 1,200 = 3.9975. Three valid pages migrate per GC cycle in this run. The three block erase counts are 300, 300 and 599, yielding a wear gap of 299. Uniform-random seed 12345 has the same WA, but erase counts of 398, 411 and 390, with wear gap 21. Equal WA does not imply equal wear distribution.

## 5. Static WL scheduling experiment

Means below are over all 64 workload configurations for each interval; attempts, successes and rejection reasons are totals across those configurations.

| Interval (host updates) | Mean WA | Mean final gap | Mean peak gap | Mean sampled gap | Attempts | Successes | No candidate | No free page |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 (off) | 2.0345 | 35.8281 | 39.8438 | 20.6227 | 0 | 0 | 0 | 0 |
| 1 | 2.0447 | 28.0000 | 30.7813 | 15.5161 | 76800 | 10717 | 58248 | 7835 |
| 4 | 2.0410 | 27.7969 | 31.2813 | 15.5956 | 19200 | 2977 | 13913 | 2310 |
| 16 | 2.0439 | 28.6094 | 32.9063 | 16.1496 | 4800 | 1327 | 2865 | 608 |
| 64 | 2.0388 | 31.6563 | 36.6719 | 18.0600 | 1152 | 470 | 518 | 164 |

Interval 4 is a reasonable candidate for reducing final wear gap in this grid: it has the lowest overall mean final gap of the tested intervals and makes 75% fewer checks than interval 1. Its mean WA is also slightly lower. Interval 1 has a slightly lower mean peak gap and mean sampled gap. Interval 64 has the lowest mean WA among the enabled intervals but a higher final gap. No interval is universally optimal.

The final mean wear gap for the 48 configurations at 25–75% occupancy is 13.2917 with WL off, 2.9583 at interval 1 and 2.6875 at interval 4. At 100% occupancy, it is 103.4375 with WL off and 103.1250 at both intervals 1 and 4. For interval 4, 2,306 of the 4,800 WL checks at full occupancy are rejected for insufficient free pages; this is not a host-write failure.

These results support experimenting with a space-aware or occupancy-aware trigger rather than blindly increasing check frequency. This document does not change the implemented default interval of 1 when static WL is enabled through performance_run().

## 6. Limitations

- Small toy NAND geometry and one uint32_t value per page; results are not quantitatively representative of commercial SSDs.
- Page-level mapping is held in RAM. Persistent mapping, checkpoints, journaling and power-loss recovery are not implemented.
- Migration and mapping updates are not modeled as fully atomic transactions with rollback after interruption.
- No NAND latency, channel/die parallelism, controller queues, NVMe/SATA protocol, ECC or bad-block model.
- Single-threaded, synchronous simulation with no concurrent requests or real-time firmware constraints.
- Wear gap and erase dispersion are wear proxies, not physical endurance, and ignore retention, disturb and error rates.
- WA measures page operations and excludes prefill; not hardware IOPS, throughput, latency or real-device byte-level WA.
- Synthetic workloads use only three seeds for random modes and 1,200 measured updates per run. Real workload traces, long-duration runs, larger geometries and additional seeds are required for generalization.
- Fixed spare capacity and policy thresholds limit migration flexibility. Static WL may reject checks or increase erase and program overhead; lower wear gap alone does not prove longer SSD lifetime.

## 7. Reproducibility

Use the existing Windows regression workflow to regenerate performance_sweep.csv (64 data rows), performance_comparison.csv (128), and static_wl_optimization.csv (320). Retain the corresponding regression log. Use strategy_comparison.csv for the paired policy analysis and the interval CSV for tuning comparisons.

From the relevant CSV output directory in PowerShell:

```powershell
(Import-Csv .\performance_sweep.csv).Count
(Import-Csv .\performance_comparison.csv).Count
(Import-Csv .\static_wl_optimization.csv).Count
```

Expected values: 64, 128, 320. Confirm all runs completed, rather than relying just on row counts.

Future work: increase NAND geometry and spare-capacity flexibility; evaluate adaptive WL triggers, more realistic workloads and latency models; implement persistent metadata and recovery.
