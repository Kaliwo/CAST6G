#!/usr/bin/env python3
"""
Merge per-run *_summary.csv files into one long-format table for analysis.

Each successful manifest row contributes 5 lines (one per traffic_type in the summary).
Expected: N_runs × 5 data lines (+ header).

Usage:
  python3 merge_run_summaries.py --campaign-root ./runs/campaign_cast6g_baseline
  python3 merge_run_summaries.py --campaign-root ./runs/campaign_cast6g_baseline \\
      --output ./runs/campaign_cast6g_baseline/all_runs_summary_long.csv
"""

from __future__ import annotations

import argparse
import csv
from pathlib import Path
from typing import Dict, List, Tuple


def read_manifest(path: Path) -> List[Dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def scenario_sort_key(scenario_id: str) -> Tuple[int, str]:
    if "load40" in scenario_id:
        return (0, scenario_id)
    if "load80" in scenario_id:
        return (1, scenario_id)
    if "load120" in scenario_id:
        return (2, scenario_id)
    return (99, scenario_id)


def controller_sort_key(ctrl: str) -> int:
    return {"Baseline": 0, "CCF": 1, "FCF": 2}.get(ctrl, 9)


def dedupe_manifest_entries(entries: List[Dict[str, str]]) -> List[Dict[str, str]]:
    best: Dict[Tuple[str, int, str], Dict[str, str]] = {}
    for ent in entries:
        key = (ent["scenario_id"], int(ent["seed"]), ent["controller"])
        ts = int(ent.get("timestamp") or 0)
        old = best.get(key)
        if old is None or ts >= int(old.get("timestamp") or 0):
            best[key] = ent
    return list(best.values())


def main() -> int:
    parser = argparse.ArgumentParser(description="Merge per-run summary CSVs into one long file")
    parser.add_argument(
        "--campaign-root",
        required=True,
        help="Campaign root containing manifest.csv and per-run summaries",
    )
    parser.add_argument(
        "--output",
        default="",
        help="Output CSV path (default: <campaign-root>/all_runs_summary_long.csv)",
    )
    parser.add_argument(
        "--no-dedupe-manifest",
        action="store_true",
        help="Use every manifest row (default: dedupe by scenario/seed/controller, latest wins)",
    )
    args = parser.parse_args()

    root = Path(args.campaign_root).resolve()
    manifest_path = root / "manifest.csv"
    if not manifest_path.exists():
        raise FileNotFoundError(f"Missing manifest: {manifest_path}")

    entries = read_manifest(manifest_path)
    n_raw = len(entries)
    if not args.no_dedupe_manifest:
        entries = dedupe_manifest_entries(entries)
        if len(entries) < n_raw:
            print(f"Deduped manifest: {n_raw} -> {len(entries)} unique runs.")

    out_path = Path(args.output) if args.output else root / "all_runs_summary_long.csv"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    extra_fields = [
        "scenario_id",
        "seed",
        "controller",
        "manifest_status",
        "elapsed_s",
        "summary_csv",
    ]

    rows_written = 0
    runs_used = 0
    runs_skipped = 0
    fieldnames: List[str] | None = None

    with out_path.open("w", encoding="utf-8", newline="") as outf:
        writer: csv.DictWriter | None = None

        for ent in sorted(
            entries,
            key=lambda e: (
                scenario_sort_key(e["scenario_id"]),
                controller_sort_key(e["controller"]),
                int(e["seed"]),
            ),
        ):
            if ent.get("status") != "ok":
                runs_skipped += 1
                continue
            rel = ent.get("summary_csv", "")
            if not rel:
                runs_skipped += 1
                continue
            summary_path = root / rel
            if not summary_path.exists():
                print(f"  skip missing: {rel}")
                runs_skipped += 1
                continue

            with summary_path.open("r", encoding="utf-8", newline="") as sf:
                reader = csv.DictReader(sf)
                if reader.fieldnames is None:
                    runs_skipped += 1
                    continue
                if writer is None:
                    fieldnames = extra_fields + list(reader.fieldnames)
                    writer = csv.DictWriter(outf, fieldnames=fieldnames)
                    writer.writeheader()

                for row in reader:
                    out_row: Dict[str, str] = {
                        "scenario_id": ent["scenario_id"],
                        "seed": str(ent["seed"]),
                        "controller": ent["controller"],
                        "manifest_status": ent.get("status", ""),
                        "elapsed_s": str(ent.get("elapsed_s", "")),
                        "summary_csv": rel,
                    }
                    for k in reader.fieldnames:
                        out_row[k] = row.get(k, "")
                    writer.writerow(out_row)
                    rows_written += 1
                runs_used += 1

    print(f"Wrote {out_path}")
    print(f"  runs merged:  {runs_used}")
    print(f"  rows (×5):    {rows_written}")
    print(f"  runs skipped: {runs_skipped}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
