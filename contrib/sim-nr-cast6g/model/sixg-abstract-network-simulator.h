#ifndef SIXG_ABSTRACT_NETWORK_SIMULATOR_H
#define SIXG_ABSTRACT_NETWORK_SIMULATOR_H

#include "nr-cybertwin-rules.h"
#include "nr-mac-scheduler-ccf.h"
#include "nr-satisfaction-scorer.h"

#include "ns3/nstime.h"
#include "ns3/random-variable-stream.h"

#include <atomic>
#include <deque>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace ns3
{

/**
 * CAST6G abstract network plant: SINR/MCS/throughput, mobility, multi-gNB
 * attachment, and periodic control-plane ticks. Pass nullptr for Baseline;
 * attach any NrCybertwinController subclass through the launchpad.
 */
class SixGAbstractNetworkSimulator
{
  public:
    SixGAbstractNetworkSimulator(SixGSimulationConfig cfg, NrCybertwinController* controller = nullptr);
    ~SixGAbstractNetworkSimulator();

    void Run();
    /** Per-traffic-class summary after warmup (Python _compute_summary). */
    void PrintSummary(std::ostream& os = std::cout) const;

    /** Mean KPIs per traffic class (Python baseline summary), post-warmup rows only. */
    void ExportMeanServiceKpis(std::map<std::string, double>& thrMbps,
                               std::map<std::string, double>& latMs) const;

    const std::deque<SixGMetricSample>& GetMetrics() const;

    SixGSimulationConfig& GetConfig();
    const SixGSimulationConfig& GetConfig() const;

    void SetCalibration(const std::map<std::string, double>& thrRef,
                        const std::map<std::string, double>& latRef);

    /**
     * Write per-sample metrics (post-warmup rows) for Excel / pandas — like Python metrics CSV.
     * Creates parent directories if needed.
     */
    bool WriteMetricsCsv(const std::string& path) const;
    /** Per-traffic-class summary — like Python summary CSV. */
    bool WriteSummaryCsv(const std::string& path) const;

  private:
    struct UeState
    {
        uint32_t id{0};
        std::string ueType;
        Vector position;
        SixGMobilityModel mobilityModel{SixGMobilityModel::STATIC};
        uint32_t bsIndex{0};
        double sinrDb{10.0};
        double ber{0.01};
        double latencyMs{0.0};
        double throughputMbps{0.001};
        uint64_t packetsSent{0};
        uint64_t packetsReceived{0};
        uint64_t retransmissions{0};
        double energyConsumedJ{0.0};
        // FeMBB burst helper
        uint32_t fembbBurstRemaining{0};
        /** For metricsRecordStride > 1: incremented each post-warmup packet. */
        uint32_t metricsStrideCounter{0};
        /** First post-warmup packet: snapshot cumulative energy for post-warmup-only totals. */
        bool energyWarmupBaselineDone{false};
        double energyJAtWarmupStart{0.0};
    };

    void InitBaseStations();
    void InitUes();
    uint32_t ConnectToBestBs(const Vector& pos) const;
    void ScheduleMobility();
    void OnMobilityTick();
    void ScheduleControl();
    void OnControlTick();
    void ScheduleUeTraffic(uint32_t ueId);
    void OnUeTrafficTick(uint32_t ueId);
    void TransmitPacket(uint32_t ueId, int packetSizeBytes);
    double CalculateSinr(UeState& ue) const;
    static std::string MobilityToString(SixGMobilityModel m);
    void ScheduleProgress();
    void OnProgressTick();
    static void PrintProgressLine(double nowS, double totalS, int barWidth = 40);
    void StartWallHeartbeat();
    void StopWallHeartbeat();
    void OnApplyDelayedControl();

    SixGSimulationConfig m_cfg;
    NrCybertwinController* m_controller{nullptr};
    std::vector<Vector> m_bsPositions;
    std::vector<UeState> m_ues;
    std::map<uint32_t, double> m_elpcEnergyJ;
    SixGMobilityManager m_mobility;
    std::deque<SixGMetricSample> m_metrics;
    std::map<std::string, double> m_calibThr;
    std::map<std::string, double> m_calibLat;

    Ptr<UniformRandomVariable> m_u01;
    Ptr<UniformRandomVariable> m_uRange;
    Ptr<NormalRandomVariable> m_normal;
    Ptr<ExponentialRandomVariable> m_exp;
    int64_t m_stream{1};

    /** Last simulated time (s) shown on the progress bar; wall thread reads this. */
    std::atomic<double> m_lastProgressSimS{0.0};
    std::atomic<bool> m_wallHalt{true};
    std::thread m_wallThread;

    CybertwinActions m_pendingActions;
};

} // namespace ns3

#endif /* SIXG_ABSTRACT_NETWORK_SIMULATOR_H */
