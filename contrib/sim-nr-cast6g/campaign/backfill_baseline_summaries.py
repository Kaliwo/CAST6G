#!/usr/bin/env python3
"""Re-run Baseline jobs to refresh summary CSVs (e.g. after adding satisfaction_sc)."""

from __future__ import annotations

import argparse
import subprocess
import time
from pathlib import Path

from run_campaign import build_run_specs, format_ns3_args, load_config


def main() -> int:
    parser = argparse.ArgumentParser(description="Backfill Baseline summary CSVs")
    parser.add_argument("--config", required=True, help="Campaign JSON config")
    parser.add_argument("--output-root", required=True, help="Existing campaign root")
    parser.add_argument("--ns3-path", default="./ns3", help="Path to ns3 launcher")
    parser.add_argument("--max-parallel", type=int, default=4)
    parser.add_argument("--max-runs", type=int, default=0)
    args = parser.parse_args()

    cfg = load_config(Path(args.config))
    specs = [s for s in build_run_specs(cfg) if s.controller == "Baseline"]
    if args.max_runs > 0:
        specs = specs[: args.max_runs]

    root = Path(args.output_root).resolve()
    ns3 = Path(args.ns3_path).resolve()
    program = cfg["ns3_program"]

    def run_one(spec, idx: int) -> tuple[int, float]:
        out_dir = root / spec.scenario_id / spec.controller / f"seed_{spec.seed:04d}"
        out_dir.mkdir(parents=True, exist_ok=True)
        csv_prefix = str(out_dir / "result")
        effective = dict(spec.args)
        effective["progress"] = 0
        effective["ctrlTrace"] = 0
        effective["writeMetrics"] = 0
        arg_str = format_ns3_args(effective, csv_prefix)
        cmd = f'{ns3} run "{program} {arg_str}"'
        t0 = time.time()
        proc = subprocess.run(cmd, shell=True, cwd=ns3.parent, capture_output=True, text=True)
        return proc.returncode, time.time() - t0

    import concurrent.futures

    ok = fail = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.max_parallel) as pool:
        futs = {pool.submit(run_one, spec, i): spec for i, spec in enumerate(specs)}
        for fut in concurrent.futures.as_completed(futs):
            spec = futs[fut]
            rc, elapsed = fut.result()
            if rc == 0:
                ok += 1
                print(f"ok  {spec.scenario_id} seed={spec.seed} ({elapsed:.1f}s)")
            else:
                fail += 1
                print(f"FAIL {spec.scenario_id} seed={spec.seed} rc={rc}")

    print(f"Done: {ok} ok, {fail} failed")
    return 0 if fail == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
