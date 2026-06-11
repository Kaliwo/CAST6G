/*
 * CAST6G (Cybertwin Abstract Slice Testbed for 6G) — ns-3.47 entry driver.
 * Baseline = nullptr launchpad (telemetry only).
 * CCF / FCF = bundled reference controllers for third-party policy comparison.
 */

#include "ns3/core-module.h"
#include "ns3/nr-mac-scheduler-ccf.h"
#include "ns3/nr-mac-scheduler-fcf.h"
#include "ns3/sixg-abstract-network-simulator.h"

#include <algorithm>
#include <iostream>
#include <memory>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("SimNrCast6g");

namespace
{

SixGSimulationConfig
MakeCfg(uint32_t numUes,
        double simTimeS,
        double warmupS,
        uint32_t seed,
        bool showProgress,
        double progressIv,
        double erllcMs,
        uint32_t metricsRecordStride,
        uint32_t erllcPacketsPerTick)
{
    SixGSimulationConfig cfg;
    cfg.numUes = numUes;
    cfg.simTimeS = simTimeS;
    cfg.warmupTimeS = warmupS;
    cfg.seed = seed;
    cfg.numGnbs = 4;
    cfg.showProgressBar = showProgress;
    cfg.progressBarIntervalS = std::max(0.05, progressIv);
    cfg.traffic.erllcInterPacketMs = std::max(0.05, erllcMs);
    cfg.metricsRecordStride = std::max(1u, metricsRecordStride);
    cfg.traffic.erllcPacketsPerTick = std::max(1u, erllcPacketsPerTick);
    return cfg;
}

void
ApplyRadioAndDelay(SixGSimulationConfig& cfg,
                    double bwMHz,
                    double fcGHz,
                    bool thzBand,
                    double ctrlDelayMs)
{
    cfg.radio.bandwidthHz = std::max(1.0, bwMHz) * 1e6;
    cfg.radio.carrierFrequencyHz = fcGHz * 1e9;
    cfg.radio.thzBand = thzBand;
    cfg.scheduler.controlProcessingDelayMs = std::max(0.0, ctrlDelayMs);
}

void
RunCompare(uint32_t numUes,
             double simTimeS,
             double warmupS,
             uint32_t seed,
             bool showProgress,
             double progressIv,
             double erllcMs,
             uint32_t metricsRecordStride,
             uint32_t erllcPacketsPerTick,
             double bwMHz,
             double fcGHz,
             bool thzBand,
             double ctrlDelayMs,
    const std::string& csvPrefix,
    bool writeMetrics)
{
    SixGSimulationConfig base = MakeCfg(numUes,
                                        simTimeS,
                                        warmupS,
                                        seed,
                                        showProgress,
                                        progressIv,
                                        erllcMs,
                                        metricsRecordStride,
                                        erllcPacketsPerTick);
    ApplyRadioAndDelay(base, bwMHz, fcGHz, thzBand, ctrlDelayMs);

    std::map<std::string, double> calibThr;
    std::map<std::string, double> calibLat;

    std::cout << "\n=== Baseline (calibration) ===\n";
    {
        SixGSimulationConfig cfg = base;
        SixGAbstractNetworkSimulator sim(cfg, nullptr);
        sim.Run();
        sim.ExportMeanServiceKpis(calibThr, calibLat);
        sim.PrintSummary(std::cout);
        if (!csvPrefix.empty())
        {
            if (writeMetrics)
            {
                sim.WriteMetricsCsv(csvPrefix + "_baseline_metrics.csv");
            }
            sim.WriteSummaryCsv(csvPrefix + "_baseline_summary.csv");
        }
    }

    std::cout << "\n=== CCF ===\n";
    {
        SixGSimulationConfig cfg = base;
        NrCybertwinControllerCcf ccf(&cfg.scheduler);
        ccf.SetCalibrationMaps(calibThr, calibLat);
        SixGAbstractNetworkSimulator sim(cfg, &ccf);
        sim.SetCalibration(calibThr, calibLat);
        sim.Run();
        sim.PrintSummary(std::cout);
        if (!csvPrefix.empty())
        {
            if (writeMetrics)
            {
                sim.WriteMetricsCsv(csvPrefix + "_ccf_metrics.csv");
            }
            sim.WriteSummaryCsv(csvPrefix + "_ccf_summary.csv");
        }
    }

    std::cout << "\n=== FCF ===\n";
    {
        SixGSimulationConfig cfg = base;
        NrCybertwinControllerFcf fcf(&cfg.scheduler);
        fcf.SetCalibrationMaps(calibThr, calibLat);
        SixGAbstractNetworkSimulator sim(cfg, &fcf);
        sim.SetCalibration(calibThr, calibLat);
        sim.Run();
        sim.PrintSummary(std::cout);
        if (!csvPrefix.empty())
        {
            if (writeMetrics)
            {
                sim.WriteMetricsCsv(csvPrefix + "_fcf_metrics.csv");
            }
            sim.WriteSummaryCsv(csvPrefix + "_fcf_summary.csv");
        }
    }
}

} // namespace

int
main(int argc, char* argv[])
{
    uint32_t numUes = 50;
    double simTimeS = 30.0;
    double warmupS = 5.0;
    uint32_t seed = 42;
    std::string ctrl{"Baseline"};
    bool compare = false;
    int progress = 1;
    double progressIv = 1.0;
    double erllcMs = 1.0;
    double bwMHz = 100.0;
    double fcGHz = 3.5;
    bool thzBand = false;
    double ctrlDelayMs = 0.0;
    int ctrlTrace = 1;
    int writeMetrics = 1;
    uint32_t metricsStride = 1;
    uint32_t erllcBatch = 1;
    std::string csvPrefix;

    CommandLine cmd(__FILE__);
    cmd.AddValue("numUes", "Number of UEs", numUes);
    cmd.AddValue("simTime", "Simulation duration (s)", simTimeS);
    cmd.AddValue("warmup", "Warmup before metrics (s)", warmupS);
    cmd.AddValue("seed", "RNG seed", seed);
    cmd.AddValue("ctrl", "Baseline | CCF | FCF (ignored if --compare)", ctrl);
    cmd.AddValue("compare", "Run Baseline then CCF then FCF with calibration", compare);
    cmd.AddValue("progress", "Tqdm-like bar on stderr: 1=on, 0=off", progress);
    cmd.AddValue("progressIv", "Simulated seconds between bar updates (default 1)", progressIv);
    cmd.AddValue("erllcMs",
                 "ERLLC inter-packet time in ms (default 1, matches Python; larger = fewer events)",
                 erllcMs);
    cmd.AddValue(
        "erllcBatch",
        "ERLLC packets per DES callback (default 1). Batch>1 cuts ns-3 scheduler overhead; step = erllcBatch×erllcMs.",
        erllcBatch);
    cmd.AddValue(
        "metricsStride",
        "Post-warmup: record one metric CSV row every N packets per UE (default 1). Use >1 with writeMetrics=1 to shrink CSV.",
        metricsStride);
    cmd.AddValue("csvPrefix",
                 "If non-empty, write {prefix}_metrics.csv and {prefix}_summary.csv (Excel-ready). "
                 "Compare mode adds _baseline/_ccf/_fcf before _metrics/_summary.",
                 csvPrefix);
    cmd.AddValue("bwMHz",
                 "Abstract system bandwidth in MHz (FeMBB peak scales ~linearly with BW × MCS × layers).",
                 bwMHz);
    cmd.AddValue("fcGHz", "Carrier frequency in GHz (path loss model still uses channelModel, e.g. UMa).",
                 fcGHz);
    cmd.AddValue("thzBand", "Mark conceptual THz study (sets flag; combine with high fcGHz / bwMHz).",
                 thzBand);
    cmd.AddValue("ctrlDelayMs",
                 "Near-RT style measure→act delay in ms (0 = immediate apply after compute).",
                 ctrlDelayMs);
    cmd.AddValue("ctrlTrace",
                 "Controller trace logs on stderr: 1=on (default), 0=off (recommended for campaign).",
                 ctrlTrace);
    cmd.AddValue("writeMetrics",
                 "Write per-sample metrics CSV: 1=on (default), 0=summary-only for faster campaigns.",
                 writeMetrics);
    cmd.Parse(argc, argv);

    RngSeedManager::SetSeed(seed);

    const bool showProgress = (progress != 0);

    if (compare)
    {
        RunCompare(numUes,
                   simTimeS,
                   warmupS,
                   seed,
                   showProgress,
                   progressIv,
                   erllcMs,
                   metricsStride,
                   erllcBatch,
                   bwMHz,
                   fcGHz,
                   thzBand,
                   ctrlDelayMs,
                   csvPrefix,
                   writeMetrics != 0);
        std::cout << "\nDone (compare).\n";
        return 0;
    }

    SixGSimulationConfig cfg = MakeCfg(numUes,
                                       simTimeS,
                                       warmupS,
                                       seed,
                                       showProgress,
                                       progressIv,
                                       erllcMs,
                                       metricsStride,
                                       erllcBatch);
    ApplyRadioAndDelay(cfg, bwMHz, fcGHz, thzBand, ctrlDelayMs);
    cfg.controllerTrace = (ctrlTrace != 0);

    std::unique_ptr<NrCybertwinControllerCcf> ccf;
    std::unique_ptr<NrCybertwinControllerFcf> fcf;
    NrCybertwinController* ctrlPtr = nullptr;

    if (ctrl == "CCF")
    {
        ccf = std::make_unique<NrCybertwinControllerCcf>(&cfg.scheduler);
        ctrlPtr = ccf.get();
    }
    else if (ctrl == "FCF")
    {
        fcf = std::make_unique<NrCybertwinControllerFcf>(&cfg.scheduler);
        ctrlPtr = fcf.get();
    }
    else if (ctrl != "Baseline")
    {
        NS_FATAL_ERROR("ctrl must be Baseline, CCF, or FCF (got: " << ctrl << ")");
    }

    std::cout << "CAST6G abstract 6G slice testbed on ns-3 DES\n";
    std::cout << "  mode=" << (ctrlPtr ? ctrlPtr->GetName() : std::string("Baseline"))
              << " UEs=" << numUes << " T=" << simTimeS << "s warmup=" << warmupS << "s"
              << " ERLLC=" << cfg.traffic.erllcInterPacketMs << "ms×batch=" << cfg.traffic.erllcPacketsPerTick
              << " metricsStride=" << cfg.metricsRecordStride << " BW=" << bwMHz
              << "MHz fc=" << fcGHz << "GHz ctrlDelay=" << cfg.scheduler.controlProcessingDelayMs << "ms\n";

    SixGAbstractNetworkSimulator sim(cfg, ctrlPtr);
    sim.Run();
    sim.PrintSummary(std::cout);
    if (!csvPrefix.empty())
    {
        const std::string tag = (ctrlPtr ? ctrlPtr->GetName() : std::string("Baseline"));
        const std::string base = csvPrefix + "_" + tag;
        const bool okMetrics = (writeMetrics == 0) ? true : sim.WriteMetricsCsv(base + "_metrics.csv");
        const bool okSummary = sim.WriteSummaryCsv(base + "_summary.csv");
        if (okMetrics && okSummary)
        {
            if (writeMetrics != 0)
            {
                std::cout << "Wrote " << base << "_metrics.csv and " << base << "_summary.csv\n";
            }
            else
            {
                std::cout << "Wrote " << base << "_summary.csv (metrics disabled)\n";
            }
        }
        else
        {
            std::cerr << "Warning: failed to write CSV under prefix " << csvPrefix << "\n";
        }
    }
    std::cout << "Done.\n";
    return 0;
}
