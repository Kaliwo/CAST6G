#!/usr/bin/env python3
"""
Plot overlapping triangular membership functions from Table tab:mf.

    python3 plot_membership_functions.py --figures-dir <dir> --formats png,pdf
"""

from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

from ieee_figure_style import MF_COLORS, MF_LINE_STYLES, add_panel_label, apply_ieee_rc

# Exact parameters from Table tab:mf (Journal_paper_final.tex).
MF_GROUPS = [
    {
        "panel": "(a)",
        "labels": [
            {"name": "POOR", "a": 0.00, "b": 0.000, "c": 0.55, "centroid": 0.183},
            {"name": "FAIR", "a": 0.45, "b": 0.680, "c": 0.82, "centroid": 0.650},
            {"name": "GOOD", "a": 0.78, "b": 0.920, "c": 1.00, "centroid": 0.900},
        ],
        "boundaries": [0.417, 0.775],
    },
    {
        "panel": "(b)",
        "labels": [
            {"name": "LOW", "a": 0.00, "b": 0.000, "c": 0.40, "centroid": 0.133},
            {"name": "MED", "a": 0.20, "b": 0.450, "c": 0.70, "centroid": 0.450},
            {"name": "HIGH", "a": 0.50, "b": 1.000, "c": 1.00, "centroid": 0.833},
        ],
        "boundaries": [0.292, 0.642],
    },
]


def mu_tri(x: np.ndarray, a: float, b: float, c: float) -> np.ndarray:
    """Triangular MF from Eq. (eq:tri) in the paper."""
    y = np.zeros_like(x, dtype=float)
    left = (a < x) & (x <= b)
    right = (b < x) & (x < c)
    if b > a:
        y[left] = (x[left] - a) / (b - a)
    if c > b:
        y[right] = (c - x[right]) / (c - b)
    return np.clip(y, 0.0, 1.0)


def plot_group(ax, group: dict) -> None:
    x = np.linspace(0.0, 1.0, 1000)
    for idx, spec in enumerate(group["labels"]):
        color = MF_COLORS[idx % len(MF_COLORS)]
        ls = MF_LINE_STYLES[idx % len(MF_LINE_STYLES)]
        y = mu_tri(x, spec["a"], spec["b"], spec["c"])
        ax.plot(x, y, color=color, ls=ls, lw=1.6, label=spec["name"])
        centroid = spec["centroid"]
        mu_c = mu_tri(np.array([centroid]), spec["a"], spec["b"], spec["c"])[0]
        ax.plot(centroid, mu_c, "o", color=color, ms=4.5, zorder=5)

    for theta in group["boundaries"]:
        ax.axvline(theta, color="#666666", ls=":", lw=1.0, alpha=0.9)

    ax.set_xlim(0.0, 1.0)
    ax.set_ylim(-0.02, 1.05)
    ax.set_xlabel("Normalised input")
    ax.set_ylabel("Membership degree")
    add_panel_label(ax, group["panel"])
    ax.grid(alpha=0.2)
    ax.legend(loc="upper right", framealpha=0.92)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--figures-dir", required=True)
    ap.add_argument("--formats", default="png")
    args = ap.parse_args()
    out = Path(args.figures_dir).resolve()
    out.mkdir(parents=True, exist_ok=True)
    formats = [f.strip().lower() for f in args.formats.split(",") if f.strip()]

    apply_ieee_rc(compact=True)

    fig, axes = plt.subplots(1, 2, figsize=(7.0, 3.0), sharey=True)
    for ax, group in zip(axes, MF_GROUPS):
        plot_group(ax, group)

    fig.tight_layout()

    stem = "fig_membership_functions"
    for fmt in formats:
        fig.savefig(out / f"{stem}.{fmt}", dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"Wrote {stem} to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
