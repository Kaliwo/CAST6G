#!/usr/bin/env python3
"""Generate Baseline-only figures and stats for Paper 2 (ieee_access_paper2_testbed)."""

from __future__ import annotations

import argparse
import json
import math
import re
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd
import seaborn as sns
from scipy import stats

from ieee_figure_style import add_panel_label, apply_ieee_rc

SCENARIO_ORDER = [
    "load40_delay0",
    "load80_delay10",
    "load120_delay30",
]
CLASS_ORDER = ["FeMBB", "ERLLC", "LDHMC", "umMTC", "ELPC"]
SCEN_SHORT = {
    "load40_delay0": "S1",
    "load80_delay10": "S2",
    "load120_delay30": "S3",
}
SCEN_STYLE = {
    "S1": {"color": "#4d4d4d", "hatch": ""},
    "S2": {"color": "#d95f02", "hatch": "///"},
    "S3": {"color": "#1b9e77", "hatch": "\\\\"},
}

# QoS targets and priorities (Table tab:qos)
THR_TARGET = {
    "FeMBB": 800.0,
    "ERLLC": 50.0,
    "LDHMC": 100.0,
    "umMTC": 5.0,
    "ELPC": 1.0,
}
LAT_TARGET = {
    "FeMBB": 20.0,
    "ERLLC": 1.0,
    "LDHMC": 10.0,
    "umMTC": 50.0,
    "ELPC": 500.0,
}
PRIORITY = {"FeMBB": 3, "ERLLC": 5, "LDHMC": 4, "umMTC": 2, "ELPC": 1}


def _baseline_df(agg: pd.DataFrame) -> pd.DataFrame:
    return agg[agg["controller"] == "Baseline"].copy()


def compute_satisfaction(thr_mbps: float, lat_p90_ms: float, cls: str) -> float:
    thr_target = THR_TARGET[cls]
    lat_target = LAT_TARGET[cls]
    thr_score = min(1.0, math.log1p(max(0.0, thr_mbps)) / math.log1p(max(thr_target, 0.001)))
    lat_score = min(1.0, lat_target / max(lat_p90_ms, 0.001))
    if PRIORITY[cls] >= 4:
        return 0.3 * thr_score + 0.7 * lat_score
    return 0.6 * thr_score + 0.4 * lat_score


def load_per_run_baseline(campaign_root: Path) -> pd.DataFrame:
    long_path = campaign_root / "all_runs_summary_long.csv"
    if not long_path.exists():
        raise FileNotFoundError(long_path)
    df = pd.read_csv(long_path)
    df = df[(df["controller"] == "Baseline") & (df["manifest_status"] == "ok")].copy()
    df["scenario"] = df["scenario_id"].map(SCEN_SHORT)
    if "satisfaction_sc" in df.columns and df["satisfaction_sc"].notna().any():
        df["satisfaction"] = pd.to_numeric(df["satisfaction_sc"], errors="coerce")
    else:
        df["satisfaction"] = [
            compute_satisfaction(r.avg_throughput_mbps, r.p90_latency_ms, r.traffic_type)
            for r in df.itertuples()
        ]
    return df


def _class_metric(agg: pd.DataFrame, suffix: str) -> pd.DataFrame:
    rows = []
    for scen in SCENARIO_ORDER:
        for cls in CLASS_ORDER:
            kpi = f"{cls}.{suffix}"
            sub = agg[(agg["scenario_id"] == scen) & (agg["kpi"] == kpi)]
            if sub.empty:
                continue
            r = sub.iloc[0]
            rows.append(
                {
                    "scenario_id": scen,
                    "scenario": SCEN_SHORT[scen],
                    "class": cls,
                    "mean": float(r["mean"]),
                    "ci95_low": float(r["ci95_low"]),
                    "ci95_high": float(r["ci95_high"]),
                }
            )
    return pd.DataFrame(rows)


def _draw_grouped_panel(ax, df: pd.DataFrame, ylab: str, panel: str, logy: bool = False) -> None:
    n_cls = len(CLASS_ORDER)
    x = np.arange(n_cls, dtype=float)
    bar_w = 0.24
    offsets = np.linspace(-bar_w, bar_w, len(SCENARIO_ORDER))
    for off, scen in zip(offsets, SCENARIO_ORDER):
        short = SCEN_SHORT[scen]
        sub = df[df["scenario_id"] == scen].set_index("class").reindex(CLASS_ORDER)
        vals = sub["mean"].to_numpy()
        yerr_lo = np.maximum(0, vals - sub["ci95_low"].to_numpy())
        yerr_hi = np.maximum(0, sub["ci95_high"].to_numpy() - vals)
        style = SCEN_STYLE[short]
        ax.bar(
            x + off,
            vals,
            width=bar_w,
            color=style["color"],
            hatch=style["hatch"],
            edgecolor="black",
            linewidth=0.6,
            label=short,
            zorder=3,
        )
        ax.errorbar(
            x + off,
            vals,
            yerr=[yerr_lo, yerr_hi],
            fmt="none",
            ecolor="black",
            elinewidth=0.8,
            capsize=2,
            zorder=4,
        )
    ax.set_xticks(x)
    ax.set_xticklabels(CLASS_ORDER, rotation=35, ha="right")
    ax.set_ylabel(ylab, fontsize=9)
    ax.set_xlabel("")
    ax.grid(axis="y", alpha=0.25)
    add_panel_label(ax, panel)
    if logy:
        ax.set_yscale("log")


def _normalize_thr_by_target(thr: pd.DataFrame) -> pd.DataFrame:
    out = thr.copy()
    targets = out["class"].map(THR_TARGET)
    out["mean"] = out["mean"] / targets
    out["ci95_low"] = out["ci95_low"] / targets
    out["ci95_high"] = out["ci95_high"] / targets
    return out


def plot_baseline_kpis_split(agg: pd.DataFrame, out: Path, formats: list[str]) -> None:
    thr = _normalize_thr_by_target(_class_metric(agg, "avg_throughput_mbps"))
    lat = _class_metric(agg, "avg_latency_ms")

    fig, axes = plt.subplots(1, 2, figsize=(7.2, 2.75))
    _draw_grouped_panel(axes[0], thr, r"Throughput ratio $\bar{T}_c/T_c^*$", "(a)")
    _draw_grouped_panel(axes[1], lat, "Mean latency (ms)", "(b)", logy=True)
    handles = [
        plt.Rectangle(
            (0, 0),
            1,
            1,
            facecolor=SCEN_STYLE[s]["color"],
            hatch=SCEN_STYLE[s]["hatch"],
            edgecolor="black",
            linewidth=0.6,
            label=s,
        )
        for s in ["S1", "S2", "S3"]
    ]
    fig.legend(handles=handles, loc="upper center", bbox_to_anchor=(0.5, 1.02),
               ncol=3, frameon=False, fontsize=8)
    fig.subplots_adjust(top=0.82, bottom=0.22, wspace=0.35)
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_kpis_thr_lat.{fmt}", dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)

    jain_rows = []
    for scen in SCENARIO_ORDER:
        sub = agg[(agg["scenario_id"] == scen) & (agg["kpi"] == "jain_throughput_fairness")]
        if sub.empty:
            continue
        r = sub.iloc[0]
        jain_rows.append(
            {
                "scenario": SCEN_SHORT[scen],
                "mean": float(r["mean"]),
                "ci95_low": float(r["ci95_low"]),
                "ci95_high": float(r["ci95_high"]),
            }
        )
    jain = pd.DataFrame(jain_rows)

    fig, ax = plt.subplots(figsize=(3.4, 2.75))
    xj = np.arange(len(jain))
    for i, row in jain.iterrows():
        short = row["scenario"]
        style = SCEN_STYLE[short]
        lo = row["ci95_low"]
        hi = row["ci95_high"]
        ax.fill_between([xj[i] - 0.28, xj[i] + 0.28], lo, hi, color=style["color"], alpha=0.35, zorder=2)
        ax.bar(
            xj[i],
            row["mean"],
            width=0.55,
            color=style["color"],
            hatch=style["hatch"],
            edgecolor="black",
            linewidth=0.6,
            zorder=3,
        )
    ax.set_xticks(xj)
    ax.set_xticklabels(jain["scenario"])
    ax.set_ylabel("Jain fairness", fontsize=9)
    ax.set_ylim(0.0, max(jain["ci95_high"]) * 1.12)
    ax.grid(axis="y", alpha=0.25)
    add_panel_label(ax, "")
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_jain.{fmt}", dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)

    # Legacy combined figure (optional backward compat)
    fig, axes = plt.subplots(1, 3, figsize=(7.4, 2.65))
    _draw_grouped_panel(axes[0], thr, r"Throughput ratio $\bar{T}_c/T_c^*$", "(a)")
    _draw_grouped_panel(axes[1], lat, "Mean latency (ms)", "(b)", logy=True)
    for i, row in jain.iterrows():
        short = row["scenario"]
        style = SCEN_STYLE[short]
        axes[2].fill_between([xj[i] - 0.28, xj[i] + 0.28], row["ci95_low"], row["ci95_high"],
                             color=style["color"], alpha=0.35)
        axes[2].bar(xj[i], row["mean"], width=0.55, color=style["color"], hatch=style["hatch"],
                    edgecolor="black", linewidth=0.6)
    axes[2].set_xticks(xj)
    axes[2].set_xticklabels(jain["scenario"])
    axes[2].set_ylabel("Jain fairness", fontsize=9)
    axes[2].set_ylim(0.0, max(jain["ci95_high"]) * 1.15)
    axes[2].grid(axis="y", alpha=0.25)
    add_panel_label(axes[2], "(c)")
    fig.legend(handles=handles, loc="upper center", bbox_to_anchor=(0.5, 1.02), ncol=3, frameon=False, fontsize=8)
    fig.subplots_adjust(top=0.82, bottom=0.22, wspace=0.38)
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_kpis.{fmt}", dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)


def plot_satisfaction_boxplots(runs: pd.DataFrame, out: Path, formats: list[str]) -> None:
    fig, axes = plt.subplots(1, 3, figsize=(7.4, 2.85), sharey=True)
    palette = {c: f"C{i}" for i, c in enumerate(CLASS_ORDER)}
    for ax, scen in zip(axes, SCENARIO_ORDER):
        short = SCEN_SHORT[scen]
        sub = runs[runs["scenario_id"] == scen]
        data = [sub.loc[sub["traffic_type"] == c, "satisfaction"].to_numpy() for c in CLASS_ORDER]
        bp = ax.boxplot(
            data,
            labels=CLASS_ORDER,
            patch_artist=True,
            widths=0.55,
            medianprops={"color": "black", "linewidth": 1.0},
            whiskerprops={"linewidth": 0.8},
            capprops={"linewidth": 0.8},
            boxprops={"linewidth": 0.8},
        )
        for patch, cls in zip(bp["boxes"], CLASS_ORDER):
            patch.set_facecolor(palette[cls])
            patch.set_alpha(0.75)
        ax.set_title(short, fontsize=9)
        ax.set_xticklabels(CLASS_ORDER, rotation=35, ha="right")
        ax.set_ylim(0.0, 1.02)
        ax.axhline(0.8, color="#888888", linestyle="--", linewidth=0.7, zorder=1)
        ax.grid(axis="y", alpha=0.25)
        add_panel_label(ax, f"({chr(97 + list(SCENARIO_ORDER).index(scen))})")
    axes[0].set_ylabel(r"Satisfaction score $S_c$", fontsize=9)
    fig.subplots_adjust(bottom=0.22, wspace=0.28)
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_satisfaction.{fmt}", dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)


def plot_sla_dual_heatmap(agg: pd.DataFrame, out: Path, formats: list[str]) -> None:
    thr_rows, lat_rows = [], []
    for scen in SCENARIO_ORDER:
        for cls in CLASS_ORDER:
            k_thr = f"{cls}.sla_thr_violation_rate"
            k_lat = f"{cls}.sla_lat_violation_rate"
            st = agg[(agg["scenario_id"] == scen) & (agg["kpi"] == k_thr)]
            sl = agg[(agg["scenario_id"] == scen) & (agg["kpi"] == k_lat)]
            label = f"{SCEN_SHORT[scen]} | {cls}"
            if not st.empty:
                thr_rows.append({"row": label, "Throughput SLA": float(st.iloc[0]["mean"])})
            if not sl.empty:
                lat_rows.append({"row": label, "Latency SLA": float(sl.iloc[0]["mean"])})
    thr_df = pd.DataFrame(thr_rows).set_index("row")
    lat_df = pd.DataFrame(lat_rows).set_index("row")
    row_order = [f"{SCEN_SHORT[s]} | {c}" for s in SCENARIO_ORDER for c in CLASS_ORDER]
    combined = thr_df.join(lat_df, how="outer").reindex(row_order)

    fig, axes = plt.subplots(1, 2, figsize=(4.6, 4.2), sharey=True)
    vmax = max(0.45, float(combined.max().max()) * 1.05)
    sns.heatmap(
        combined[["Throughput SLA"]],
        annot=True,
        fmt=".3f",
        cmap="mako_r",
        vmin=0.0,
        vmax=vmax,
        annot_kws={"size": 7},
        cbar_kws={"shrink": 0.85},
        ax=axes[0],
    )
    axes[0].set_xlabel("Throughput SLA viol.")
    axes[0].set_ylabel("")
    sns.heatmap(
        combined[["Latency SLA"]],
        annot=True,
        fmt=".3f",
        cmap="mako_r",
        vmin=0.0,
        vmax=vmax,
        annot_kws={"size": 7},
        cbar_kws={"shrink": 0.85},
        ax=axes[1],
    )
    axes[1].set_xlabel("Latency SLA viol.")
    axes[1].set_ylabel("")
    fig.subplots_adjust(left=0.34, right=0.95, wspace=0.35)
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_sla_dual.{fmt}", dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)

    # Keep legacy single-metric heatmap
    plot_baseline_sla_heatmap(agg, out, formats)


def plot_baseline_sla_heatmap(agg: pd.DataFrame, out: Path, formats: list[str]) -> None:
    rows = []
    for scen in SCENARIO_ORDER:
        for cls in CLASS_ORDER:
            kpi = f"{cls}.sla_thr_violation_rate"
            sub = agg[(agg["scenario_id"] == scen) & (agg["kpi"] == kpi)]
            if sub.empty:
                continue
            rows.append({"row": f"{SCEN_SHORT[scen]} | {cls}", "value": float(sub.iloc[0]["mean"])})
    d = pd.DataFrame(rows)
    row_order = [f"{SCEN_SHORT[s]} | {c}" for s in SCENARIO_ORDER for c in CLASS_ORDER]
    p = d.set_index("row").reindex(row_order)["value"].to_frame("Baseline")

    fig, ax = plt.subplots(figsize=(2.2, 4.2))
    sns.heatmap(
        p,
        annot=True,
        fmt=".3f",
        cmap="mako_r",
        vmin=0.0,
        vmax=max(0.45, float(p["Baseline"].max()) * 1.05),
        annot_kws={"size": 7},
        cbar_kws={"shrink": 0.85, "label": "Violation rate"},
        ax=ax,
    )
    ax.set_xlabel("")
    ax.set_ylabel("")
    fig.subplots_adjust(left=0.38, right=0.92)
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_sla_heatmap.{fmt}", dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)


def scenario_stat_tests(runs: pd.DataFrame) -> dict:
    """One-way ANOVA across S1/S2/S3 per metric; pairwise S1 vs S3 t-test."""
    results: dict = {}
    metrics = {
        "jain": ("jain_throughput_fairness", None),
        "FeMBB_thr": ("avg_throughput_mbps", "FeMBB"),
        "LDHMC_lat_viol": ("sla_lat_violation_rate", "LDHMC"),
        "FeMBB_thr_viol": ("sla_thr_violation_rate", "FeMBB"),
        "FeMBB_sat": ("satisfaction", "FeMBB"),
        "LDHMC_sat": ("satisfaction", "LDHMC"),
    }
    for key, (col, cls) in metrics.items():
        groups = []
        for scen in SCENARIO_ORDER:
            if cls is None:
                # Jain: one value per seed (any class row)
                g = runs[runs["scenario_id"] == scen].groupby("seed")[col].first().to_numpy()
            else:
                g = runs[(runs["scenario_id"] == scen) & (runs["traffic_type"] == cls)][col].to_numpy()
            groups.append(g)
        f_stat, p_anova = stats.f_oneway(*groups)
        t_stat, p_ttest = stats.ttest_ind(groups[0], groups[-1], equal_var=False)
        results[key] = {
            "anova_p": float(p_anova),
            "s1_vs_s3_p": float(p_ttest),
            "s1_mean": float(np.mean(groups[0])),
            "s3_mean": float(np.mean(groups[-1])),
        }
    return results


def plot_satisfaction_timeline(metrics_csv: Path, out: Path, formats: list[str]) -> None:
    """Rolling 2000-sample satisfaction every 200 ms from per-packet metrics."""
    df = pd.read_csv(metrics_csv)
    if "time_s" not in df.columns:
        for alt in ("timestamp_s", "t_s", "sim_time_s"):
            if alt in df.columns:
                df = df.rename(columns={alt: "time_s"})
                break
    required = {"time_s", "ue_type", "throughput_mbps", "latency_ms"}
    if not required.issubset(df.columns):
        raise ValueError(f"metrics CSV missing columns; have {list(df.columns)}")

    tick_s = 0.2
    warmup_s = 60.0
    horizon_s = 300.0
    window = 2000
    ticks = np.arange(warmup_s, horizon_s + 1e-9, tick_s)

    series: dict[str, list[float]] = {c: [] for c in CLASS_ORDER}
    for t in ticks:
        wdf = df[(df["time_s"] <= t) & (df["time_s"] > max(0.0, t - 120.0))]  # recent packets
        for cls in CLASS_ORDER:
            cdf = wdf[wdf["ue_type"] == cls]
            if len(cdf) < 5:
                series[cls].append(np.nan)
                continue
            thr_tail = cdf["throughput_mbps"].tail(min(50, len(cdf))).mean()
            lat_p90 = np.quantile(cdf["latency_ms"], 0.90)
            series[cls].append(compute_satisfaction(thr_tail, lat_p90, cls))

    fig, ax = plt.subplots(figsize=(7.0, 2.85))
    for cls in CLASS_ORDER:
        ax.plot(ticks, series[cls], label=cls, linewidth=1.2)
    ax.axvline(warmup_s, color="#888888", linestyle="--", linewidth=0.8, label="Warmup end")
    ax.set_xlim(0, horizon_s)
    ax.set_ylim(0.0, 1.02)
    ax.set_xlabel("Simulation time (s)")
    ax.set_ylabel(r"Satisfaction score $S_c$")
    ax.grid(alpha=0.25)
    ax.legend(ncol=3, fontsize=7, loc="lower right")
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_satisfaction_timeline.{fmt}", dpi=300,
                    bbox_inches="tight", facecolor="white")
    plt.close(fig)


def parse_ctrl_trace_log(log_path: Path) -> pd.DataFrame | None:
    pat = re.compile(
        r"\[CTRL\] t=([\d.]+) .* sat=\{([^}]+)\}"
    )
    rows = []
    for line in log_path.read_text(encoding="utf-8", errors="ignore").splitlines():
        m = pat.search(line)
        if not m:
            continue
        t = float(m.group(1))
        sat_part = m.group(2)
        row = {"time_s": t}
        for item in sat_part.split(","):
            item = item.strip()
            if ":" not in item:
                continue
            k, v = item.split(":", 1)
            row[k.strip()] = float(v)
        rows.append(row)
    if not rows:
        return None
    return pd.DataFrame(rows)


def plot_satisfaction_timeline_from_trace(trace_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    fig, ax = plt.subplots(figsize=(7.0, 2.85))
    for cls in CLASS_ORDER:
        if cls in trace_df.columns:
            ax.plot(trace_df["time_s"], trace_df[cls], label=cls, linewidth=1.2)
    ax.axvline(60.0, color="#888888", linestyle="--", linewidth=0.8, label="Warmup end")
    ax.set_xlim(0, 300)
    ax.set_ylim(0.0, 1.02)
    ax.set_xlabel("Simulation time (s)")
    ax.set_ylabel(r"Satisfaction score $S_c$")
    ax.grid(alpha=0.25)
    ax.legend(ncol=3, fontsize=7, loc="lower right")
    for fmt in formats:
        fig.savefig(out / f"fig_baseline_satisfaction_timeline.{fmt}", dpi=300,
                    bbox_inches="tight", facecolor="white")
    plt.close(fig)


def main() -> int:
    parser = argparse.ArgumentParser(description="Paper 2 Baseline-only figures")
    parser.add_argument("--campaign-root", required=True)
    parser.add_argument("--figures-dir", default="")
    parser.add_argument("--formats", default="png,pdf")
    parser.add_argument("--paper-ready", action="store_true")
    parser.add_argument("--metrics-csv", default="", help="Optional per-packet metrics for timeline figure")
    parser.add_argument("--ctrl-trace-log", default="", help="Optional [CTRL] stderr log for timeline")
    parser.add_argument("--stats-json", default="", help="Write scenario statistical tests to JSON path")
    args = parser.parse_args()

    root = Path(args.campaign_root).resolve()
    out = Path(args.figures_dir).resolve() if args.figures_dir else (root / "figures")
    agg_path = root / "aggregate_summary.csv"
    if not agg_path.exists():
        raise FileNotFoundError(agg_path)

    agg = _baseline_df(pd.read_csv(agg_path))
    runs = load_per_run_baseline(root)
    formats = [x.strip().lower() for x in args.formats.split(",") if x.strip()]

    sns.set_theme(style="whitegrid", context="paper")
    apply_ieee_rc(compact=args.paper_ready)

    out.mkdir(parents=True, exist_ok=True)
    plot_baseline_kpis_split(agg, out, formats)
    plot_satisfaction_boxplots(runs, out, formats)
    plot_sla_dual_heatmap(agg, out, formats)

    stats_out = scenario_stat_tests(runs)
    if args.stats_json:
        Path(args.stats_json).write_text(json.dumps(stats_out, indent=2), encoding="utf-8")
    else:
        print(json.dumps(stats_out, indent=2))

    if args.metrics_csv:
        plot_satisfaction_timeline(Path(args.metrics_csv), out, formats)
    elif args.ctrl_trace_log:
        tdf = parse_ctrl_trace_log(Path(args.ctrl_trace_log))
        if tdf is not None:
            plot_satisfaction_timeline_from_trace(tdf, out, formats)

    print(f"Baseline Paper 2 figures written to: {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
