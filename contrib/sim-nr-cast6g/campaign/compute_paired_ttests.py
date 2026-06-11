#!/usr/bin/env python3
"""
Compute seed-paired two-sided t-tests for campaign KPIs.

    python3 compute_paired_ttests.py --campaign-root <path>
"""

from __future__ import annotations

import argparse
from pathlib import Path

import pandas as pd
from scipy import stats

SCENARIO_ORDER = [
    "load40_delay0",
    "load80_delay10",
    "load120_delay30",
]
SCENARIO_LABEL = {
    "load40_delay0": "S1",
    "load80_delay10": "S2",
    "load120_delay30": "S3",
}
CLASS_ORDER = ["FeMBB", "ERLLC", "LDHMC", "umMTC", "ELPC"]

# KPIs reported in the paper (column, label, lower_is_better).
KPI_SPECS = [
    ("jain_throughput_fairness", "Jain fairness", False),
    ("avg_throughput_mbps", "Throughput (Mbps)", False),
    ("avg_latency_ms", "Mean latency (ms)", True),
    ("p99_latency_ms", "P99 latency (ms)", True),
    ("post_warmup_avg_power_w_per_active_ue", "Per-UE power (W)", True),
]

PAIR_SPECS = [
    ("CCF", "Baseline"),
    ("FCF", "Baseline"),
    ("CCF", "FCF"),
]


def _sig_star(p: float) -> str:
    if p < 0.001:
        return "***"
    if p < 0.01:
        return "**"
    if p < 0.05:
        return "*"
    return "ns"


def _paired_ttest(a: pd.Series, b: pd.Series) -> tuple[float, float, float, float, int]:
    common = a.index.intersection(b.index)
    x = a.loc[common].astype(float)
    y = b.loc[common].astype(float)
    diff = x - y
    t_stat, p_val = stats.ttest_rel(x, y)
    return float(x.mean()), float(y.mean()), float(t_stat), float(p_val), len(common)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--campaign-root", required=True)
    args = ap.parse_args()
    root = Path(args.campaign_root).resolve()
    long_path = root / "all_runs_summary_long.csv"
    if not long_path.exists():
        raise FileNotFoundError(long_path)

    long_df = pd.read_csv(long_path)
    rows: list[dict] = []

    for scen in SCENARIO_ORDER:
        scen_df = long_df[long_df["scenario_id"] == scen]

        # Scenario-level Jain (identical across classes per run).
        jain = (
            scen_df.groupby(["seed", "controller"])["jain_throughput_fairness"]
            .first()
            .unstack("controller")
        )
        for a, b in PAIR_SPECS:
            if a not in jain.columns or b not in jain.columns:
                continue
            mean_a, mean_b, t_stat, p_val, n = _paired_ttest(jain[a], jain[b])
            rows.append(
                {
                    "scenario_id": scen,
                    "scenario": SCENARIO_LABEL[scen],
                    "traffic_type": "ALL",
                    "kpi": "jain_throughput_fairness",
                    "kpi_label": "Jain fairness",
                    "controller_a": a,
                    "controller_b": b,
                    "mean_a": mean_a,
                    "mean_b": mean_b,
                    "mean_diff": mean_a - mean_b,
                    "t_stat": t_stat,
                    "p_value": p_val,
                    "n_pairs": n,
                    "significance": _sig_star(p_val),
                    "lower_is_better": False,
                }
            )

        for traffic in CLASS_ORDER:
            sub = scen_df[scen_df["traffic_type"] == traffic]
            wide = sub.pivot(index="seed", columns="controller")
            for col, label, lower_better in KPI_SPECS:
                if col == "jain_throughput_fairness":
                    continue
                if col not in wide.columns.get_level_values(0):
                    continue
                frame = wide[col]
                for a, b in PAIR_SPECS:
                    if a not in frame.columns or b not in frame.columns:
                        continue
                    mean_a, mean_b, t_stat, p_val, n = _paired_ttest(frame[a], frame[b])
                    rows.append(
                        {
                            "scenario_id": scen,
                            "scenario": SCENARIO_LABEL[scen],
                            "traffic_type": traffic,
                            "kpi": col,
                            "kpi_label": label,
                            "controller_a": a,
                            "controller_b": b,
                            "mean_a": mean_a,
                            "mean_b": mean_b,
                            "mean_diff": mean_a - mean_b,
                            "t_stat": t_stat,
                            "p_value": p_val,
                            "n_pairs": n,
                            "significance": _sig_star(p_val),
                            "lower_is_better": lower_better,
                        }
                    )

    out = pd.DataFrame(rows)
    csv_path = root / "paired_ttest_summary.csv"
    out.to_csv(csv_path, index=False)

    # Compact LaTeX rows for canonical S2 / CCF vs FCF headline claims.
    key = out[
        (out["scenario"] == "S2")
        & (out["controller_a"] == "CCF")
        & (out["controller_b"] == "FCF")
        & (
            ((out["traffic_type"] == "ALL") & (out["kpi"] == "jain_throughput_fairness"))
            | (
                (out["traffic_type"] == "LDHMC")
                & (out["kpi"].isin(["avg_latency_ms", "post_warmup_avg_power_w_per_active_ue"]))
            )
            | (
                (out["traffic_type"].isin(["ERLLC", "umMTC"]))
                & (out["kpi"] == "avg_throughput_mbps")
            )
        )
    ].copy()

    tex_path = root / "paired_ttest_s2_ccf_fcf.tex"
    lines = []
    for _, r in key.iterrows():
        cls = r["traffic_type"] if r["traffic_type"] != "ALL" else "System"
        p_fmt = f"{r['p_value']:.2e}" if r["p_value"] < 0.001 else f"{r['p_value']:.3f}"
        lines.append(
            f"{cls} & {r['kpi_label']} & {r['mean_a']:.3f} & {r['mean_b']:.3f} & "
            f"{r['t_stat']:.2f} & {p_fmt} & {r['significance']} \\\\"
        )
    tex_path.write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"Wrote {csv_path} ({len(out)} rows)")
    print(f"Wrote {tex_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
