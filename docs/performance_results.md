# SSD FTL Simulator | Performance results and limitations

[繁體中文](performance_results_zh-TW.md) · [Interval data](../results/report_data/interval_summary.csv) · [Occupancy data](../results/report_data/occupancy_summary.csv)

**Checking static wear leveling (WL) every four host updates gave the smallest average final wear gap in this grid.** Compared with garbage collection (GC) alone, the gap fell from 35.83 to 27.80 erases (−22.42%). Write amplification (WA) rose from 2.0345 to 2.0410 (+0.32%). At full logical occupancy, the gap barely changed. Checking after every write gave the lowest average gap over time.

## What the simulator measures

Each run starts with three blocks of four pages, eight logical pages and four spare pages. The benchmark prefills the active logical page numbers (LPNs), records the starting counters, then performs 1,200 updates. It checks the data for every active LPN after each update. Occupancy is the number of active LPNs divided by eight. At 100%, eight logical pages share twelve physical pages.

Each occupancy has 16 configurations. One is sequential, three are uniform random and twelve are hot/cold. Random workloads use seeds 12345, 54321 and 2026. Hot/cold workloads direct 50%, 70%, 90% or 99% of writes to the hot set, which contains one LPN for two active LPNs and two otherwise. Each interval uses the same 64 configurations. Comparisons match workload, active LPN count, hot set size, hot-write probability and seed.

| Metric | Calculation |
|---|---|
| Page WA | NAND page programs / measured host writes. Here it equals 1 + (GC page migrations + WL page migrations) / 1,200. |
| Final wear gap | Highest minus lowest block erase count after update 1,200. |
| Time-averaged gap | Mean of 1,200 gap samples taken after each write and any scheduled WL check. |
| Peak gap | Largest of those 1,200 samples. The tables average per-run peaks. |
| Erase standard deviation | Population standard deviation of the three final erase counts. |
| Cycles and migrations | A completed GC or WL cycle erases one block. Migrations count valid pages copied during those cycles. |

## 1. More active pages leave more data to copy

![GC-only write amplification by logical occupancy and workload](../results/report_data/wa_by_occupancy.png)

| Occupancy | Sequential WA | Uniform WA | Hot/cold WA | All 16 runs | Mean GC page migrations |
|---:|---:|---:|---:|---:|---:|
| 25% | 1.0000 | 1.0000 | 1.0000 | 1.0000 | 0.00 |
| 50% | 1.0000 | 1.2217 | 1.2722 | 1.2457 | 294.88 |
| 75% | 1.7125 | 1.8522 | 1.9206 | 1.8947 | 1,073.69 |
| 100% | 3.9975 | 3.9975 | 3.9975 | 3.9975 | 3,597.00 |

At 50% occupancy, the sequential run reclaimed blocks without copying valid pages. Uniform random writes required 266 copies per run on average. Hot/cold writes required about 327. At full occupancy, all 16 GC-only runs completed 1,199 erases and copied 3,597 valid pages, or three pages per erase. The 1,200 host writes therefore required 4,797 page programs, giving WA = 4,797 / 1,200 = 3.9975.

**Equal WA can hide very different wear.** The full-occupancy sequential run erased its blocks 300, 300 and 599 times, a gap of 299. The uniform run with seed 12345 erased them 398, 411 and 390 times, a gap of 21. Both issued the same number of programs and erases.

## 2. Static WL depends on available space

![Mean final wear gap with static WL off and checked after every write](../results/report_data/wear_gap_by_occupancy.png)

The baseline keeps the GC policy in place and disables explicit static WL. The enabled comparison checks after every write. A check can complete a collection, find no eligible victim or lack enough free pages for migration.

| Occupancy | Gap, GC only | Gap, GC + WL | WA, GC only | WA, GC + WL | Gap lower / same / higher |
|---:|---:|---:|---:|---:|---:|
| 25% | 10.8125 | 3.0000 | 1.0000 | 1.0149 | 9 / 5 / 2 |
| 50% | 12.2500 | 2.8750 | 1.2457 | 1.2512 | 13 / 2 / 1 |
| 75% | 16.8125 | 3.0000 | 1.8947 | 1.9142 | 13 / 2 / 1 |
| 100% | 103.4375 | 103.1250 | 3.9975 | 3.9986 | 5 / 11 / 0 |

In 40 of 64 pairs the final gap fell. Of those 40, **35 required more programs**, three used the same number and two used fewer. Across all 64 pairs, GC migrations fell from 79,449 to 48,953 while WL added 31,282 page copies. The net increase was 786 programs and 253 erases.

- **A case with a clear trade-off.** At six active LPNs, 99% hot writes and seed 12345, final block counts changed from 166 / 233 / 197 to 201 / 199 / 198. The gap fell from 67 to 3. It cost seven extra programs and two extra erases.
- **A counterexample.** At two active LPNs, 90% hot writes and seed 12345, the gap rose from 2 to 4 and WA rose from 1.0000 to 1.0108.
- **Full occupancy.** Of 19,200 checks, 9,823 completed, 1,542 found no candidate and 7,835 lacked free pages. These last events were skipped WL operations. Host writes still completed. Only five runs reduced the final gap, each by one erase. Many successful cycles therefore gave little improvement in the final spread.

Hot-write skew also matters. At full occupancy, increasing the hot-write probability from 50% to 99% raised the mean GC-only gap from 29.67 to 275.33 across three seeds. At 99%, the three gaps were 443, 172 and 211. The mean is sensitive to the chosen seeds.

## 3. Choosing a check interval

![Final wear gap, time-averaged wear gap and WA across five check intervals](../results/report_data/wl_interval_tradeoff.png)

Each row averages 64 runs. Check and completion counts are totals. A setting of 64 schedules 18 checks per run because the last 48 updates do not complete another interval.

| Updates per check | Final gap | Time-averaged gap | Mean peak | WA | Erases/run | Checks | Completed |
|---:|---:|---:|---:|---:|---:|---:|---:|
| Off | 35.8281 | 20.6227 | 39.8438 | **2.0345** | 609.61 | 0 | 0 |
| 1 | 28.0000 | **15.5161** | **30.7813** | 2.0447 | 613.56 | 76,800 | 10,717 |
| 4 | **27.7969** | 15.5956 | 31.2813 | 2.0410 | 612.89 | 19,200 | 2,977 |
| 16 | 28.6094 | 16.1496 | 32.9063 | 2.0439 | 613.61 | 4,800 | 1,327 |
| 64 | 31.6563 | 18.0600 | 36.6719 | 2.0388 | 611.42 | 1,152 | 470 |

**For this workload mix, start with interval 4 when final balance and check frequency matter.** It made 75% fewer checks than interval 1. It also used 288 fewer programs across the same 76,800 host writes. Compared with GC alone, it incurred 498 extra programs and 210 extra erases. The final gap improved in 40 cases, tied in 22 and worsened in two. The gap advantage over interval 1 was only 0.2031 erases on average.

Choose interval 1 if sustained or peak imbalance matters most. GC alone minimized average WA. Interval 64 had the lowest mean WA among enabled settings. The benchmark measures how often the simulator checks WL. It does not measure CPU time saved. These observations leave the implementation's default policy unchanged.

## Limitations and next experiment

- **Scale.** Three blocks make a single unevenly worn block influential. Larger geometries and several spare-capacity ratios would test whether the full-occupancy behavior persists.
- **Sampling.** Hot/cold accounts for 48 of 64 configurations. Each configuration has equal weight, so the three workload families have different weights. Three seeds and 1,200 updates per run provide descriptive comparisons. The small difference between intervals 1 and 4 needs longer runs and additional seeds.
- **Endurance.** A smaller gap can coexist with more erases. Predicting lifetime would require a wear model, failure thresholds and substantially longer traces.
- **Hardware scope.** The simulator counts page operations in memory. It omits NAND timing, controller queues, channel parallelism, ECC, bad-block management and power-loss recovery. The results cannot establish physical SSD latency, bandwidth or IOPS.

The next experiment should vary spare capacity at fixed host traces and compare intervals 1 and 4. Record free pages at each check alongside migration cost and the maximum block erase count.

## Data and validation

The Windows/MinGW regression on 2026-12-17 reported 6/6 targets, 77/77 unit tests, 1,000,000 GC updates with zero no-free-page responses, 16 mixed-workload runs and 512 CSV rows. The three CSVs contain overlapping configurations. The separate mixed-workload test uses its own setup and does not enter the averages above.

| File | Rows | Origin |
|---|---:|---|
| [Static WL interval sweep](../results/report_data/static_wl_optimization.csv) | 320 | Saved experiment output, 64 configurations × 5 intervals. Source for all charts. |
| [GC sweep](../results/report_data/performance_sweep.csv) | 64 | Reconstructed from the GC columns of the saved paired results. |
| [Policy comparison](../results/report_data/performance_comparison.csv) | 128 | Reconstructed from both modes of the saved paired results in benchmark order. |
| [Interval summary](../results/report_data/interval_summary.csv) | 5 | One row per interval, with averages, totals and paired outcomes. |
| [Occupancy summary](../results/report_data/occupancy_summary.csv) | 20 | One row per occupancy and interval. |

All shared counters and metrics matched between the paired results and intervals 0 and 1. Checks covered case uniqueness, program and erase accounting, block totals, wear gaps, dispersion and WL outcomes. The original December 17 CSV bytes were unavailable for direct hash comparison. To confirm byte identity, run the following from the repository root with the original regression folder available, before Git line-ending conversion.

```powershell
$run = '.\regression_output\20261217_091440_555'
$files = 'performance_sweep.csv', 'performance_comparison.csv', 'static_wl_optimization.csv'
foreach ($name in $files) {
    $original = (Get-FileHash -LiteralPath (Join-Path $run $name) -Algorithm SHA256 -ErrorAction Stop).Hash
    $report = (Get-FileHash -LiteralPath (Join-Path '.\results\report_data' $name) -Algorithm SHA256 -ErrorAction Stop).Hash
    if ($original -ne $report) { throw "SHA256 mismatch for $name" }
    Write-Host "MATCH  $name"
}
```

If a hash differs, compare the configuration keys and numeric columns before publishing. Row order, formatting and line endings can change a file hash.
