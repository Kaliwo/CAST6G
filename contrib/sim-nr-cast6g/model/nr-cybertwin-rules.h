/*
 * Configuration types, abstract PHY utilities, and mobility helpers aligned with
 * the Python 6G cybertwin simulator (Simpy reference model).
 */

#ifndef NR_CYBERTWIN_RULES_H
#define NR_CYBERTWIN_RULES_H

#include "ns3/random-variable-stream.h"
#include "ns3/vector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ns3
{

enum class SixGMobilityModel : uint8_t
{
    STATIC = 0,
    RANDOM_WAYPOINT,
    RANDOM_WALK,
    MANHATTAN,
    RANDOM_DIRECTION
};

/** Radio / link abstraction (Python RadioConfig). */
struct SixGRadioConfig
{
    double carrierFrequencyHz{3.5e9};
    double bandwidthHz{100e6};
    double subcarrierSpacingKhz{30.0};
    uint32_t fftSize{4096};
    uint32_t gnbAntennas{64};
    uint32_t ueAntennas{4};
    std::string channelModel{"UMa"};
    double delaySpreadNs{100.0};
    double losProbability{0.5};
    double shadowingStdDb{6.0};
    double penetrationLossDb{20.0};
    double noiseFigureDb{5.0};
    double implementationMarginDb{3.0};
    double feederLossDb{2.0};
    double beamformingGainDb{0.0};
    uint32_t maxMimoLayers{8};
    std::string codebookConfig{"TypeII"};
    bool useRis{false};
    uint32_t risElements{100};
    bool thzBand{false};
    bool aiChannelPredict{false};
};

/** Mobility mixture (Python MobilityConfig). */
struct SixGMobilityConfig
{
    std::map<std::string, double> mobilityMix{
        {"static", 0.20},
        {"random_waypoint", 0.30},
        {"random_walk", 0.25},
        {"manhattan", 0.25}};
    double minSpeedMps{0.5};
    double maxSpeedMps{3.0};
    double pauseTimeS{5.0};
    double directionChangeIntervalS{2.0};
    double boundaryBufferM{50.0};
    double manhattanBlockSizeM{200.0};
    double manhattanTurnProbability{0.3};
};

/** Traffic parameters (subset used by abstract PHY). */
struct SixGTrafficConfig
{
    uint32_t trafficSeed{42};
    double elpcEnergyBudgetMj{1.0};
    /** ERLLC packet inter-arrival in milliseconds (Python 1.0). Lower = more DES events. */
    double erllcInterPacketMs{1.0};
    /**
     * ERLLC: send this many packets per discrete-event callback (time step = batch × erllcInterPacketMs).
     * Default 1 matches one event per packet; larger values cut ns-3 scheduler overhead at identical rates.
     */
    uint32_t erllcPacketsPerTick{1};
};

/** Scheduler + controller knobs (Python SchedulerConfig). */
struct SixGSchedulerConfig
{
    std::map<std::string, double> allocFrac{{"FeMBB", 0.40},
                                            {"ERLLC", 0.15},
                                            {"LDHMC", 0.20},
                                            {"umMTC", 0.15},
                                            {"ELPC", 0.10}};
    std::map<std::string, double> allocFracMin{{"FeMBB", 0.15},
                                                {"ERLLC", 0.12},
                                                {"LDHMC", 0.10},
                                                {"umMTC", 0.08},
                                                {"ELPC", 0.05}};
    std::map<std::string, int> servicePriority{{"ERLLC", 5},
                                              {"LDHMC", 4},
                                              {"FeMBB", 3},
                                              {"umMTC", 2},
                                              {"ELPC", 1}};
    std::map<std::string, double> latencyTargetMs{{"FeMBB", 20.0},
                                                  {"ERLLC", 1.0},
                                                  {"LDHMC", 10.0},
                                                  {"umMTC", 50.0},
                                                  {"ELPC", 500.0}};
    std::map<std::string, double> throughputTargetMbps{{"FeMBB", 800.0},
                                                       {"ERLLC", 50.0},
                                                       {"LDHMC", 100.0},
                                                       {"umMTC", 5.0},
                                                       {"ELPC", 1.0}};
    std::map<std::string, int> mcsFloor{{"FeMBB", 16},
                                        {"ERLLC", 8},
                                        {"LDHMC", 10},
                                        {"umMTC", 0},
                                        {"ELPC", 0}};
    std::map<std::string, int> mcsMax{{"FeMBB", 28},
                                      {"ERLLC", 20},
                                      {"LDHMC", 24},
                                      {"umMTC", 12},
                                      {"ELPC", 10}};
    std::map<std::string, int> layerCap{{"FeMBB", 4},
                                        {"ERLLC", 2},
                                        {"LDHMC", 2},
                                        {"umMTC", 1},
                                        {"ELPC", 1}};
    std::map<std::string, int> harqMaxRetx{{"FeMBB", 3},
                                           {"ERLLC", 1},
                                           {"LDHMC", 2},
                                           {"umMTC", 2},
                                           {"ELPC", 2}};
    std::map<std::string, int> harqRttMs{{"FeMBB", 8},
                                         {"ERLLC", 4},
                                         {"LDHMC", 8},
                                         {"umMTC", 16},
                                         {"ELPC", 16}};
    double schedUtilCap{0.90};
    double controlIntervalMs{200.0};
    /** Near-RT RIC style: measure→act delay (ms). 0 = immediate apply (default). */
    double controlProcessingDelayMs{0.0};
    double maxAllocShiftPerStep{0.02};
    double allocMargin{0.05};
};

/** Top-level abstract simulation (Python SimulationConfig). */
struct SixGSimulationConfig
{
    SixGRadioConfig radio;
    SixGTrafficConfig traffic;
    SixGSchedulerConfig scheduler;
    SixGMobilityConfig mobility;
    double simTimeS{100.0};
    double warmupTimeS{20.0};
    uint32_t numUes{50};
    uint32_t numGnbs{4};
    double areaWidthM{2000.0};
    double areaHeightM{2000.0};
    uint32_t seed{42};
    std::string outputDir{"./runs"};
    /** tqdm-like progress on stderr (simulated time / simTime). */
    bool showProgressBar{true};
    /** Simulated seconds between progress updates (lower = smoother, more overhead). */
    double progressBarIntervalS{1.0};
    /** Post-warmup: store one metric row every N packets per UE (1 = all). Saves memory and CSV I/O. */
    uint32_t metricsRecordStride{1};
    /** Emit controller tick traces to stderr (verbose; disable for campaigns). */
    bool controllerTrace{true};
};

class TelecomUtils
{
  public:
    static double DbToLinear(double db);
    static double LinearToDb(double lin);
    static double Calculate3gppPathLoss(double dM,
                                        double fcHz,
                                        const std::string& scenario,
                                        bool isLos,
                                        double heightUe = 1.5,
                                        double heightBs = 25.0);
    static double GetLosProbability(double d2d,
                                    const std::string& scenario = "UMa",
                                    double heightUe = 1.5);
    static double SinrToBler(double sinrDb, int mcs, int packetSizeBytes = 1500);
    static double SinrToThroughputMbps(double sinrDb,
                                       double bandwidthHz,
                                       int layers,
                                       double allocFrac,
                                       int mcs);
    static double CalculateBeamformingGain(int txAntennas,
                                             int rxAntennas,
                                             const std::string& bfMode = "txrx");
    static int SelectMcs(double sinrDb, int floor, int ceiling);
};

/** Per-UE mobility state for abstract scenario. */
class SixGMobilityManager
{
  public:
    SixGMobilityManager();
    void SetConfig(const SixGSimulationConfig* cfg);
    void SetStream(int64_t stream);

    SixGMobilityModel AssignMobilityModel(uint32_t ueId);
    double GetSpeed(uint32_t ueId) const;
    Vector UpdatePosition(uint32_t ueId,
                          SixGMobilityModel model,
                          const Vector& position,
                          double timeDelta);

  private:
    struct UeMobState
    {
        SixGMobilityModel model{SixGMobilityModel::STATIC};
        double speed{0.0};
        double pauseUntil{0.0};
        std::string state{"moving"};
    };

    Vector ClipToBoundary(const Vector& pos, bool bounce) const;
    Vector UpdateRandomWaypoint(uint32_t ueId, UeMobState& state, const Vector& pos, double dt);
    Vector UpdateRandomWalk(uint32_t ueId, UeMobState& state, const Vector& pos, double dt);
    Vector UpdateManhattan(uint32_t ueId, UeMobState& state, const Vector& pos, double dt);
    Vector UpdateRandomDirection(uint32_t ueId, UeMobState& state, const Vector& pos, double dt);

    const SixGSimulationConfig* m_cfg{nullptr};
    std::map<uint32_t, UeMobState> m_mobilityStates;
    std::map<uint32_t, Vector> m_waypointTargets;
    std::map<uint32_t, Vector> m_directionVectors;
    std::map<uint32_t, int> m_manhattanDirections;
    std::set<std::pair<int, int>> m_manhattanIntersections;

    Ptr<UniformRandomVariable> m_uniform;
    Ptr<UniformRandomVariable> m_uniform01;
};

struct TriangularMembership
{
    const char* label;
    double a;
    double b;
    double c;
};

struct CcfRule
{
    const char* satLabel;
    const char* x2Label; // nullptr means wildcard (None)
    double allocDelta;
    int mcsDelta;
};

struct FcfRuleSpec
{
    const char* key;
    const char* satLabel;
    const char* x2Label; // nullptr means max(mu_x2)
};

struct TsCoeff
{
    const char* key;
    double p0;
    double p1;
    double p2;
};

inline double
TriMfExact(double x, double a, double b, double c)
{
    if (x <= a || x >= c)
    {
        return 0.0;
    }
    if (x == b)
    {
        return 1.0;
    }
    return (x < b) ? (x - a) / (b - a) : (c - x) / (c - b);
}

inline double
Clip01(double x)
{
    return std::clamp(x, 0.0, 1.0);
}

inline double
NormSinr(double db)
{
    return Clip01((db + 20.0) / 50.0);
}

inline double
NormSpeed(double mps)
{
    return Clip01((mps * 3.6) / 1000.0);
}

inline double
NormLoad(double lf)
{
    return Clip01(lf);
}

inline double
NormEnergy(double en)
{
    return Clip01(en);
}

inline const std::array<TriangularMembership, 3>&
GetSatMfs()
{
    static const std::array<TriangularMembership, 3> kSat{{
        {"POOR", 0.00, 0.00, 0.55},
        {"FAIR", 0.45, 0.68, 0.82},
        {"GOOD", 0.78, 0.92, 1.00},
    }};
    return kSat;
}

inline const std::array<TriangularMembership, 3>&
GetX2MfsForClass(const std::string& cls)
{
    static const std::array<TriangularMembership, 3> kSinr{{
        {"LOW", 0.00, 0.00, 0.40},
        {"MED", 0.25, 0.50, 0.75},
        {"HIGH", 0.60, 1.00, 1.00},
    }};
    static const std::array<TriangularMembership, 3> kSpeed{{
        {"LOW", 0.00, 0.00, 0.40},
        {"MED", 0.20, 0.45, 0.70},
        {"HIGH", 0.50, 1.00, 1.00},
    }};
    static const std::array<TriangularMembership, 3> kLoad{{
        {"NORMAL", 0.00, 0.00, 0.40},
        {"ELEVATED", 0.25, 0.475, 0.70},
        {"OVERLOAD", 0.55, 1.00, 1.00},
    }};
    static const std::array<TriangularMembership, 3> kEnergy{{
        {"CRITICAL", 0.00, 0.00, 0.35},
        {"ADEQUATE", 0.25, 0.60, 0.85},
        {"HIGH_E", 0.70, 1.00, 1.00},
    }};
    if (cls == "ERLLC" || cls == "FeMBB")
    {
        return kSinr;
    }
    if (cls == "LDHMC")
    {
        return kSpeed;
    }
    if (cls == "umMTC")
    {
        return kLoad;
    }
    return kEnergy;
}

inline const std::array<CcfRule, 5>&
GetCcfRulesErlcc()
{
    static const std::array<CcfRule, 5> k{{
        {"POOR", "HIGH", +0.015, 0},
        {"POOR", "LOW", +0.015, -1},
        {"FAIR", "MED", 0.000, 0},
        {"GOOD", "HIGH", -0.008, 0},
        {"POOR", "MED", +0.008, -1},
    }};
    return k;
}

inline const std::array<CcfRule, 4>&
GetCcfRulesLdhmc()
{
    static const std::array<CcfRule, 4> k{{
        {"POOR", "HIGH", +0.015, -1},
        {"POOR", "LOW", +0.008, +1},
        {"FAIR", "MED", 0.000, 0},
        {"GOOD", nullptr, -0.008, 0},
    }};
    return k;
}

inline const std::array<CcfRule, 4>&
GetCcfRulesFeMbb()
{
    static const std::array<CcfRule, 4> k{{
        {"POOR", "HIGH", +0.015, +1},
        {"POOR", "LOW", 0.000, -1},
        {"FAIR", "MED", 0.000, 0},
        {"GOOD", "HIGH", -0.008, +1},
    }};
    return k;
}

inline const std::array<CcfRule, 4>&
GetCcfRulesUmMtc()
{
    static const std::array<CcfRule, 4> k{{
        {"POOR", "OVERLOAD", -0.008, -1},
        {"POOR", "NORMAL", +0.008, -1},
        {"FAIR", nullptr, 0.000, 0},
        {"GOOD", nullptr, -0.015, 0},
    }};
    return k;
}

inline const std::array<CcfRule, 5>&
GetCcfRulesElpc()
{
    static const std::array<CcfRule, 5> k{{
        {"POOR", "CRITICAL", 0.000, -1},
        {"POOR", "ADEQUATE", +0.008, -1},
        {"POOR", "HIGH_E", +0.015, -1},
        {"FAIR", nullptr, 0.000, 0},
        {"GOOD", nullptr, -0.015, 0},
    }};
    return k;
}

inline const std::vector<FcfRuleSpec>&
GetFcfRuleSpecs(const std::string& cls)
{
    static const std::vector<FcfRuleSpec> kE{
        {"ERLLC_E1", "POOR", "HIGH"},
        {"ERLLC_E2", "POOR", "LOW"},
        {"ERLLC_E3", "FAIR", "MED"},
        {"ERLLC_E4", "GOOD", "HIGH"},
        {"ERLLC_E5", "POOR", "MED"},
    };
    static const std::vector<FcfRuleSpec> kL{
        {"LDHMC_L1", "POOR", "HIGH"},
        {"LDHMC_L2", "POOR", "LOW"},
        {"LDHMC_L3", "FAIR", "MED"},
        {"LDHMC_L4", "GOOD", nullptr},
    };
    static const std::vector<FcfRuleSpec> kF{
        {"FeMBB_F1", "POOR", "HIGH"},
        {"FeMBB_F2", "POOR", "LOW"},
        {"FeMBB_F3", "FAIR", "MED"},
        {"FeMBB_F4", "GOOD", "HIGH"},
    };
    static const std::vector<FcfRuleSpec> kM{
        {"umMTC_M1", "POOR", "OVERLOAD"},
        {"umMTC_M2", "POOR", "NORMAL"},
        {"umMTC_M3", "FAIR", nullptr},
        {"umMTC_M4", "GOOD", nullptr},
    };
    static const std::vector<FcfRuleSpec> kP{
        {"ELPC_P1", "POOR", "CRITICAL"},
        {"ELPC_P2", "POOR", "ADEQUATE"},
        {"ELPC_P3", "POOR", "HIGH_E"},
        {"ELPC_P4", "FAIR", nullptr},
        {"ELPC_P5", "GOOD", nullptr},
    };
    if (cls == "ERLLC")
    {
        return kE;
    }
    if (cls == "LDHMC")
    {
        return kL;
    }
    if (cls == "FeMBB")
    {
        return kF;
    }
    if (cls == "umMTC")
    {
        return kM;
    }
    return kP;
}

inline const std::array<TsCoeff, 22>&
GetFcfTsAlloc()
{
    static const std::array<TsCoeff, 22> k{{
        {"ERLLC_E1", +0.006731, -0.0400, +0.0180}, {"ERLLC_E2", +0.022099, -0.0300, -0.0120},
        {"ERLLC_E3", 0.000000, 0.0000, 0.0000},   {"ERLLC_E4", -0.029400, +0.0180, +0.0060},
        {"ERLLC_E5", +0.016666, -0.0200, -0.0100}, {"LDHMC_L1", +0.008083, -0.0350, +0.0160},
        {"LDHMC_L2", +0.011366, -0.0220, +0.0050}, {"LDHMC_L3", 0.000000, 0.0000, 0.0000},
        {"LDHMC_L4", -0.020600, +0.0140, 0.0000}, {"FeMBB_F1", +0.001432, -0.0300, +0.0220},
        {"FeMBB_F2", 0.000000, 0.0000, 0.0000},   {"FeMBB_F3", 0.000000, 0.0000, 0.0000},
        {"FeMBB_F4", -0.029400, +0.0180, +0.0060}, {"umMTC_M1", -0.007049, +0.0180, -0.0050},
        {"umMTC_M2", +0.012632, -0.0180, -0.0100}, {"umMTC_M3", 0.000000, 0.0000, 0.0000},
        {"umMTC_M4", -0.033000, +0.0200, 0.0000}, {"ELPC_P1", 0.000000, 0.0000, 0.0000},
        {"ELPC_P2", +0.007533, -0.0160, +0.0060}, {"ELPC_P3", +0.011499, -0.0300, +0.0100},
        {"ELPC_P4", 0.000000, 0.0000, 0.0000},    {"ELPC_P5", -0.033000, +0.0200, 0.0000},
    }};
    return k;
}

inline const std::array<TsCoeff, 22>&
GetFcfTsMcs()
{
    static const std::array<TsCoeff, 22> k{{
        {"ERLLC_E1", 0.000000, 0.0000, 0.0000},   {"ERLLC_E2", -1.000000, 0.0000, 0.0000},
        {"ERLLC_E3", 0.000000, 0.0000, 0.0000},   {"ERLLC_E4", 0.000000, 0.0000, 0.0000},
        {"ERLLC_E5", -1.000000, 0.0000, 0.0000},  {"LDHMC_L1", -1.000000, 0.0000, 0.0000},
        {"LDHMC_L2", 1.000000, 0.0000, 0.0000},   {"LDHMC_L3", 0.000000, 0.0000, 0.0000},
        {"LDHMC_L4", 0.000000, 0.0000, 0.0000},   {"FeMBB_F1", 1.000000, 0.0000, 0.0000},
        {"FeMBB_F2", -1.000000, 0.0000, 0.0000},  {"FeMBB_F3", 0.000000, 0.0000, 0.0000},
        {"FeMBB_F4", 1.000000, 0.0000, 0.0000},   {"umMTC_M1", -1.000000, 0.0000, 0.0000},
        {"umMTC_M2", -1.000000, 0.0000, 0.0000},  {"umMTC_M3", 0.000000, 0.0000, 0.0000},
        {"umMTC_M4", 0.000000, 0.0000, 0.0000},   {"ELPC_P1", -1.000000, 0.0000, 0.0000},
        {"ELPC_P2", -1.000000, 0.0000, 0.0000},   {"ELPC_P3", -1.000000, 0.0000, 0.0000},
        {"ELPC_P4", 0.000000, 0.0000, 0.0000},    {"ELPC_P5", 0.000000, 0.0000, 0.0000},
    }};
    return k;
}

inline bool
GetTsCoeffByKey(const std::array<TsCoeff, 22>& table, const std::string& key, TsCoeff& out)
{
    for (const auto& row : table)
    {
        if (key == row.key)
        {
            out = row;
            return true;
        }
    }
    return false;
}

} // namespace ns3

#endif /* NR_CYBERTWIN_RULES_H */
