from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "results" / "performance"
CASE = ["workload_type", "active_lpn_count", "logical_occupancy_percent", "hot_lpn_count", "hot_write_percent", "seed"]
MODE = "static_wl_enabled"
METRICS = ["host_writes", "nand_programs", "gc_cycles", "wl_cycles", "gc_migrations", "wl_migrations", "total_erases", "write_amplification", "wear_gap", "average_erase_count", "erase_stddev", "block_0_erases", "block_1_erases", "block_2_erases"]
BLOCKS = ["block_0_erases", "block_1_erases", "block_2_erases"]
GROUP = CASE[:-1]
MODES = {0: "GC Only", 1: "GC + Static WL"}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_csv(filename, expected_rows):
    df = pd.read_csv(ROOT / filename)
    require(set(df.columns) == set(CASE + [MODE] + METRICS), f"{filename}: unexpected columns")
    require(len(df) == expected_rows, f"{filename}: unexpected row count")
    require(not df.isna().any().any(), f"{filename}: missing values")

    for column in CASE[1:] + [MODE] + METRICS:
        df[column] = pd.to_numeric(df[column], errors="raise")

    require(np.isfinite(df[CASE[1:] + [MODE] + METRICS]).all().all(), f"{filename}: non-finite values")
    require(not df.duplicated(CASE + [MODE]).any(), f"{filename}: duplicate cases")
    require(df[MODE].isin([0, 1]).all(), f"{filename}: invalid mode")
    require((df[METRICS] >= 0).all().all(), f"{filename}: negative statistics")
    require((df["host_writes"] == 1200).all(), f"{filename}: unexpected host writes")
    require(np.allclose(df["write_amplification"], df["nand_programs"] / df["host_writes"], atol=0.001, rtol=0), f"{filename}: WA mismatch")
    require((df["wear_gap"] == df[BLOCKS].max(axis=1) - df[BLOCKS].min(axis=1)).all(), f"{filename}: wear gap mismatch")
    require((df["total_erases"] == df[BLOCKS].sum(axis=1)).all(), f"{filename}: erase count mismatch")

    return df


def validate_cases(sweep, comparison):
    baseline = comparison[comparison[MODE] == 0]
    enabled = comparison[comparison[MODE] == 1]

    require(len(baseline) == len(enabled) == 64, "Expected 64 cases per mode")
    require((sweep[MODE] == 0).all(), "Sweep must be GC Only")

    pd.testing.assert_frame_equal(sweep.sort_values(CASE).reset_index(drop=True), baseline[sweep.columns].sort_values(CASE).reset_index(drop=True), check_dtype=False)

    require(set(map(tuple, baseline[CASE].to_numpy())) == set(map(tuple, enabled[CASE].to_numpy())), "Unmatched mode cases")

    expected = {(workload, active, hot): count for active in (2, 4, 6, 8) for workload, hot, count in [("sequential", 0, 1), ("uniform_random", 0, 3), *[("hot_cold", hot, 3) for hot in (50, 70, 90, 99)]]}

    for (workload, active, hot), count in expected.items():
        rows = baseline[(baseline["workload_type"] == workload) & (baseline["active_lpn_count"] == active)]

        if workload == "hot_cold":
            rows = rows[rows["hot_write_percent"] == hot]
            require((rows["hot_lpn_count"] == (1 if active == 2 else 2)).all(), "Unexpected hot LPN count")

        require(len(rows) == count and rows["seed"].nunique() == count, "Unexpected workload or seed count")

    require((baseline["logical_occupancy_percent"] == baseline["active_lpn_count"] * 100 / 8).all(), "Unexpected logical occupancy")
    require((baseline[["wl_cycles", "wl_migrations"]] == 0).all().all(), "GC Only has WL activity")


def build_summary(df):
    grouped = df.groupby(GROUP + [MODE], as_index=False)
    summary = grouped[METRICS].mean()
    counts = grouped["seed"].nunique().rename(columns={"seed": "seed_count"})

    return summary.merge(counts, on=GROUP + [MODE], validate="one_to_one")


def build_strategy_comparison(df):
    baseline = df[df[MODE] == 0][CASE + METRICS]
    enabled = df[df[MODE] == 1][CASE + METRICS]
    paired = baseline.merge(enabled, on=CASE, suffixes=("_gc", "_wl"), validate="one_to_one")

    for metric in ["write_amplification", "wear_gap", "erase_stddev", "total_erases", "gc_migrations", "wl_migrations"]:
        paired[f"delta_{metric}"] = paired[f"{metric}_wl"] - paired[f"{metric}_gc"]

    return paired


def save_plot(filename, xlabel, ylabel, title):
    plt.xlabel(xlabel)
    plt.ylabel(ylabel)
    plt.title(title)
    plt.grid(axis="y", alpha=0.3)
    plt.legend()
    plt.tight_layout()
    plt.savefig(OUTPUT / filename, dpi=180)
    plt.close()


def plot_wa_vs_occupancy(summary):
    plt.figure(figsize=(9, 5))
    styles = {0: "-", 1: "--"}

    for workload in ("sequential", "uniform_random", "hot_cold"):
        rows = summary[summary["workload_type"] == workload]

        if workload == "hot_cold":
            rows = rows[rows["hot_write_percent"] == 90]

        label = "hot_cold (90%)" if workload == "hot_cold" else workload

        for mode, name in MODES.items():
            data = rows[rows[MODE] == mode].sort_values("logical_occupancy_percent")
            plt.plot(data["logical_occupancy_percent"], data["write_amplification"], marker="o", linestyle=styles[mode], label=f"{label} / {name}")

    plt.xticks([25, 50, 75, 100])

    save_plot("wa_vs_occupancy.png", "Logical occupancy (%)", "Write amplification", "WA vs. logical occupancy")


def plot_hot_metric(summary, metric, ylabel, filename):
    plt.figure(figsize=(8, 5))

    rows = summary[(summary["workload_type"] == "hot_cold") & (summary["active_lpn_count"] == 8)]

    for mode, name in MODES.items():
        data = rows[rows[MODE] == mode].sort_values("hot_write_percent")
        plt.plot(data["hot_write_percent"], data[metric], marker="o", label=name)

    plt.xticks([50, 70, 90, 99])

    save_plot(filename, "Hot writes (%)", ylabel, f"{ylabel} vs. hot writes (8 active LPNs)")


def plot_grouped_bars(data, columns, labels, ylabel, title, filename):
    plt.figure(figsize=(8, 5))

    positions = np.arange(len(columns))
    width = 0.35

    for mode, name in MODES.items():
        row = data[data[MODE] == mode].iloc[0]
        plt.bar(positions + (mode - 0.5) * width, [row[column] for column in columns], width, label=name)

    plt.xticks(positions, labels)

    save_plot(filename, "", ylabel, title)


def main():
    sweep = load_csv("performance_sweep.csv", 64)
    comparison = load_csv("performance_comparison.csv", 128)

    validate_cases(sweep, comparison)

    summary = build_summary(comparison)
    paired = build_strategy_comparison(comparison)

    require(len(summary) == 48 and len(paired) == 64, "Unexpected summary size")

    representative = comparison[(comparison["workload_type"] == "hot_cold") & (comparison["active_lpn_count"] == 8) & (comparison["hot_write_percent"] == 90) & (comparison["seed"] == 12345)]

    require(len(representative) == 2, "Representative case missing")

    OUTPUT.mkdir(parents=True, exist_ok=True)

    summary.to_csv(OUTPUT / "performance_summary.csv", index=False, float_format="%.6f")
    paired.to_csv(OUTPUT / "strategy_comparison.csv", index=False, float_format="%.6f")

    plot_wa_vs_occupancy(summary)
    plot_hot_metric(summary, "write_amplification", "Write amplification", "wa_vs_hot_write.png")
    plot_hot_metric(summary, "wear_gap", "Wear gap", "wear_gap_vs_hot_write.png")
    plot_hot_metric(summary, "erase_stddev", "Erase standard deviation", "erase_stddev_vs_hot_write.png")

    plot_grouped_bars(representative, BLOCKS, ["Block 0", "Block 1", "Block 2"], "Erase count", "Block wear (8 LPNs, hot 90%, seed 12345)", "block_erase_comparison.png")

    plot_grouped_bars(representative, ["gc_migrations", "wl_migrations"], ["GC migrations", "WL migrations"], "Page migrations", "Migration cost (8 LPNs, hot 90%, seed 12345)", "migration_comparison.png")

    print(f"Sweep: {len(sweep)}/64")
    print(f"Comparison: {len(comparison)}/128")
    print(f"Summary: {len(summary)} rows")
    print(f"Paired comparison: {len(paired)} rows")
    print("PASS: CSV validation and visualization completed")
    print(f"Output: {OUTPUT}")


if __name__ == "__main__":
    main()