#!/usr/bin/env python3
"""
Conceptual schematic: why crisp switching wins at discrete regime
boundaries and fuzzy interpolation wins on continuous gradients.

    python3 plot_concept_schematic.py --figures-dir <dir> --formats png,pdf
"""

from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

from ieee_figure_style import add_panel_label, apply_ieee_rc

LOW, HIGH = 0.008, 0.015
BOUNDARY = 0.5


def _sigmoid_blend(x: np.ndarray, k: float = 11.0) -> np.ndarray:
    return LOW + (HIGH - LOW) / (1.0 + np.exp(-(x - BOUNDARY) * k))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--figures-dir", required=True)
    ap.add_argument("--formats", default="png")
    args = ap.parse_args()
    out = Path(args.figures_dir).resolve()
    out.mkdir(parents=True, exist_ok=True)
    formats = [f.strip().lower() for f in args.formats.split(",") if f.strip()]

    apply_ieee_rc(compact=True)

    x = np.linspace(0.0, 1.0, 600)
    ccf = np.where(x < BOUNDARY, LOW, HIGH)
    fcf = _sigmoid_blend(x)
    truth_cont = LOW + (HIGH - LOW) * x
    truth_disc = np.where(x < BOUNDARY, LOW, HIGH)

    fig, axes = plt.subplots(1, 2, figsize=(7.0, 2.4), sharey=True)
    orange, green, ink = "#d95f02", "#1b9e77", "#1f1f1f"

    ax = axes[0]
    ax.fill_between(x, ccf, truth_cont, color=orange, alpha=0.15, label="CCF mismatch")
    ax.plot(x, truth_cont, color=ink, ls=":", lw=1.4, label="Ideal response")
    ax.plot(x, fcf, color=green, ls="-.", lw=1.6, label="FCF (smooth blend)")
    ax.plot(x, ccf, color=orange, ls="--", lw=1.6, label="CCF (crisp step)")
    ax.set_xlabel("Normalised secondary state $x_{2,c}$")
    ax.set_ylabel("Allocation adjustment $\\Delta\\alpha_c$")
    ax.axvline(BOUNDARY, color="grey", ls=":", lw=0.9)
    add_panel_label(ax, "(a)")
    ax.legend(loc="upper left", framealpha=0.92)
    ax.grid(alpha=0.2)

    ax = axes[1]
    ax.fill_between(x, fcf, truth_disc, color=green, alpha=0.15, label="FCF mismatch")
    ax.plot(x, truth_disc, color=ink, ls=":", lw=1.4, label="Ideal response")
    ax.plot(x, ccf, color=orange, ls="--", lw=1.6, label="CCF (crisp step)")
    ax.plot(x, fcf, color=green, ls="-.", lw=1.6, label="FCF (smooth blend)")
    ax.set_xlabel("Normalised secondary state $x_{2,c}$")
    add_panel_label(ax, "(b)")
    ax.axvline(BOUNDARY, color="grey", ls=":", lw=0.9)
    ax.legend(loc="upper left", framealpha=0.92)
    ax.grid(alpha=0.2)

    fig.tight_layout()
    for fmt in formats:
        fig.savefig(out / f"fig_concept_schematic.{fmt}", dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"Wrote fig_concept_schematic.{{{','.join(formats)}}} to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
