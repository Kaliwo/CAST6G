#!/usr/bin/env python3
"""
Run reproducible Baseline/CCF/FCF campaign with manifest tracking.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import csv
import json
import subprocess
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Tuple


@dataclass
class RunSpec:
    scenario_id: str
    seed: int
    controller: str
    args: Dict[str, object]


def load_config(path: Path) -> Dict[str, object]:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def build_run_specs(cfg: Dict[str, object]) -> List[RunSpec]:
    controllers = cfg["controllers"]
    seeds = cfg["seeds"]
    global_args = cfg.get("global_args", {})
    specs: List[RunSpec] = []
    for sc in cfg["scenarios"]:
        sid = sc["id"]
        sc_args = dict(global_args)
        sc_args.update(sc["args"])
        for seed in seeds:
            for ctrl in controllers:
                args = dict(sc_args)
                args["seed"] = seed
                args["ctrl"] = ctrl
                specs.append(RunSpec(scenario_id=sid, seed=seed, controller=ctrl, args=args))
    return specs


def format_ns3_args(args: Dict[str, object], csv_prefix: str) -> str:
    parts = [f"--{k}={v}" for k, v in args.items()]
    parts.append(f"--csvPrefix={csv_prefix}")
    return " ".join(parts)


def ensure_dir(path: Path) -> None:
    path.mkdir(parents=True, exist_ok=True)


def append_manifest_row(path: Path, row: Dict[str, object], write_header: bool = False) -> None:
    keys = [
        "timestamp",
        "scenario_id",
        "seed",
        "controller",
        "status",
        "elapsed_s",
        "metrics_csv",
        "summary_csv",
        "command",
    ]
    with path.open("a", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=keys)
        if write_header:
            writer.writeheader()
        writer.writerow({k: row.get(k, "") for k in keys})


def main() -> int:
    parser = argparse.ArgumentParser(description="Run ns-3 CCF/FCF campaign")
    parser.add_argument("--config", required=True, help="Path to campaign JSON config")
    parser.add_argument(
        "--output-root",
        default="./runs/campaign",
        help="Root output directory for campaign artifacts",
    )
    parser.add_argument(
        "--ns3-path",
        default="./ns3",
        help="Path to ns3 launcher (default: ./ns3 in current dir)",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Print commands and manifest rows without executing",
    )
    parser.add_argument(
        "--max-parallel",
        type=int,
        default=1,
        help="Maximum concurrent ns-3 jobs (default: 1)",
    )
    parser.add_argument(
        "--max-runs",
        type=int,
        default=0,
        help="If >0, execute only first N jobs from matrix (useful for pilot slices)",
    )
    parser.add_argument(
        "--progress-iv",
        type=float,
        default=5.0,
        help="Forced ns-3 progress interval seconds (default: 5.0)",
    )
    parser.add_argument(
        "--fresh-manifest",
        action="store_true",
        help="Delete manifest.csv and manifest.jsonl under output-root before this batch (avoids duplicate rows).",
    )
    args = parser.parse_args()

    cfg = load_config(Path(args.config))
    specs = build_run_specs(cfg)
    if args.max_runs > 0:
        specs = specs[: args.max_runs]
    program = cfg["ns3_program"]

    root = Path(args.output_root).resolve()
    ensure_dir(root)
    logs_dir = root / "logs"
    ensure_dir(logs_dir)
    manifest_csv = root / "manifest.csv"
    manifest_jsonl = root / "manifest.jsonl"

    if args.fresh_manifest and not args.dry_run:
        for p in (manifest_csv, manifest_jsonl):
            if p.exists():
                p.unlink()

    write_header = not manifest_csv.exists()
    completed = 0
    failed = 0

    def run_one(spec: RunSpec, idx: int) -> Dict[str, object]:
        out_dir = root / spec.scenario_id / spec.controller / f"seed_{spec.seed:04d}"
        ensure_dir(out_dir)
        csv_prefix = str(out_dir / "result")
        effective_args = dict(spec.args)
        # Hard-force visual progress on all runs regardless of config file.
        effective_args["progress"] = 1
        effective_args["progressIv"] = args.progress_iv
        arg_str = format_ns3_args(effective_args, csv_prefix)
        cmd = f'{args.ns3_path} run "{program} {arg_str}"'
        log_file = logs_dir / f"{spec.scenario_id}_{spec.controller}_s{spec.seed:04d}.log"

        print(f"[start {idx}/{len(specs)}] {spec.scenario_id} seed={spec.seed} ctrl={spec.controller}")

        t0 = time.time()
        status = "ok"
        if not args.dry_run:
            with log_file.open("w", encoding="utf-8") as lf:
                proc = subprocess.run(cmd, shell=True, stdout=lf, stderr=subprocess.STDOUT, text=True)
            if proc.returncode != 0:
                status = f"failed({proc.returncode})"
        else:
            status = "dry_run"
        elapsed = round(time.time() - t0, 3)

        metrics_name = f"result_{spec.controller}_metrics.csv"
        summary_name = f"result_{spec.controller}_summary.csv"
        row = {
            "timestamp": int(time.time()),
            "scenario_id": spec.scenario_id,
            "seed": spec.seed,
            "controller": spec.controller,
            "status": status,
            "elapsed_s": elapsed,
            "metrics_csv": str((out_dir / metrics_name).relative_to(root)),
            "summary_csv": str((out_dir / summary_name).relative_to(root)),
            "command": cmd,
        }
        return row

    rows: List[Dict[str, object]] = []
    if args.max_parallel <= 1:
        for idx, spec in enumerate(specs, start=1):
            rows.append(run_one(spec, idx))
    else:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.max_parallel) as ex:
            futs = []
            for idx, spec in enumerate(specs, start=1):
                futs.append(ex.submit(run_one, spec, idx))
            pending = set(futs)
            done_count = 0
            last_report = 0.0
            while pending:
                done_now, pending = concurrent.futures.wait(
                    pending,
                    timeout=5.0,
                    return_when=concurrent.futures.FIRST_COMPLETED,
                )
                for fut in done_now:
                    rows.append(fut.result())
                    done_count += 1
                now = time.time()
                if now - last_report >= 5.0:
                    print(
                        f"[progress] completed={done_count}/{len(specs)} "
                        f"running={len(pending)}"
                    )
                    last_report = now

    for row in rows:
        append_manifest_row(manifest_csv, row, write_header=write_header)
        write_header = False
        with manifest_jsonl.open("a", encoding="utf-8") as jf:
            jf.write(json.dumps(row) + "\n")

        status = str(row["status"])
        if status == "ok":
            completed += 1
        elif status.startswith("failed"):
            failed += 1
            print(f"  -> FAILED ({status})")

    print("\nCampaign complete")
    print(f"  output_root: {root}")
    print(f"  completed:   {completed}")
    print(f"  failed:      {failed}")
    print(f"  manifest:    {manifest_csv}")
    return 0 if failed == 0 else 2


if __name__ == "__main__":
    raise SystemExit(main())
