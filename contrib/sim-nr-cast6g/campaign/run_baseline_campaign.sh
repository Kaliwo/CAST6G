#!/usr/bin/env bash
# Full CAST6G Baseline/CCF/FCF campaign (3 loads × 50 seeds × 3 controllers).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
cd "$ROOT"

CONFIG="contrib/sim-nr-cast6g/campaign/campaign_config.baseline.json"
OUT_ROOT="${CAST6G_CAMPAIGN_OUT:-./runs/campaign_cast6g_baseline}"
PARALLEL="${CAST6G_PARALLEL:-1}"

python3 contrib/sim-nr-cast6g/campaign/run_campaign.py \
  --config "$CONFIG" \
  --output-root "$OUT_ROOT" \
  --ns3-path ./ns3 \
  --max-parallel "$PARALLEL" \
  --fresh-manifest

python3 contrib/sim-nr-cast6g/campaign/merge_run_summaries.py --campaign-root "$OUT_ROOT"
python3 contrib/sim-nr-cast6g/campaign/aggregate_campaign.py --campaign-root "$OUT_ROOT"

echo "Campaign complete: $OUT_ROOT"
