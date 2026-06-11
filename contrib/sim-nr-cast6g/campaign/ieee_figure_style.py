"""IEEE Access figure styling helpers.

Guidelines applied:
- Serif type (Times-compatible) to match the manuscript
- Minimum 8 pt text at final single-column width
- No in-figure titles that duplicate LaTeX captions
- Subplot labels (a), (b), ... in the upper-left corner
- SI units on axis labels (Mbps, ms, W)
- Grayscale-safe distinction via linestyle/hatch in addition to colour
"""

from __future__ import annotations

import matplotlib.pyplot as plt
from matplotlib.patches import Patch, Rectangle

CTRL_ORDER = ["Baseline", "CCF", "FCF"]

# Colour for online viewing; paired with hatch/linestyle for print.
CTRL_COLORS = {
    "Baseline": "#1f1f1f",
    "CCF": "#d95f02",
    "FCF": "#1b9e77",
}

CTRL_HATCH = {
    "Baseline": "",
    "CCF": "///",
    "FCF": "\\\\",
}

CTRL_LINESTYLE = {
    "Baseline": "-",
    "CCF": "--",
    "FCF": "-.",
}

MF_LINE_STYLES = ["-", "--", "-."]
MF_COLORS = ["#1f1f1f", "#d95f02", "#1b9e77"]


def apply_ieee_rc(compact: bool = False) -> None:
    """Set matplotlib rcParams for IEEE Access figures."""
    base = 8 if compact else 9
    plt.rcParams.update(
        {
            "font.family": "serif",
            "font.serif": [
                "Times New Roman",
                "Nimbus Roman",
                "DejaVu Serif",
                "Times",
            ],
            "font.size": base,
            "axes.labelsize": base,
            "axes.titlesize": base,
            "xtick.labelsize": base,
            "ytick.labelsize": base,
            "legend.fontsize": base,
            "axes.linewidth": 0.8,
            "lines.linewidth": 1.5,
            "grid.linewidth": 0.5,
            "grid.alpha": 0.25,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
            "savefig.dpi": 300,
            "hatch.linewidth": 0.8,
        }
    )


def add_panel_label(ax, label: str) -> None:
    """IEEE-style subplot tag, e.g. (a), (b)."""
    ax.text(
        0.03,
        0.97,
        label,
        transform=ax.transAxes,
        ha="left",
        va="top",
        fontsize=9,
        fontweight="bold",
    )


def controller_legend_handles() -> list[Patch]:
    """Legend swatches that match apply_bar_hatches styling."""
    return [
        Patch(
            facecolor=CTRL_COLORS[ctrl],
            hatch=CTRL_HATCH[ctrl],
            edgecolor="black",
            linewidth=0.6,
            label=ctrl,
        )
        for ctrl in CTRL_ORDER
    ]


def apply_bar_hatches(ax, n_series: int = 3) -> None:
    """Add hatch patterns so bar groups remain distinct in grayscale.

    Seaborn barplot lists Rectangle patches hue-major: all x categories for
    hue 0, then hue 1, and so on. Zero-height legend proxies are skipped.
    """
    patches = [
        p
        for p in ax.patches
        if isinstance(p, Rectangle) and p.get_height() > 1e-9
    ]
    if not patches or n_series < 1:
        return
    if len(patches) % n_series != 0:
        return

    n_x = len(patches) // n_series
    for hue_idx, ctrl in enumerate(CTRL_ORDER[:n_series]):
        for x_idx in range(n_x):
            patch = patches[hue_idx * n_x + x_idx]
            patch.set_facecolor(CTRL_COLORS[ctrl])
            patch.set_hatch(CTRL_HATCH[ctrl])
            patch.set_edgecolor("black")
            patch.set_linewidth(0.6)
