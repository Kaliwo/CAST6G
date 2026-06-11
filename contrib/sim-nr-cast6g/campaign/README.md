# ns-3 CCF/FCF Campaign Scaffold

This folder provides a reproducible campaign workflow for Baseline / CCF / FCF runs.

## Files

- `campaign_config.example.json`: scenario matrix and seed list template.
- `campaign_config.pilot.json`: small matrix for smoke / pilot runs.
- `campaign_config.baseline.json`: **CAST6G Baseline** matrix (3 loads × delays × **50** seeds × 3 controllers = **450** runs).
- `run_campaign.py`: executes all runs, stores outputs in a structured folder layout, and writes a manifest.
- `run_pilot_campaign.sh`: pilot driver (uses `--fresh-manifest` by default).
- `run_baseline_campaign.sh`: full Baseline/CCF/FCF batch to `./runs/campaign_cast6g_baseline` (fresh manifest).
- `aggregate_campaign.py`: auto-aggregates summary CSVs and computes mean/std/95% CI and deltas vs Baseline (**dedupes manifest** by default).
- `merge_run_summaries.py`: one long CSV with **all runs × all traffic classes** (default `all_runs_summary_long.csv` under `--campaign-root`).
- `plot_ieee_access_figures.py`: generates a paper-ready figure pack from campaign CSVs into `<campaign-root>/figures`.

### Paper-ready plotting

```bash
cd /path/to/ns-3.47
python3 contrib/sim-nr-cast6g/campaign/plot_ieee_access_figures.py \
  --campaign-root ./runs/campaign_cast6g_baseline \
  --paper-ready \
  --formats png,pdf
```

This emits both raster (`.png`) and vector (`.pdf`) figures with publication-oriented typography/styling.

### Presentation PDFs (rule table + diagrams)

```bash
cd /path/to/ns-3.47
python3 contrib/sim-nr-cast6g/campaign/generate_presentation_pdfs.py \
  --csv contrib/sim-nr-cast6g/campaign/ccf_fcf_rule_table.csv \
  --output-dir contrib/sim-nr-cast6g/campaign/presentation_pdfs
```

Outputs:
- `CCF_FCF_Presentation_Booklet.pdf` (4 pages: architecture, CCF/FCF mirror, ERLLC grid, full 22-rule table)
- Individual PDFs: `Slide1_*.pdf`, `Slide2_*.pdf`, `Diagram_ERLLC_Rule_Grid.pdf`, `Table_Full_22_Rules.pdf`

## Pre-flight checklist

1. From `ns-3.47` root: `python3 ./ns3 build`
2. Prefer `python3 ./ns3` if `./ns3` is not executable in your shell.
3. Pilot: `bash contrib/sim-nr-cast6g/campaign/run_pilot_campaign.sh` (wipes old manifest for that output root). For **full** pilot matrix: `PILOT_MAX_RUNS=0 bash .../run_pilot_campaign.sh`
4. Paper batch: `bash contrib/sim-nr-cast6g/campaign/run_baseline_campaign.sh` (or set `CAST6G_CAMPAIGN_OUT`, `CAST6G_PARALLEL`).
5. Re-aggregating an **old** folder with duplicate manifest rows: aggregation **dedupes** `(scenario_id, seed, controller)` keeping the latest `timestamp` (use `--no-dedupe-manifest` only if you intentionally want duplicates).

## Folder schema

Given `--output-root ./runs/campaign`, each run is written to:

`./runs/campaign/<scenario_id>/<controller>/seed_<seed>/`

with expected outputs:

- `result_<Controller>_metrics.csv`
- `result_<Controller>_summary.csv`

And campaign-level metadata:

- `./runs/campaign/manifest.csv`
- `./runs/campaign/manifest.jsonl`
- `./runs/campaign/logs/*.log`

## 1) Prepare config

Copy and edit:

```bash
cp contrib/sim-nr-cast6g/campaign/campaign_config.example.json \
   contrib/sim-nr-cast6g/campaign/campaign_config.json
```

Adjust:
- `seeds` (recommend 20-30 for publication),
- `scenarios[].args` matrix,
- `global_args` (warmup/progress settings).

## 2) Dry-run command generation

```bash
cd /path/to/ns-3.47
python3 contrib/sim-nr-cast6g/campaign/run_campaign.py \
  --config contrib/sim-nr-cast6g/campaign/campaign_config.json \
  --output-root ./runs/campaign \
  --dry-run
```

## 3) Run campaign

```bash
cd /path/to/ns-3.47
python3 contrib/sim-nr-cast6g/campaign/run_campaign.py \
  --config contrib/sim-nr-cast6g/campaign/campaign_config.json \
  --output-root ./runs/campaign \
  --fresh-manifest
```

`--fresh-manifest` removes `manifest.csv` / `manifest.jsonl` under that output root before the batch so statistics are not doubled when you re-run the same folder.

## 4) Aggregate for analysis

```bash
cd /path/to/ns-3.47
python3 contrib/sim-nr-cast6g/campaign/aggregate_campaign.py \
  --campaign-root ./runs/campaign
```

Outputs:
- `aggregate_summary.csv` (per scenario/controller/KPI stats + CI),
- `aggregate_comparison_vs_baseline.csv` (CCF/FCF deltas vs Baseline).

## Notes

- Keep code/version fixed while running a campaign.
- Use identical seeds across controllers to preserve fair paired comparisons.
- Failed runs are recorded in the manifest with `status=failed(<code>)`.
