#!/usr/bin/env python3
"""
Generate publication-ready figures from IEEE Access campaign outputs.
"""

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Iterable

import matplotlib.pyplot as plt
import matplotlib.transforms as mtransforms
import numpy as np
import pandas as pd
import seaborn as sns

from ieee_figure_style import (
    CTRL_COLORS,
    CTRL_HATCH,
    CTRL_ORDER,
    add_panel_label,
    apply_bar_hatches,
    apply_ieee_rc,
    controller_legend_handles,
)

SCENARIO_ORDER = [
    "load40_delay0",
    "load80_delay10",
    "load120_delay30",
]
CLASS_ORDER = ["FeMBB", "ERLLC", "LDHMC", "umMTC", "ELPC"]
CTRL_PALETTE = CTRL_COLORS
PAPER_COMPACT = False


def pretty_scenario(x: str) -> str:
    if PAPER_COMPACT:
        return (
            x.replace("load40_delay0", "S1")
            .replace("load80_delay10", "S2")
            .replace("load120_delay30", "S3")
        )
    return (
        x
        .replace("load40_delay0", "Load40/Delay0")
        .replace("load80_delay10", "Load80/Delay10")
        .replace("load120_delay30", "Load120/Delay30")
    )


def ensure_columns(df: pd.DataFrame, cols: Iterable[str]) -> None:
    missing = [c for c in cols if c not in df.columns]
    if missing:
        raise ValueError(f"Missing required columns: {missing}")


def save_fig(path: Path, formats: list[str]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    plt.tight_layout()
    for fmt in formats:
        out = path.with_suffix(f".{fmt}")
        plt.savefig(out, dpi=300, bbox_inches="tight")
    plt.close()


def plot_ci_bars(agg: pd.DataFrame, out: Path, formats: list[str]) -> None:
    core = [
        "FeMBB.avg_throughput_mbps",
        "ERLLC.p99_latency_ms",
        "LDHMC.avg_throughput_mbps",
        "jain_throughput_fairness",
    ]
    d = agg[agg["kpi"].isin(core)].copy()
    d["scenario_pretty"] = d["scenario_id"].map(pretty_scenario)
    d["kpi_pretty"] = d["kpi"].replace(
        {
            "FeMBB.avg_throughput_mbps": "FeMBB throughput (Mbps)",
            "ERLLC.p99_latency_ms": "ERLLC P99 latency (ms)",
            "LDHMC.avg_throughput_mbps": "LDHMC throughput (Mbps)",
            "jain_throughput_fairness": "Jain Fairness (all UEs)",
        }
    )
    fig, axes = plt.subplots(2, 2, figsize=(13, 8))
    axes = axes.flatten()
    for i, k in enumerate(d["kpi_pretty"].unique()):
        ax = axes[i]
        sub = d[d["kpi_pretty"] == k].sort_values(["scenario_id", "controller"])
        sns.barplot(
            data=sub,
            x="scenario_pretty",
            y="mean",
            hue="controller",
            palette=CTRL_PALETTE,
            hue_order=CTRL_ORDER,
            order=[pretty_scenario(s) for s in SCENARIO_ORDER],
            ax=ax,
        )
        for patch, (_, row) in zip(ax.patches, sub.iterrows()):
            x = patch.get_x() + patch.get_width() / 2
            y = patch.get_height()
            lo = row["ci95_low"]
            hi = row["ci95_high"]
            ax.errorbar(x, y, yerr=[[max(0, y - lo)], [max(0, hi - y)]], fmt="none", c="black", lw=1)
        ax.set_title(k)
        ax.set_xlabel("")
        ax.grid(axis="y", alpha=0.25)
        if i != 0:
            ax.legend().remove()
    axes[0].legend(title="", loc="upper right", fontsize=8 if PAPER_COMPACT else 10)
    save_fig(out / "fig_ci_bars_core_kpis", formats)


def _sla_heatmap(
    long_df: pd.DataFrame, kpi: str, title: str, out_stem: Path, formats: list[str]
) -> None:
    d = long_df.groupby(["scenario_id", "traffic_type", "controller"], as_index=False)[kpi].mean().copy()
    d["row"] = d["scenario_id"].map(pretty_scenario) + " | " + d["traffic_type"]
    rows = [pretty_scenario(s) + " | " + c for s in SCENARIO_ORDER for c in CLASS_ORDER]
    p = d.pivot(index="row", columns="controller", values=kpi).reindex(rows)
    figsize = (3.35, 4.6) if PAPER_COMPACT else (7, 9)
    annot_fs = 7 if PAPER_COMPACT else 9
    plt.figure(figsize=figsize)
    sns.heatmap(
        p,
        annot=True,
        fmt=".3f",
        cmap="mako_r",
        annot_kws={"size": annot_fs},
        cbar_kws={"shrink": 0.85},
    )
    plt.xlabel("")
    plt.ylabel("")
    save_fig(out_stem, formats)


def plot_sla_heatmaps(long_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    _sla_heatmap(
        long_df,
        "sla_thr_violation_rate",
        "SLA Throughput Violation Rate (lower is better)",
        out / "fig_sla_heatmap_thr",
        formats,
    )
    _sla_heatmap(
        long_df,
        "sla_lat_violation_rate",
        "SLA Latency Violation Rate (lower is better)",
        out / "fig_sla_heatmap_lat",
        formats,
    )


def plot_alloc(long_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    d = long_df.groupby(["scenario_id", "controller", "traffic_type"], as_index=False)["alloc_frac_end"].mean()
    figsize = (7.6, 2.65) if PAPER_COMPACT else (15, 4.2)
    fig, axes = plt.subplots(1, 3, figsize=figsize, sharey=True)
    tick_fs = 7 if PAPER_COMPACT else 10
    ylab_fs = 9 if PAPER_COMPACT else 11
    for i, s in enumerate(SCENARIO_ORDER):
        ax = axes[i]
        sub = d[d["scenario_id"] == s]
        sns.barplot(
            data=sub,
            x="traffic_type",
            y="alloc_frac_end",
            hue="controller",
            palette=CTRL_PALETTE,
            hue_order=CTRL_ORDER,
            order=CLASS_ORDER,
            ax=ax,
        )
        ax.set_title(pretty_scenario(s), fontsize=9 if PAPER_COMPACT else 11, pad=6)
        ax.set_xlabel("")
        ax.set_ylabel(r"Allocation fraction $\alpha_c$" if i == 0 else "", fontsize=ylab_fs)
        apply_bar_hatches(ax, n_series=len(CTRL_ORDER))
        for label in ax.get_xticklabels():
            label.set_rotation(45)
            label.set_ha("right")
            label.set_rotation_mode("anchor")
            label.set_fontsize(tick_fs)
        ax.tick_params(axis="x", pad=3)
        ax.tick_params(axis="y", labelsize=tick_fs)
        ax.grid(axis="y", alpha=0.25)
        if i != 0:
            ax.legend().remove()
    axes[0].legend(
        title="",
        loc="upper left",
        bbox_to_anchor=(0.0, 1.0),
        fontsize=7 if PAPER_COMPACT else 10,
        framealpha=0.9,
    )
    fig.subplots_adjust(bottom=0.30 if PAPER_COMPACT else 0.18, wspace=0.16)
    save_fig(out / "fig_alloc_frac_end", formats)


def plot_frontier(long_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    d = (
        long_df[long_df["traffic_type"] == "ERLLC"]
        .groupby(["scenario_id", "controller"], as_index=False)
        .agg(
            jain=("jain_throughput_fairness", "mean"),
            erllc_thr_viol=("sla_thr_violation_rate", "mean"),
        )
    )
    d["scenario_pretty"] = d["scenario_id"].map(pretty_scenario)
    plt.figure(figsize=(7.5, 5))
    sns.scatterplot(
        data=d,
        x="jain",
        y="erllc_thr_viol",
        hue="controller",
        style="scenario_pretty",
        palette=CTRL_PALETTE,
        hue_order=CTRL_ORDER,
        s=130,
    )
    for _, r in d.iterrows():
        plt.text(r["jain"] + 0.001, r["erllc_thr_viol"] + 0.001, r["scenario_pretty"], fontsize=8)
    plt.xlabel("Jain Throughput Fairness (higher better)")
    plt.ylabel("ERLLC SLA Throughput Violation Rate (lower better)")
    plt.title("Fairness vs ERLLC SLA Trade-off Frontier")
    plt.grid(alpha=0.3)
    save_fig(out / "fig_fairness_frontier", formats)


def plot_seed_distributions(long_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    keep = long_df["traffic_type"].isin(["FeMBB", "ERLLC", "LDHMC"])
    d = long_df[keep].copy()
    d["scenario_pretty"] = d["scenario_id"].map(pretty_scenario)
    figsize = (7.0, 2.15) if PAPER_COMPACT else (16, 4.5)
    fig, axes = plt.subplots(1, 3, figsize=figsize)
    panels = [
        ("(a)", "FeMBB", "avg_throughput_mbps", "Throughput (Mbps)"),
        ("(b)", "ERLLC", "p99_latency_ms", "P99 latency (ms)"),
        ("(c)", "LDHMC", "post_warmup_avg_power_w_per_active_ue", "Power (W)"),
    ]
    for ax, panel, cls, metric, ylab in zip(axes, *zip(*panels)):
        sns.boxplot(
            data=d[d["traffic_type"] == cls],
            x="scenario_pretty",
            y=metric,
            hue="controller",
            palette=CTRL_PALETTE,
            hue_order=CTRL_ORDER,
            ax=ax,
            linewidth=0.8 if PAPER_COMPACT else 1.0,
            fliersize=2 if PAPER_COMPACT else 3,
        )
        ax.set_ylabel(ylab, fontsize=9 if PAPER_COMPACT else 11)
        ax.set_xlabel("")
        add_panel_label(ax, panel)
        ax.tick_params(labelsize=8 if PAPER_COMPACT else 10)
        ax.grid(axis="y", alpha=0.25)
    for ax in axes:
        if ax.legend_ is not None:
            ax.legend_.remove()
    axes[0].legend(
        handles=controller_legend_handles(),
        title="",
        loc="upper right",
        fontsize=7 if PAPER_COMPACT else 10,
        frameon=False,
    )
    save_fig(out / "fig_seed_distributions", formats)


def _kpi_with_baseline(cmp_df: pd.DataFrame, kpi: str) -> pd.DataFrame:
    """Return a tidy Baseline/CCF/FCF frame for one KPI from the
    vs-baseline comparison file."""
    d = cmp_df[cmp_df["kpi"] == kpi]
    rows = []
    for scen in SCENARIO_ORDER:
        sub = d[d["scenario_id"] == scen]
        if sub.empty:
            continue
        rows.append({"scenario_id": scen, "controller": "Baseline",
                     "value": float(sub["baseline_mean"].iloc[0])})
        for _, r in sub.iterrows():
            rows.append({"scenario_id": scen, "controller": r["controller"],
                         "value": float(r["mean"])})
    return pd.DataFrame(rows)


def _draw_ldhmc_panel(
    ax,
    df: pd.DataFrame,
    panel: str,
    ylab: str,
) -> None:
    """Grouped bars with explicit per-controller colour/hatch (no seaborn)."""
    n_scen = len(SCENARIO_ORDER)
    x = np.arange(n_scen, dtype=float)
    bar_w = 0.22
    offsets = np.linspace(
        -(len(CTRL_ORDER) - 1) * bar_w / 2.0,
        (len(CTRL_ORDER) - 1) * bar_w / 2.0,
        len(CTRL_ORDER),
    )
    scen_labels = [pretty_scenario(s) for s in SCENARIO_ORDER]
    for off, ctrl in zip(offsets, CTRL_ORDER):
        vals = [
            float(
                df.loc[
                    (df["scenario_id"] == scen) & (df["controller"] == ctrl),
                    "value",
                ].iloc[0]
            )
            for scen in SCENARIO_ORDER
        ]
        ax.bar(
            x + off,
            vals,
            width=bar_w,
            color=CTRL_COLORS[ctrl],
            hatch=CTRL_HATCH[ctrl],
            edgecolor="black",
            linewidth=0.6,
            align="center",
            zorder=3,
        )
    ymax = float(df["value"].max())
    ax.set_ylim(0.0, ymax * 1.12)
    ax.set_xticks(x)
    ax.set_xticklabels(scen_labels)
    ax.set_xlabel("")
    ax.set_ylabel(ylab, fontsize=9 if PAPER_COMPACT else 11)
    add_panel_label(ax, panel)
    ax.tick_params(labelsize=8 if PAPER_COMPACT else 10)
    ax.grid(axis="y", alpha=0.25)


def plot_ldhmc_split(cmp_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    lat = _kpi_with_baseline(cmp_df, "LDHMC.avg_latency_ms")
    pwr = _kpi_with_baseline(cmp_df, "LDHMC.post_warmup_avg_power_w_per_active_ue")
    figsize = (7.2, 2.75) if PAPER_COMPACT else (12, 4.5)
    fig, axes = plt.subplots(1, 2, figsize=figsize)
    _draw_ldhmc_panel(axes[0], lat, "(a)", "Mean latency (ms)")
    _draw_ldhmc_panel(axes[1], pwr, "(b)", "Per-UE power (W)")
    fig.legend(
        handles=controller_legend_handles(),
        loc="upper center",
        bbox_to_anchor=(0.5, 1.02),
        ncol=3,
        frameon=False,
        fontsize=7 if PAPER_COMPACT else 9,
    )
    fig.subplots_adjust(top=0.82, wspace=0.22)
    out.parent.mkdir(parents=True, exist_ok=True)
    for fmt in formats:
        fig.savefig(
            out / f"fig_ldhmc_split.{fmt}",
            dpi=300,
            bbox_inches="tight",
            facecolor="white",
        )
    plt.close(fig)


def plot_gain_heatmap(cmp_df: pd.DataFrame, out: Path, formats: list[str]) -> None:
    label_map = {f"{c}.avg_throughput_mbps": f"{c} Thr" for c in CLASS_ORDER}
    label_map["jain_throughput_fairness"] = "Jain"
    wanted = list(label_map.keys())
    d = cmp_df[cmp_df["kpi"].isin(wanted)].copy()
    d["row"] = d["kpi"].map(label_map)
    d["col"] = d["controller"] + "|" + d["scenario_id"].map(pretty_scenario)
    col_order = [
        f"{ctrl}|{pretty_scenario(s)}"
        for ctrl in ["CCF", "FCF"]
        for s in SCENARIO_ORDER
    ]
    row_order = [label_map[k] for k in wanted]
    p = d.pivot(index="row", columns="col", values="delta_rel_pct").reindex(
        index=row_order, columns=col_order
    )
    figsize = (3.55, 3.65) if PAPER_COMPACT else (9, 5)
    annot_fs = 7 if PAPER_COMPACT else 9
    tick_fs = 8 if PAPER_COMPACT else 10
    group_fs = 9 if PAPER_COMPACT else 11
    fig, ax = plt.subplots(figsize=figsize)
    sns.heatmap(
        p,
        annot=True,
        fmt=".0f",
        cmap="RdYlGn",
        center=0,
        linewidths=0.5,
        linecolor="white",
        annot_kws={"size": annot_fs},
        cbar_kws={"shrink": 0.85},
        ax=ax,
    )
    if len(fig.axes) > 1:
        cbar_ax = fig.axes[-1]
        cbar_ax.set_ylabel("Gain vs baseline (%)", fontsize=tick_fs)
        cbar_ax.tick_params(labelsize=tick_fs)
    n_scen = len(SCENARIO_ORDER)
    scen_labels = [pretty_scenario(s) for s in SCENARIO_ORDER]
    ax.set_xticks([i + 0.5 for i in range(len(col_order))])
    ax.set_xticklabels(
        scen_labels + scen_labels,
        rotation=0,
        ha="center",
        fontsize=tick_fs,
    )
    ax.tick_params(axis="x", pad=6)
    trans = mtransforms.blended_transform_factory(ax.transData, ax.transAxes)
    ax.text(
        (n_scen - 1) / 2.0,
        1.06,
        "CCF",
        transform=trans,
        ha="center",
        va="bottom",
        fontsize=group_fs,
        fontweight="bold",
    )
    ax.text(
        n_scen + (n_scen - 1) / 2.0,
        1.06,
        "FCF",
        transform=trans,
        ha="center",
        va="bottom",
        fontsize=group_fs,
        fontweight="bold",
    )
    ax.axvline(n_scen, color="white", linewidth=2.5, clip_on=False)
    ax.set_xlabel("")
    ax.set_ylabel("")
    fig.subplots_adjust(top=0.90 if PAPER_COMPACT else 0.92)
    save_fig(out / "fig_gain_heatmap", formats)


def main() -> int:
    parser = argparse.ArgumentParser(description="Create publication figures from campaign CSVs")
    parser.add_argument("--campaign-root", required=True, help="Path to campaign root")
    parser.add_argument(
        "--figures-dir",
        default="",
        help="Output directory for figures (default: <campaign-root>/figures)",
    )
    parser.add_argument(
        "--paper-ready",
        action="store_true",
        help="Apply publication-focused styling (larger fonts, serif text, thicker lines).",
    )
    parser.add_argument(
        "--formats",
        default="png",
        help="Comma-separated output formats, e.g. 'png,pdf' (default: png).",
    )
    args = parser.parse_args()

    root = Path(args.campaign_root).resolve()
    out = Path(args.figures_dir).resolve() if args.figures_dir else (root / "figures")
    out.mkdir(parents=True, exist_ok=True)

    agg_path = root / "aggregate_summary.csv"
    long_path = root / "all_runs_summary_long.csv"
    cmp_path = root / "aggregate_comparison_vs_baseline.csv"
    if not agg_path.exists():
        raise FileNotFoundError(f"Missing {agg_path}")
    if not long_path.exists():
        raise FileNotFoundError(f"Missing {long_path}. Run merge_run_summaries.py first.")
    if not cmp_path.exists():
        raise FileNotFoundError(
            f"Missing {cmp_path}. Run aggregate_campaign.py first."
        )

    agg = pd.read_csv(agg_path)
    long_df = pd.read_csv(long_path)
    cmp = pd.read_csv(cmp_path)
    ensure_columns(
        cmp,
        ["scenario_id", "controller", "kpi", "mean", "baseline_mean", "delta_rel_pct"],
    )
    ensure_columns(agg, ["scenario_id", "controller", "kpi", "mean", "ci95_low", "ci95_high"])
    ensure_columns(
        long_df,
        [
            "scenario_id",
            "controller",
            "traffic_type",
            "avg_throughput_mbps",
            "p99_latency_ms",
            "post_warmup_avg_power_w_per_active_ue",
            "sla_thr_violation_rate",
            "sla_lat_violation_rate",
            "jain_throughput_fairness",
            "alloc_frac_end",
        ],
    )

    formats = [x.strip().lower() for x in args.formats.split(",") if x.strip()]
    if not formats:
        raise ValueError("No valid --formats given.")
    global PAPER_COMPACT
    PAPER_COMPACT = bool(args.paper_ready)
    sns.set_theme(style="whitegrid", context="paper")
    apply_ieee_rc(compact=PAPER_COMPACT)

    plot_ci_bars(agg, out, formats)
    plot_sla_heatmaps(long_df, out, formats)
    plot_alloc(long_df, out, formats)
    plot_frontier(long_df, out, formats)
    plot_seed_distributions(long_df, out, formats)
    plot_ldhmc_split(cmp, out, formats)
    plot_gain_heatmap(cmp, out, formats)

    print(f"Figures written to: {out}")
    for p in sorted(out.glob("fig_*")):
        if p.suffix.lower().lstrip(".") in formats:
            print(f"  - {p.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
