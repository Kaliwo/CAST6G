#!/usr/bin/env bash
#
# Fair Baseline / CCF / FCF batch: same scenario knobs and same --seed per triple.
# Each policy is a separate ns-3 process; RNG is re-seeded identically so UE mix,
# initial positions, and mobility assignment match across the three for that seed.
# (After --warmup, CCF/FCF may change slice params; Baseline leaves defaults.)
#
# Usage:
#   ./contrib/sim-nr-cast6g/scripts/run-fair-triple-batch.sh [FIRST_SEED] [LAST_SEED]
# Example:
#   cd ~/workspace/ns-allinone-3.47/ns-3.47
#   bash contrib/sim-nr-cast6g/scripts/run-fair-triple-batch.sh 1 30
#
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
cd "$ROOT"

FIRST="${1:-1}"
LAST="${2:-30}"

# --- scenario (edit here; keep identical across Baseline / CCF / FCF) ---
NUM_UES=80
SIM_TIME=300
WARMUP=60
ERLLC_MS=2
BW_MHZ=800
FC_GHZ=28
CTRL_DELAY_MS=10
PROGRESS_IV=5
OUT_DIR="./runs/fair_triple_batch"

mkdir -p "$OUT_DIR"

run_one() {
  local policy="$1"
  local seed="$2"
  local prefix="$3"
  ./ns3 run "sim_nr_cast6g --numUes=${NUM_UES} --simTime=${SIM_TIME} --warmup=${WARMUP} --seed=${seed} --ctrl=${policy} \
    --erllcMs=${ERLLC_MS} --bwMHz=${BW_MHZ} --fcGHz=${FC_GHZ} --ctrlDelayMs=${CTRL_DELAY_MS} --progressIv=${PROGRESS_IV} \
    --csvPrefix=${prefix}"
}

for SEED in $(seq "$FIRST" "$LAST"); do
  echo "==================== SEED ${SEED} ===================="
  run_one Baseline "${SEED}" "${OUT_DIR}/s${SEED}_baseline"
  run_one CCF      "${SEED}" "${OUT_DIR}/s${SEED}_ccf"
  run_one FCF      "${SEED}" "${OUT_DIR}/s${SEED}_fcf"
done

echo "Done. CSVs under ${OUT_DIR}/"
