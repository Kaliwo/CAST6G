#ifndef NR_SATISFACTION_SCORER_H
#define NR_SATISFACTION_SCORER_H

#include "nr-cybertwin-rules.h"

#include <array>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace ns3
{

/** One metric row after warmup (Python metrics_data row). */
struct SixGMetricSample
{
    double time{0.0};
    uint32_t ueId{0};
    std::string ueType;
    std::string mobilityModel;
    uint32_t bsIndex{0};
    int packetSizeBytes{0};
    double sinrDb{0.0};
    double throughputMbps{0.0};
    double latencyMs{0.0};
    double ber{0.0};
    double pdr{0.0};
    /** Abstract TX energy for this packet (J); model uses class-dependent × airtime. */
    double energyPacketJ{0.0};
    /** Cumulative abstract UE TX energy after this packet (J). */
    double energyCumulativeJ{0.0};
};

/** Aggregated telemetry passed to cybertwin controllers (Python collect()). */
struct SixGTelemetrySnapshot
{
    double timestamp{0.0};
    std::map<std::string, double> throughputMbps;
    std::map<std::string, double> latencyMs;
    std::map<std::string, double> sinrDb;
    std::map<std::string, double> pdr;
    std::map<std::string, double> satisfaction;
    std::map<std::string, double> allocFrac;
    std::map<std::string, double> baselineThrMbps;
    std::map<std::string, double> baselineLatMs;
    std::map<std::string, double> speedMps;
    std::map<std::string, double> loadRatio;
    std::map<std::string, double> energyRatio;
};

class NrSatisfactionScorer
{
  public:
    static const std::array<const char*, 5> kTrafficClasses;

    static SixGTelemetrySnapshot Collect(double now,
                                         const SixGSchedulerConfig& sched,
                                         const std::deque<SixGMetricSample>& tail,
                                         const std::map<std::string, double>& calibThr = {},
                                         const std::map<std::string, double>& calibLat = {});
};

} // namespace ns3

#endif /* NR_SATISFACTION_SCORER_H */
