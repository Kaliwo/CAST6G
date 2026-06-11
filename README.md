# CAST6G

**Cybertwin Abstract Slice Testbed for 6G** — an ns-3.47 contribution module for
five-class IMT-2030 edge slicing with satisfaction telemetry, guardrailed slice
allocation, a pluggable cybertwin launchpad, and a manifest-driven Baseline
campaign harness.

This repository accompanies the IEEE Access manuscript on CAST6G design,
implementation, and Baseline characterisation.

## Contents

| Path | Description |
|------|-------------|
| `contrib/sim-nr-cast6g/` | ns-3 contribution module (`LIBNAME sim-nr-cast6g`) |
| `scratch/sim_nr_cast6g.cc` | CLI simulation driver |
| `runs/campaign_cast6g_baseline/` | 150-run Baseline campaign archives |

## Requirements

- [ns-3.47](https://www.nsnam.org/) (or ns-allinone-3.47)
- Python 3.8+ with `pandas`, `matplotlib`, `numpy` (figure regeneration)

## Install

```bash
# Merge into an existing ns-3.47 tree
cp -r contrib/sim-nr-cast6g /path/to/ns-3.47/contrib/
cp scratch/sim_nr_cast6g.cc /path/to/ns-3.47/scratch/
cp -r runs/campaign_cast6g_baseline /path/to/ns-3.47/runs/

cd /path/to/ns-3.47
./ns3 configure
./ns3 build
./ns3 run "sim_nr_cast6g -- --ctrl=Baseline --numUes=40 --simTime=300 --warmup=60 --seed=1"
```

## Regenerate Baseline figures

```bash
python3 contrib/sim-nr-cast6g/campaign/plot_baseline_paper2.py \
  --campaign-root runs/campaign_cast6g_baseline \
  --figures-dir /path/to/output \
  --paper-ready --formats pdf,png
```

## Citation

If you use CAST6G in published work, please cite the IEEE Access manuscript
(Kaliwo and Nyirenda, 2026).

## License

MIT License — see [LICENSE](LICENSE).

## Contact

Alinafe E. Kaliwo — akaliwo@mubas.ac.mw
