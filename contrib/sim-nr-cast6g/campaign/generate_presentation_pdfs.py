#!/usr/bin/env python3
"""
Generate presentation-ready PDF tables and diagrams from ccf_fcf_rule_table.csv.
"""

from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
from matplotlib.backends.backend_pdf import PdfPages
import pandas as pd

# Paper-ready styling
plt.rcParams.update(
    {
        "font.family": "serif",
        "font.size": 10,
        "axes.titlesize": 12,
        "axes.labelsize": 10,
        "pdf.fonttype": 42,
        "ps.fonttype": 42,
    }
)

CLASS_ORDER = ["ERLLC", "LDHMC", "FeMBB", "umMTC", "ELPC"]
CLASS_META = {
    "ERLLC": ("5", "SINR", "−4.2 … +14.2 dB", "E1–E5", 5),
    "LDHMC": ("4", "Speed", "292 … 642 km/h", "L1–L4", 4),
    "FeMBB": ("3", "SINR", "−4.2 … +14.2 dB", "F1–F4", 4),
    "umMTC": ("2", "Load", "30% … 66% cap.", "M1–M4", 4),
    "ELPC": ("1", "Energy", "34% … 73% chg.", "P1–P5", 5),
}


def draw_architecture_diagram(ax) -> None:
    ax.set_xlim(0, 10)
    ax.set_ylim(0, 10)
    ax.axis("off")
    ax.set_title("Edge cybertwin control loop (CCF / FCF)", fontsize=13, fontweight="bold", pad=12)

    boxes = [
        (1.0, 7.5, 8.0, 1.2, "6G edge slices: FeMBB | ERLLC | LDHMC | umMTC | ELPC", "#E8EEF7"),
        (1.0, 5.8, 3.6, 1.4, "Telemetry\n• satisfaction\n• context x₂", "#FFF4E6"),
        (5.4, 5.8, 3.6, 1.4, "Rule base\n22 rules (shared)", "#E8F5E9"),
        (1.0, 3.5, 3.6, 1.6, "CCF\nCrisp labels\nFirst-match rule\nΔalloc, ΔMCS", "#D6EAF8"),
        (5.4, 3.5, 3.6, 1.6, "FCF\nFuzzy memberships\nWeighted TS\np₀+p₁·sat+p₂·x₂", "#FADBD8"),
        (1.0, 1.2, 8.0, 1.2, "Scheduler: slice alloc_frac + MCS_floor (periodic ~200 ms)", "#F4F6F6"),
    ]
    for x, y, w, h, text, color in boxes:
        rect = mpatches.FancyBboxPatch(
            (x, y), w, h, boxstyle="round,pad=0.02,rounding_size=0.15", linewidth=1.2, edgecolor="#333", facecolor=color
        )
        ax.add_patch(rect)
        ax.text(x + w / 2, y + h / 2, text, ha="center", va="center", fontsize=9, wrap=True)

    # Arrows
    arrow_kw = dict(arrowstyle="->", color="#333", lw=1.5, mutation_scale=12)
    ax.annotate("", xy=(5, 7.2), xytext=(5, 7.5), arrowprops=arrow_kw)
    ax.annotate("", xy=(2.8, 5.8), xytext=(4.5, 7.2), arrowprops=arrow_kw)
    ax.annotate("", xy=(7.2, 5.8), xytext=(5.5, 7.2), arrowprops=arrow_kw)
    ax.annotate("", xy=(2.8, 5.1), xytext=(2.8, 5.8), arrowprops=arrow_kw)
    ax.annotate("", xy=(7.2, 5.1), xytext=(7.2, 5.8), arrowprops=arrow_kw)
    ax.annotate("", xy=(2.8, 2.8), xytext=(2.8, 3.5), arrowprops=arrow_kw)
    ax.annotate("", xy=(7.2, 2.8), xytext=(7.2, 3.5), arrowprops=arrow_kw)
    ax.annotate("", xy=(5, 2.4), xytext=(2.8, 2.8), arrowprops=arrow_kw)
    ax.annotate("", xy=(5, 2.4), xytext=(7.2, 2.8), arrowprops=arrow_kw)


def page_slide1_classes(df: pd.DataFrame, fig) -> None:
    gs = fig.add_gridspec(2, 1, height_ratios=[1.1, 1.0], hspace=0.35)
    ax_diag = fig.add_subplot(gs[0])
    draw_architecture_diagram(ax_diag)

    ax_tbl = fig.add_subplot(gs[1])
    ax_tbl.axis("off")
    ax_tbl.set_title("Five traffic classes — context and rule inventory", fontsize=12, fontweight="bold", pad=8)

    rows = []
    for cls in CLASS_ORDER:
        pri, x2, phys, rules, n = CLASS_META[cls]
        rows.append([cls, pri, x2, phys, rules, str(n)])

    col_labels = ["Class", "Priority", "x₂ type", "Physical context (CCF)", "Rule IDs", "# rules"]
    table = ax_tbl.table(
        cellText=rows,
        colLabels=col_labels,
        loc="center",
        cellLoc="center",
        colWidths=[0.12, 0.1, 0.1, 0.28, 0.12, 0.08],
    )
    table.auto_set_font_size(False)
    table.set_fontsize(9)
    table.scale(1, 1.8)
    for (r, c), cell in table.get_celld().items():
        if r == 0:
            cell.set_facecolor("#2C3E50")
            cell.set_text_props(color="white", fontweight="bold")
        elif r % 2 == 0:
            cell.set_facecolor("#F8F9F9")
        cell.set_edgecolor("#BDC3C7")

    fig.text(
        0.5,
        0.02,
        "Standards traceability: ITU-R M.2160 / 3GPP (per-rule basis in full rule table).",
        ha="center",
        fontsize=8,
        style="italic",
    )


def page_slide2_ccf_fcf(df: pd.DataFrame, fig) -> None:
    fig.suptitle("CCF vs FCF: crisp–fuzzy mirror (same rule IDs)", fontsize=14, fontweight="bold", y=0.98)

    gs = fig.add_gridspec(2, 2, height_ratios=[0.55, 1.0], hspace=0.4, wspace=0.25)

    # CCF column text
    ax_ccf = fig.add_subplot(gs[0, 0])
    ax_ccf.axis("off")
    ccf_text = (
        "CCF (Crisp Cybertwin Framework)\n\n"
        "1. Map satisfaction + x₂ to crisp labels\n"
        "   (e.g. POOR + HIGH SINR).\n"
        "2. First matching rule per slice fires.\n"
        "3. Fixed actions: alloc_delta, mcs_delta\n"
        "   (e.g. +0.015, −1, HOLD).\n\n"
        "Interpretable, discrete control."
    )
    ax_ccf.text(0.05, 0.95, ccf_text, va="top", fontsize=10, family="monospace", transform=ax_ccf.transAxes)
    ax_ccf.add_patch(mpatches.Rectangle((0, 0), 1, 1, transform=ax_ccf.transAxes, fill=False, edgecolor="#2980B9", lw=2))

    ax_fcf = fig.add_subplot(gs[0, 1])
    ax_fcf.axis("off")
    fcf_text = (
        "FCF (Fuzzy Cybertwin Framework)\n\n"
        "1. Same rule IDs (E1…P5); fuzzy memberships.\n"
        "2. Weight w = μ_sat × μ_x₂ per rule.\n"
        "3. Takagi–Sugeno consequents:\n"
        "   Δ = p₀ + p₁·sat + p₂·x₂\n"
        "   (alloc and MCS tables).\n\n"
        "Smooth multi-rule blending;\n"
        "calib_pass_mirror_guarantee = TRUE (all 22)."
    )
    ax_fcf.text(0.05, 0.95, fcf_text, va="top", fontsize=10, family="monospace", transform=ax_fcf.transAxes)
    ax_fcf.add_patch(mpatches.Rectangle((0, 0), 1, 1, transform=ax_fcf.transAxes, fill=False, edgecolor="#C0392B", lw=2))

    # Mirror summary table
    ax_sum = fig.add_subplot(gs[1, :])
    ax_sum.axis("off")
    examples = [
        ("ERLLC", "E2: POOR+LOW SINR", "+0.015 / MCS↓", "TS blend E1–E5"),
        ("LDHMC", "L1: POOR+HIGH speed", "+0.015 / MCS↓", "TS blend L1–L4"),
        ("FeMBB", "F2: POOR+LOW SINR", "HOLD / MCS↓", "No alloc on bad SINR"),
        ("umMTC", "M1: POOR+OVERLOAD", "−0.008 / MCS↓", "Protect under density"),
        ("ELPC", "P1: POOR+CRITICAL", "HOLD / MCS↓", "No RBs if buffer empty"),
    ]
    table = ax_sum.table(
        cellText=[[e[0], e[1], e[2], e[3]] for e in examples],
        colLabels=["Class", "Example rule (shared antecedent)", "CCF action", "FCF role"],
        loc="center",
        cellLoc="center",
        colWidths=[0.12, 0.32, 0.22, 0.28],
    )
    table.auto_set_font_size(False)
    table.set_fontsize(9)
    table.scale(1, 1.6)
    for (r, c), cell in table.get_celld().items():
        if r == 0:
            cell.set_facecolor("#2C3E50")
            cell.set_text_props(color="white", fontweight="bold")
        elif r % 2 == 0:
            cell.set_facecolor("#F8F9F9")
        cell.set_edgecolor("#BDC3C7")
    ax_sum.set_title("Per-class mirror snapshot", fontsize=11, fontweight="bold", pad=20)


def page_full_rules_compact(df: pd.DataFrame, fig) -> None:
    """Compact 22-rule table (landscape-friendly split if needed)."""
    ax = fig.add_axes([0.02, 0.02, 0.96, 0.96])
    ax.axis("off")
    ax.set_title("Full rule inventory (CCF + FCF coefficients)", fontsize=12, fontweight="bold", pad=10)

    cols = [
        "rule_id",
        "traffic_class",
        "sat_label",
        "x2_label",
        "alloc_delta",
        "mcs_delta",
        "fcf_p0",
        "fcf_p1",
        "fcf_p2",
    ]
    sub = df[cols].copy()
    sub["x2_label"] = sub["x2_label"].fillna("ANY")
    sub["alloc_delta"] = sub["alloc_delta"].map(lambda x: f"{x:+.3f}" if pd.notna(x) else "0")
    sub["mcs_delta"] = sub["mcs_delta"].astype(int)
    for c in ["fcf_p0", "fcf_p1", "fcf_p2"]:
        sub[c] = sub[c].map(lambda x: f"{x:.4f}" if pd.notna(x) and x != 0 else "0")

    table = ax.table(
        cellText=sub.values.tolist(),
        colLabels=[c.replace("_", " ") for c in cols],
        loc="upper center",
        cellLoc="center",
        colWidths=[0.07, 0.1, 0.08, 0.08, 0.09, 0.07, 0.09, 0.09, 0.09],
    )
    table.auto_set_font_size(False)
    table.set_fontsize(7)
    table.scale(1, 1.35)
    for (r, c), cell in table.get_celld().items():
        if r == 0:
            cell.set_facecolor("#2C3E50")
            cell.set_text_props(color="white", fontweight="bold", fontsize=7)
        elif r > 0 and r % 2 == 0:
            cell.set_facecolor("#F8F9F9")
        cell.set_edgecolor("#BDC3C7")


def page_erllc_grid(df: pd.DataFrame, fig) -> None:
    """ERLLC rule grid: sat × SINR for CCF actions."""
    ax = fig.add_axes([0.08, 0.1, 0.84, 0.75])
    er = df[df["traffic_class"] == "ERLLC"].copy()
    sat_order = ["POOR", "FAIR", "GOOD"]
    x2_order = ["LOW", "MED", "HIGH"]
    grid = [["" for _ in x2_order] for _ in sat_order]
    for _, row in er.iterrows():
        sl = row["sat_label"]
        xl = row["x2_label"] if pd.notna(row["x2_label"]) else ""
        if xl not in x2_order:
            continue
        si = sat_order.index(sl)
        xi = x2_order.index(xl)
        grid[si][xi] = f"{row['rule_id']}\nΔa={row['alloc_delta']:+.3f}\nΔm={int(row['mcs_delta']):+d}"

    im = ax.imshow([[0 if cell else 1 for cell in row] for row in grid], cmap="Blues", vmin=0, vmax=1, aspect="auto")
    ax.set_xticks(range(len(x2_order)))
    ax.set_xticklabels(x2_order)
    ax.set_yticks(range(len(sat_order)))
    ax.set_yticklabels(sat_order)
    ax.set_xlabel("x₂ label (SINR)", fontsize=11)
    ax.set_ylabel("Satisfaction label", fontsize=11)
    ax.set_title("ERLLC CCF rule map (example slice)", fontsize=12, fontweight="bold")

    for i in range(len(sat_order)):
        for j in range(len(x2_order)):
            txt = grid[i][j] or "—"
            ax.text(j, i, txt, ha="center", va="center", fontsize=8, color="black" if grid[i][j] else "#999")

    plt.colorbar(im, ax=ax, fraction=0.03, pad=0.02, label="rule present")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate presentation PDFs for CCF/FCF")
    parser.add_argument(
        "--csv",
        default="contrib/sim-nr-cast6g/campaign/ccf_fcf_rule_table.csv",
        help="Path to rule table CSV",
    )
    parser.add_argument(
        "--output-dir",
        default="contrib/sim-nr-cast6g/campaign/presentation_pdfs",
        help="Output directory for PDF files",
    )
    args = parser.parse_args()

    csv_path = Path(args.csv).resolve()
    out_dir = Path(args.output_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    df = pd.read_csv(csv_path)

    # Combined booklet
    booklet = out_dir / "CCF_FCF_Presentation_Booklet.pdf"
    with PdfPages(booklet) as pdf:
        for builder, size in [
            (page_slide1_classes, (11, 8.5)),
            (page_slide2_ccf_fcf, (11, 8.5)),
            (page_erllc_grid, (10, 7)),
            (page_full_rules_compact, (14, 9)),
        ]:
            fig = plt.figure(figsize=size)
            builder(df, fig)
            pdf.savefig(fig, bbox_inches="tight")
            plt.close(fig)

    # Individual PDFs
    pages = [
        ("Slide1_Architecture_and_Classes.pdf", page_slide1_classes, (11, 8.5)),
        ("Slide2_CCF_vs_FCF_Mirror.pdf", page_slide2_ccf_fcf, (11, 8.5)),
        ("Diagram_ERLLC_Rule_Grid.pdf", page_erllc_grid, (10, 7)),
        ("Table_Full_22_Rules.pdf", page_full_rules_compact, (14, 9)),
    ]
    for name, builder, size in pages:
        fig = plt.figure(figsize=size)
        builder(df, fig)
        path = out_dir / name
        fig.savefig(path, bbox_inches="tight")
        plt.close(fig)

    print(f"Output directory: {out_dir}")
    print(f"  Booklet (4 pages): {booklet.name}")
    for name, _, _ in pages:
        print(f"  - {name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
