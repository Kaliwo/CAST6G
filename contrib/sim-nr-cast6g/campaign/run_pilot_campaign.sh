#!/usr/bin/env bash
# Final pilot check: fresh manifest (no duplicate aggregate rows).
# PILOT_MAX_RUNS=12 (default) = first slice only; PILOT_MAX_RUNS=0 = full pilot matrix (90 jobs).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../../.." && pwd)"
cd "$ROOT_DIR"

CONFIG="contrib/sim-nr-cast6g/campaign/campaign_config.pilot.json"
OUT_ROOT="./runs/campaign_pilot"
MAX_PARALLEL="${PILOT_PARALLEL:-3}"
MAX_RUNS="${PILOT_MAX_RUNS:-12}"

python3 "contrib/sim-nr-cast6g/campaign/run_campaign.py" \
  --config "$CONFIG" \
  --output-root "$OUT_ROOT" \
  --max-parallel "$MAX_PARALLEL" \
  --max-runs "$MAX_RUNS" \
  --fresh-manifest

python3 "contrib/sim-nr-cast6g/campaign/aggregate_campaign.py" \
  --campaign-root "$OUT_ROOT"

echo
echo "Pilot campaign complete."
echo "Results root: $OUT_ROOT"
echo "Aggregate summary: $OUT_ROOT/aggregate_summary.csv"
