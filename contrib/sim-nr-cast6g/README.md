# CAST6G — Cybertwin Abstract Slice Testbed for 6G

ns-3.47 contribution package: `contrib/sim-nr-cast6g`

## Purpose

CAST6G provides a reproducible **abstract network plant**, **control-plane
telemetry**, and a **cybertwin launchpad** for five-class 6G edge slicing.
Third parties can characterise a static Baseline, then attach custom edge
policies without re-implementing PHY, traffic, or campaign tooling.

## Layout

| Component | Files | Role |
|-----------|-------|------|
| **Plant** | `model/sixg-abstract-network-simulator.*` | gNB/UE topology, abstract PHY/MAC, traffic, metrics export |
| **Config / rules** | `model/nr-cybertwin-rules.*` | Simulation config, path loss, guardrails, rule tables |
| **Telemetry** | `model/nr-satisfaction-scorer.*` | Class-level satisfaction $S_c$ and secondary states $x_{2,c}$ |
| **Launchpad** | `model/nr-mac-scheduler-ccf.h` (`NrCybertwinController`) | Plug-in interface: `ComputeActions()` → guardrailed `ApplyActions()` |
| **Reference controllers** | `model/nr-mac-scheduler-ccf.cc` (CCF), `model/nr-mac-scheduler-fcf.*` (FCF) | Optional bundled examples; not required for Baseline runs |
| **Campaign** | `campaign/` | Manifest-driven batch runner, aggregation, figure scripts |
| **Driver** | `scratch/sim_nr_cast6g.cc` | CLI entry: `--ctrl=Baseline` (default) or reference controllers |

## Quick start

```bash
cd ns-3.47
./ns3 configure --enable-examples --enable-tests
./ns3 build

# Baseline (no cybertwin attached)
./ns3 run "sim_nr_cast6g -- --ctrl=Baseline --numUes=40 --simTime=300 --warmup=60 --seed=1"

# Attach a reference controller
./ns3 run "sim_nr_cast6g -- --ctrl=CCF --numUes=40 --simTime=300 --warmup=60 --seed=1"
```

## Custom cybertwin

Subclass `NrCybertwinController`, override `ComputeActions()`, and pass your
instance to `SixGAbstractNetworkSimulator(cfg, &yourController)`. The launchpad
enforces allocation-fraction and MCS-floor guardrails before actuation.

## Campaign

```bash
cd contrib/sim-nr-cast6g/campaign
python3 run_campaign.py --config campaign_config.baseline.json \
  --output-root ../../../runs/campaign_cast6g_baseline
```

Baseline-only Paper 2 figures: see `plot_baseline_paper2.py`.
