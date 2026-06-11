#include "sixg-abstract-network-simulator.h"
#include "nr-mac-scheduler-ccf.h"
#include "nr-satisfaction-scorer.h"

#include "ns3/double.h"
#include "ns3/log.h"
#include "ns3/simulator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>

namespace ns3
{

namespace
{

double
LatencyQuantile(std::vector<double> v, double q)
{
    if (v.empty())
    {
        return 0.0;
    }
    if (v.size() == 1)
    {
        return v[0];
    }
    std::sort(v.begin(), v.end());
    const double pos = q * static_cast<double>(v.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(pos));
    const size_t hi = std::min(lo + 1, v.size() - 1);
    const double w = pos - static_cast<double>(lo);
    return v[lo] * (1.0 - w) + v[hi] * w;
}

/** Jain fairness index on mean throughput per UE (post-warmup samples); 1 = perfectly fair. */
double
JainThroughputFairness(const std::vector<double>& meanThrPerUe)
{
    if (meanThrPerUe.empty())
    {
        return 1.0;
    }
    if (meanThrPerUe.size() == 1)
    {
        return 1.0;
    }
    double s = 0.0;
    double s2 = 0.0;
    for (double v : meanThrPerUe)
    {
        s += v;
        s2 += v * v;
    }
    const double n = static_cast<double>(meanThrPerUe.size());
    if (s2 < 1e-30)
    {
        return 1.0;
    }
    return std::clamp((s * s) / (n * s2), 0.0, 1.0);
}

void
EnsureParentDir(const std::string& filepath)
{
    namespace fs = std::filesystem;
    const fs::path p(filepath);
    if (p.has_parent_path() && !p.parent_path().empty())
    {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
    }
}

} // namespace

NS_LOG_COMPONENT_DEFINE("SixGAbstractNetworkSimulator");

SixGAbstractNetworkSimulator::SixGAbstractNetworkSimulator(SixGSimulationConfig cfg,
                                                         NrCybertwinController* controller)
    : m_cfg(std::move(cfg)),
      m_controller(controller),
      m_u01(CreateObject<UniformRandomVariable>()),
      m_uRange(CreateObject<UniformRandomVariable>()),
      m_normal(CreateObject<NormalRandomVariable>()),
      m_exp(CreateObject<ExponentialRandomVariable>())
{
    m_u01->SetAttribute("Min", DoubleValue(0.0));
    m_u01->SetAttribute("Max", DoubleValue(1.0));
    m_normal->SetAttribute("Mean", DoubleValue(0.0));
    m_normal->SetAttribute("Variance", DoubleValue(1.0));
    m_exp->SetAttribute("Mean", DoubleValue(1.0));

    int64_t s = static_cast<int64_t>(m_cfg.seed);
    m_u01->SetStream(static_cast<uint64_t>(s));
    m_uRange->SetStream(static_cast<uint64_t>(s + 1));
    m_normal->SetStream(static_cast<uint64_t>(s + 2));
    m_exp->SetStream(static_cast<uint64_t>(s + 3));
    m_stream = s + 4;
    m_mobility.SetStream(m_stream);

    InitBaseStations();
    InitUes();
    m_mobility.SetConfig(&m_cfg);
    if (m_controller)
    {
        // Critical: controller must mutate the scheduler used by this simulator instance.
        m_controller->SetScheduler(&m_cfg.scheduler);
    }
}

SixGAbstractNetworkSimulator::~SixGAbstractNetworkSimulator()
{
    StopWallHeartbeat();
}

void
SixGAbstractNetworkSimulator::SetCalibration(const std::map<std::string, double>& thrRef,
                                           const std::map<std::string, double>& latRef)
{
    m_calibThr = thrRef;
    m_calibLat = latRef;
    if (m_controller)
    {
        m_controller->SetCalibrationMaps(thrRef, latRef);
    }
}

SixGSimulationConfig&
SixGAbstractNetworkSimulator::GetConfig()
{
    return m_cfg;
}

const SixGSimulationConfig&
SixGAbstractNetworkSimulator::GetConfig() const
{
    return m_cfg;
}

const std::deque<SixGMetricSample>&
SixGAbstractNetworkSimulator::GetMetrics() const
{
    return m_metrics;
}

void
SixGAbstractNetworkSimulator::InitBaseStations()
{
    const double w = m_cfg.areaWidthM;
    const double h = m_cfg.areaHeightM;
    m_bsPositions = {{w * 0.25, h * 0.25, 0},
                     {w * 0.75, h * 0.25, 0},
                     {w * 0.25, h * 0.75, 0},
                     {w * 0.75, h * 0.75, 0}};
    const uint32_t n = std::min(m_cfg.numGnbs, static_cast<uint32_t>(m_bsPositions.size()));
    m_bsPositions.resize(std::max<uint32_t>(1, n));
}

void
SixGAbstractNetworkSimulator::InitUes()
{
    const std::vector<std::pair<std::string, double>> classProbs = {
        {"FeMBB", 0.25}, {"ERLLC", 0.20}, {"LDHMC", 0.20}, {"umMTC", 0.25}, {"ELPC", 0.10}};
    m_ues.resize(m_cfg.numUes);
    for (uint32_t uid = 0; uid < m_cfg.numUes; ++uid)
    {
        UeState& ue = m_ues[uid];
        ue.id = uid;
        const double r = m_u01->GetValue();
        double acc = 0.0;
        for (const auto& kv : classProbs)
        {
            acc += kv.second;
            if (r <= acc)
            {
                ue.ueType = kv.first;
                break;
            }
        }
        if (ue.ueType.empty())
        {
            ue.ueType = "FeMBB";
        }
        ue.position =
            Vector(m_uRange->GetValue(0, m_cfg.areaWidthM), m_uRange->GetValue(0, m_cfg.areaHeightM), 0);
        ue.mobilityModel = m_mobility.AssignMobilityModel(uid);
        ue.bsIndex = ConnectToBestBs(ue.position);
        ue.fembbBurstRemaining = 0;
        if (ue.ueType == "ELPC")
        {
            m_elpcEnergyJ[uid] = m_cfg.traffic.elpcEnergyBudgetMj / 1000.0;
        }
    }
}

uint32_t
SixGAbstractNetworkSimulator::ConnectToBestBs(const Vector& pos) const
{
    uint32_t best = 0;
    double bestD = std::numeric_limits<double>::infinity();
    for (uint32_t i = 0; i < m_bsPositions.size(); ++i)
    {
        const double d = std::hypot(pos.x - m_bsPositions[i].x, pos.y - m_bsPositions[i].y);
        if (d < bestD)
        {
            bestD = d;
            best = i;
        }
    }
    return best;
}

std::string
SixGAbstractNetworkSimulator::MobilityToString(SixGMobilityModel m)
{
    switch (m)
    {
    case SixGMobilityModel::STATIC:
        return "static";
    case SixGMobilityModel::RANDOM_WAYPOINT:
        return "random_waypoint";
    case SixGMobilityModel::RANDOM_WALK:
        return "random_walk";
    case SixGMobilityModel::MANHATTAN:
        return "manhattan";
    case SixGMobilityModel::RANDOM_DIRECTION:
        return "random_direction";
    default:
        return "static";
    }
}

void
SixGAbstractNetworkSimulator::ScheduleMobility()
{
    Simulator::Schedule(MilliSeconds(100), &SixGAbstractNetworkSimulator::OnMobilityTick, this);
}

void
SixGAbstractNetworkSimulator::OnMobilityTick()
{
    if (Simulator::Now() >= Seconds(m_cfg.simTimeS))
    {
        return;
    }
    for (UeState& ue : m_ues)
    {
        if (ue.mobilityModel != SixGMobilityModel::STATIC)
        {
            ue.position = m_mobility.UpdatePosition(ue.id, ue.mobilityModel, ue.position, 0.1);
            ue.bsIndex = ConnectToBestBs(ue.position);
        }
    }
    ScheduleMobility();
}

void
SixGAbstractNetworkSimulator::ScheduleControl()
{
    const double iv = m_cfg.scheduler.controlIntervalMs / 1000.0;
    Simulator::Schedule(Seconds(iv), &SixGAbstractNetworkSimulator::OnControlTick, this);
}

void
SixGAbstractNetworkSimulator::OnApplyDelayedControl()
{
    if (m_controller)
    {
        m_controller->ApplyActions(m_pendingActions, nullptr);
        if (!m_cfg.controllerTrace)
        {
            return;
        }
        std::ostringstream post;
        post << "[CTRL] t=" << std::fixed << std::setprecision(3) << Simulator::Now().GetSeconds()
             << " post-apply(delayed) alloc={";
        bool first = true;
        for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
        {
            const std::string cls(cp);
            if (!first)
            {
                post << ", ";
            }
            first = false;
            post << cls << ":" << std::setprecision(4) << m_cfg.scheduler.allocFrac[cls];
        }
        post << "} mcsFloor={";
        first = true;
        for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
        {
            const std::string cls(cp);
            if (!first)
            {
                post << ", ";
            }
            first = false;
            post << cls << ":" << m_cfg.scheduler.mcsFloor[cls];
        }
        post << "}";
        std::cerr << post.str() << "\n";
    }
}

void
SixGAbstractNetworkSimulator::OnControlTick()
{
    if (Simulator::Now() >= Seconds(m_cfg.simTimeS))
    {
        return;
    }
    if (Simulator::Now() >= Seconds(m_cfg.warmupTimeS))
    {
        SixGTelemetrySnapshot tel = NrSatisfactionScorer::Collect(Simulator::Now().GetSeconds(),
                                                                  m_cfg.scheduler,
                                                                  m_metrics,
                                                                  m_calibThr,
                                                                  m_calibLat);
        std::map<uint32_t, uint32_t> bsLoadCount;
        for (const auto& ue : m_ues)
        {
            bsLoadCount[ue.bsIndex]++;
        }
        std::map<std::string, double> speedSum;
        std::map<std::string, double> loadSum;
        std::map<std::string, double> energySum;
        std::map<std::string, double> perClassCount;
        const double energyBudgetJ = std::max(1e-6, m_cfg.traffic.elpcEnergyBudgetMj / 1000.0);
        const double totalUes = std::max(1.0, static_cast<double>(m_ues.size()));
        for (const auto& ue : m_ues)
        {
            const std::string& cls = ue.ueType;
            perClassCount[cls] += 1.0;
            speedSum[cls] += m_mobility.GetSpeed(ue.id);
            loadSum[cls] += static_cast<double>(bsLoadCount[ue.bsIndex]) / totalUes;
            const double ratio = std::clamp(ue.energyConsumedJ / energyBudgetJ, 0.0, 1.0);
            energySum[cls] += ratio;
        }
        for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
        {
            const std::string cls(cp);
            const double n = std::max(1.0, perClassCount[cls]);
            tel.speedMps[cls] = speedSum[cls] / n;
            tel.loadRatio[cls] = std::clamp(loadSum[cls] / n, 0.0, 1.0);
            tel.energyRatio[cls] = std::clamp(energySum[cls] / n, 0.0, 1.0);
        }
        if (!m_controller)
        {
            if (m_cfg.controllerTrace)
            {
                std::ostringstream os;
                os << "[CTRL] t=" << std::fixed << std::setprecision(3)
                   << Simulator::Now().GetSeconds() << " mode=Baseline fired=0";
                os << " sat={";
                bool first = true;
                for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
                {
                    const std::string cls(cp);
                    if (!first)
                    {
                        os << ", ";
                    }
                    first = false;
                    os << cls << ":" << std::setprecision(3) << tel.satisfaction[cls];
                }
                os << "}";
                std::cerr << os.str() << "\n";
            }
            ScheduleControl();
            return;
        }
        m_pendingActions = m_controller->ComputeActions(tel);
        if (m_cfg.controllerTrace)
        {
            std::ostringstream os;
            os << "[CTRL] t=" << std::fixed << std::setprecision(3) << Simulator::Now().GetSeconds()
               << " mode=" << m_controller->GetName() << " fired=" << m_pendingActions.firedRules.size();
            os << " sat={";
            bool first = true;
            for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
            {
                const std::string cls(cp);
                if (!first)
                {
                    os << ", ";
                }
                first = false;
                os << cls << ":" << std::setprecision(3) << tel.satisfaction[cls];
            }
            os << "} dAlloc={";
            first = true;
            for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
            {
                const std::string cls(cp);
                const double d = m_pendingActions.allocFracDelta.count(cls)
                                     ? m_pendingActions.allocFracDelta.at(cls)
                                     : 0.0;
                if (!first)
                {
                    os << ", ";
                }
                first = false;
                os << cls << ":" << std::setprecision(4) << d;
            }
            os << "} dMcs={";
            first = true;
            for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
            {
                const std::string cls(cp);
                const int d = m_pendingActions.mcsFloorDelta.count(cls)
                                  ? m_pendingActions.mcsFloorDelta.at(cls)
                                  : 0;
                if (!first)
                {
                    os << ", ";
                }
                first = false;
                os << cls << ":" << d;
            }
            os << "}";
            if (!m_pendingActions.firedRules.empty())
            {
                os << " rules=[";
                for (size_t i = 0; i < m_pendingActions.firedRules.size(); ++i)
                {
                    if (i > 0)
                    {
                        os << " | ";
                    }
                    os << m_pendingActions.firedRules[i];
                }
                os << "]";
            }
            std::cerr << os.str() << "\n";
        }
        const double delayS = m_cfg.scheduler.controlProcessingDelayMs / 1000.0;
        if (delayS > 1e-9)
        {
            Simulator::Schedule(Seconds(delayS),
                                &SixGAbstractNetworkSimulator::OnApplyDelayedControl,
                                this);
        }
        else
        {
            m_controller->ApplyActions(m_pendingActions, &tel);
            if (m_cfg.controllerTrace)
            {
                std::ostringstream post;
                post << "[CTRL] t=" << std::fixed << std::setprecision(3) << Simulator::Now().GetSeconds()
                     << " post-apply alloc={";
                bool first = true;
                for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
                {
                    const std::string cls(cp);
                    if (!first)
                    {
                        post << ", ";
                    }
                    first = false;
                    post << cls << ":" << std::setprecision(4) << m_cfg.scheduler.allocFrac[cls];
                }
                post << "} mcsFloor={";
                first = true;
                for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
                {
                    const std::string cls(cp);
                    if (!first)
                    {
                        post << ", ";
                    }
                    first = false;
                    post << cls << ":" << m_cfg.scheduler.mcsFloor[cls];
                }
                post << "}";
                std::cerr << post.str() << "\n";
            }
        }
    }
    ScheduleControl();
}

static std::pair<int, int>
PacketSizeRange(const std::string& t)
{
    if (t == "FeMBB")
    {
        return {500000, 1500000};
    }
    if (t == "ERLLC")
    {
        return {32, 256};
    }
    if (t == "LDHMC")
    {
        return {100000, 500000};
    }
    if (t == "umMTC")
    {
        return {32, 512};
    }
    if (t == "ELPC")
    {
        return {64, 1024};
    }
    return {128, 1024};
}

void
SixGAbstractNetworkSimulator::ScheduleUeTraffic(uint32_t ueId)
{
    Simulator::Schedule(Seconds(0), &SixGAbstractNetworkSimulator::OnUeTrafficTick, this, ueId);
}

void
SixGAbstractNetworkSimulator::OnUeTrafficTick(uint32_t ueId)
{
    if (Simulator::Now() >= Seconds(m_cfg.simTimeS))
    {
        return;
    }
    UeState& ue = m_ues[ueId];
    const auto psz = PacketSizeRange(ue.ueType);
    int packetSize = m_uRange->GetInteger(psz.first, psz.second);

    if (ue.ueType == "FeMBB")
    {
        if (ue.fembbBurstRemaining == 0)
        {
            ue.fembbBurstRemaining = static_cast<uint32_t>(m_uRange->GetInteger(10, 30));
        }
        TransmitPacket(ueId, packetSize);
        ue.fembbBurstRemaining--;
        if (ue.fembbBurstRemaining > 0)
        {
            Simulator::Schedule(Seconds(m_uRange->GetValue(0.001, 0.005)),
                                &SixGAbstractNetworkSimulator::OnUeTrafficTick,
                                this,
                                ueId);
        }
        else
        {
            Simulator::Schedule(Seconds(m_uRange->GetValue(5, 15)),
                                &SixGAbstractNetworkSimulator::OnUeTrafficTick,
                                this,
                                ueId);
        }
        return;
    }

    if (ue.ueType == "ERLLC")
    {
        const uint32_t batch = std::max(1u, m_cfg.traffic.erllcPacketsPerTick);
        const double ms = std::max(0.05, m_cfg.traffic.erllcInterPacketMs);
        for (uint32_t k = 0; k < batch; ++k)
        {
            const int ps = m_uRange->GetInteger(psz.first, psz.second);
            TransmitPacket(ueId, ps);
        }
        const Time next =
            NanoSeconds(static_cast<int64_t>(ms * static_cast<double>(batch) * 1e6));
        Simulator::Schedule(next, &SixGAbstractNetworkSimulator::OnUeTrafficTick, this, ueId);
        return;
    }

    TransmitPacket(ueId, packetSize);

    Time next;
    if (ue.ueType == "LDHMC")
    {
        next = MilliSeconds(10);
    }
    else
    {
        const double base = 60.0 + m_uRange->GetValue(-18, 18);
        next = Seconds(std::max(5.0, base));
    }
    Simulator::Schedule(next, &SixGAbstractNetworkSimulator::OnUeTrafficTick, this, ueId);
}

double
SixGAbstractNetworkSimulator::CalculateSinr(UeState& ue) const
{
    const Vector& p = ue.position;
    const Vector& sp = m_bsPositions[ue.bsIndex];
    const double d = std::max(std::hypot(p.x - sp.x, p.y - sp.y), 1.0);
    const bool isLos = m_u01->GetValue() < TelecomUtils::GetLosProbability(d, m_cfg.radio.channelModel);

    double plDb = TelecomUtils::Calculate3gppPathLoss(
        d,
        m_cfg.radio.carrierFrequencyHz,
        m_cfg.radio.channelModel,
        isLos);
    const double shadowDb = m_normal->GetValue() * m_cfg.radio.shadowingStdDb;

    double fadingLin;
    if (isLos)
    {
        const double k = 10.0;
        const double mean = std::sqrt(k / (k + 1.0));
        const double sc = std::sqrt(1.0 / (k + 1.0));
        const double n1 = m_normal->GetValue();
        const double n2 = m_normal->GetValue();
        const double zr = mean + sc * n1;
        const double zi = sc * n2;
        fadingLin = zr * zr + zi * zi;
    }
    else
    {
        fadingLin = m_exp->GetValue();
    }
    const double fadingDb = TelecomUtils::LinearToDb(std::max(fadingLin, 1e-10));

    if (ue.ueType == "umMTC" || ue.ueType == "ELPC")
    {
        plDb += 3.0;
    }
    if (ue.mobilityModel != SixGMobilityModel::STATIC)
    {
        plDb += std::min(3.0, m_mobility.GetSpeed(ue.id) * 0.3);
    }

    const double bfDb = TelecomUtils::CalculateBeamformingGain(static_cast<int>(m_cfg.radio.gnbAntennas),
                                                              static_cast<int>(m_cfg.radio.ueAntennas),
                                                              "txrx");
    const double txPowerDbm = 46.0;
    const double rxPower = txPowerDbm - plDb + shadowDb + fadingDb + bfDb - m_cfg.radio.feederLossDb;

    double interfLin = 0.0;
    for (uint32_t bi = 0; bi < m_bsPositions.size(); ++bi)
    {
        if (bi == ue.bsIndex)
        {
            continue;
        }
        const Vector& bp = m_bsPositions[bi];
        const double di = std::max(std::hypot(p.x - bp.x, p.y - bp.y), 1.0);
        const bool ilos = m_u01->GetValue() < 0.5;
        const double plI = TelecomUtils::Calculate3gppPathLoss(
            di,
            m_cfg.radio.carrierFrequencyHz,
            m_cfg.radio.channelModel,
            ilos);
        const double sh = m_normal->GetValue() * 6.0;
        const double rxI = txPowerDbm - plI + sh - m_cfg.radio.feederLossDb;
        interfLin += TelecomUtils::DbToLinear(rxI) * 0.1;
    }

    const double noise =
        TelecomUtils::DbToLinear(-174.0 + m_cfg.radio.noiseFigureDb) * m_cfg.radio.bandwidthHz;
    const double sinrDb =
        TelecomUtils::LinearToDb(TelecomUtils::DbToLinear(rxPower) / (interfLin + noise));
    return std::clamp(sinrDb, -20.0, 30.0);
}

void
SixGAbstractNetworkSimulator::TransmitPacket(uint32_t ueId, int packetSizeBytes)
{
    UeState& ue = m_ues[ueId];
    ue.sinrDb = CalculateSinr(ue);
    SixGSchedulerConfig& sch = m_cfg.scheduler;
    const int mcsFloor = sch.mcsFloor.count(ue.ueType) ? sch.mcsFloor.at(ue.ueType) : 0;
    const int mcsMax = sch.mcsMax.count(ue.ueType) ? sch.mcsMax.at(ue.ueType) : 28;
    const int mcs = TelecomUtils::SelectMcs(ue.sinrDb, mcsFloor, mcsMax);
    const int layers = sch.layerCap.count(ue.ueType) ? sch.layerCap.at(ue.ueType) : 2;
    const double allocFrac = sch.allocFrac.count(ue.ueType) ? sch.allocFrac.at(ue.ueType) : 0.2;

    ue.ber = TelecomUtils::SinrToBler(ue.sinrDb, mcs, packetSizeBytes);
    ue.throughputMbps = std::max(
        0.001,
        TelecomUtils::SinrToThroughputMbps(ue.sinrDb, m_cfg.radio.bandwidthHz, layers, allocFrac, mcs));

    const double txTimeS =
        std::min(5.0, (static_cast<double>(packetSizeBytes) * 8.0) /
                         std::max(ue.throughputMbps * 1e6, 1e-9));

    const int maxRetx = sch.harqMaxRetx.count(ue.ueType) ? sch.harqMaxRetx.at(ue.ueType) : 3;
    int retx = 0;
    bool success = false;
    double curBer = ue.ber;
    ue.packetsSent++;
    while (retx <= maxRetx)
    {
        if (m_u01->GetValue() > curBer)
        {
            success = true;
            ue.packetsReceived++;
            break;
        }
        retx++;
        ue.retransmissions++;
        curBer *= 0.5;
    }

    ue.latencyMs = txTimeS * 1000.0 +
                   retx * static_cast<double>(sch.harqRttMs.count(ue.ueType) ? sch.harqRttMs.at(ue.ueType) : 8);

    const double nowS = Simulator::Now().GetSeconds();
    if (nowS >= m_cfg.warmupTimeS && !ue.energyWarmupBaselineDone)
    {
        ue.energyJAtWarmupStart = ue.energyConsumedJ;
        ue.energyWarmupBaselineDone = true;
    }

    double dE = 0.0;
    if (ue.ueType != "umMTC" && ue.ueType != "ELPC")
    {
        dE = 0.2 * txTimeS;
    }
    else if (ue.ueType == "umMTC")
    {
        dE = 0.05 * txTimeS;
    }
    else
    {
        dE = 0.01 * txTimeS;
    }
    ue.energyConsumedJ += dE;

    if (nowS >= m_cfg.warmupTimeS)
    {
        const uint32_t stride = std::max(1u, m_cfg.metricsRecordStride);
        bool store = true;
        if (stride > 1u)
        {
            ++ue.metricsStrideCounter;
            // Always keep the first post-warmup sample per UE so sparse classes (umMTC/ELPC ~60 s
            // spacing) are not silenced until 25+ packets arrive.
            store = (ue.metricsStrideCounter == 1u) || ((ue.metricsStrideCounter % stride) == 0u);
        }
        if (store)
        {
            SixGMetricSample row;
            row.time = nowS;
            row.ueId = ueId;
            row.ueType = ue.ueType;
            row.mobilityModel = MobilityToString(ue.mobilityModel);
            row.bsIndex = ue.bsIndex;
            row.packetSizeBytes = packetSizeBytes;
            row.sinrDb = ue.sinrDb;
            row.throughputMbps = ue.throughputMbps;
            row.latencyMs = ue.latencyMs;
            row.ber = ue.ber;
            row.pdr = static_cast<double>(ue.packetsReceived) /
                      static_cast<double>(std::max<uint64_t>(1, ue.packetsSent));
            row.energyPacketJ = dE;
            row.energyCumulativeJ = ue.energyConsumedJ;
            m_metrics.push_back(row);
            constexpr size_t kMaxMetrics = 500000;
            while (m_metrics.size() > kMaxMetrics)
            {
                m_metrics.pop_front();
            }
        }
    }

    (void)success;
}

void
SixGAbstractNetworkSimulator::StartWallHeartbeat()
{
    if (!m_cfg.showProgressBar)
    {
        return;
    }
    StopWallHeartbeat();
    m_lastProgressSimS.store(0.0, std::memory_order_relaxed);
    m_wallHalt.store(false, std::memory_order_relaxed);
    m_wallThread = std::thread([this]() {
        using namespace std::chrono_literals;
        while (!m_wallHalt.load(std::memory_order_relaxed))
        {
            std::this_thread::sleep_for(2s);
            if (m_wallHalt.load(std::memory_order_relaxed))
            {
                break;
            }
            const double ls = m_lastProgressSimS.load(std::memory_order_relaxed);
            const double total = m_cfg.simTimeS;
            std::cerr << "\n[heartbeat] wall-clock: DES still running (last progress bar: " << std::fixed
                      << std::setprecision(1) << ls << " s simulated / " << total
                      << " s). The bar only jumps on simulated time; between updates the simulator may "
                         "process millions of packet events (ERLLC @ 1 ms × many UEs). "
                         "Try --erllcMs=5 --erllcBatch=10 --metricsStride=20, fewer --numUes, or larger "
                         "--progressIv.\n"
                      << std::flush;
        }
    });
}

void
SixGAbstractNetworkSimulator::StopWallHeartbeat()
{
    m_wallHalt.store(true, std::memory_order_relaxed);
    if (m_wallThread.joinable())
    {
        m_wallThread.join();
    }
}

void
SixGAbstractNetworkSimulator::PrintProgressLine(double nowS, double totalS, int barWidth)
{
    const double f = (totalS > 0.0) ? std::min(1.0, std::max(0.0, nowS / totalS)) : 1.0;
    int filled = static_cast<int>(f * barWidth + 1e-9);
    filled = std::clamp(filled, 0, barWidth);
    std::cerr << "\rSimulating |" << std::string(static_cast<size_t>(filled), '=')
               << std::string(static_cast<size_t>(barWidth - filled), ' ') << "| "
               << static_cast<int>(f * 100.0 + 0.5) << "%  " << std::fixed << std::setprecision(1) << nowS
               << " s / " << totalS << " s" << std::flush;
}

void
SixGAbstractNetworkSimulator::ScheduleProgress()
{
    if (!m_cfg.showProgressBar || m_cfg.simTimeS <= 0.0)
    {
        return;
    }
    Simulator::Schedule(Seconds(0.0), &SixGAbstractNetworkSimulator::OnProgressTick, this);
}

void
SixGAbstractNetworkSimulator::OnProgressTick()
{
    if (!m_cfg.showProgressBar)
    {
        return;
    }
    const double total = m_cfg.simTimeS;
    double now = Simulator::Now().GetSeconds();
    if (now > total)
    {
        now = total;
    }
    m_lastProgressSimS.store(now, std::memory_order_relaxed);
    PrintProgressLine(now, total);
    const double iv = std::max(0.05, m_cfg.progressBarIntervalS);
    if (now + 1e-9 >= total)
    {
        return;
    }
    const double nextT = std::min(now + iv, total);
    double step = nextT - now;
    if (step < 1e-6)
    {
        step = total - now;
    }
    if (step > 1e-9)
    {
        Simulator::Schedule(Seconds(step), &SixGAbstractNetworkSimulator::OnProgressTick, this);
    }
}

void
SixGAbstractNetworkSimulator::Run()
{
    NS_LOG_INFO("Abstract 6G cybertwin run "
                << (m_controller ? m_controller->GetName() : std::string("Baseline")));

    if (m_cfg.scheduler.controlProcessingDelayMs >= m_cfg.scheduler.controlIntervalMs - 1e-6)
    {
        std::cerr << "Warning: controlProcessingDelayMs (" << m_cfg.scheduler.controlProcessingDelayMs
                  << ") should be well below controlIntervalMs (" << m_cfg.scheduler.controlIntervalMs
                  << ") to avoid overlapping delayed actuations.\n";
    }

    Simulator::Stop(Seconds(m_cfg.simTimeS));
    ScheduleMobility();
    for (uint32_t i = 0; i < m_ues.size(); ++i)
    {
        ScheduleUeTraffic(i);
    }
    ScheduleControl();
    ScheduleProgress();
    StartWallHeartbeat();
    Simulator::Run();
    StopWallHeartbeat();
    if (m_cfg.showProgressBar)
    {
        m_lastProgressSimS.store(m_cfg.simTimeS, std::memory_order_relaxed);
        PrintProgressLine(m_cfg.simTimeS, m_cfg.simTimeS);
        std::cerr << "\n" << std::flush;
    }
    Simulator::Destroy();
}

void
SixGAbstractNetworkSimulator::ExportMeanServiceKpis(std::map<std::string, double>& thrMbps,
                                                     std::map<std::string, double>& latMs) const
{
    thrMbps.clear();
    latMs.clear();
    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string ut(cp);
        double sumThr = 0.0;
        double sumLat = 0.0;
        size_t n = 0;
        for (const auto& row : m_metrics)
        {
            if (row.ueType != ut)
            {
                continue;
            }
            sumThr += row.throughputMbps;
            sumLat += row.latencyMs;
            n++;
        }
        if (n > 0)
        {
            thrMbps[ut] = sumThr / static_cast<double>(n);
            latMs[ut] = sumLat / static_cast<double>(n);
        }
        else
        {
            thrMbps[ut] = 0.0;
            latMs[ut] = m_cfg.scheduler.latencyTargetMs.count(ut) ? m_cfg.scheduler.latencyTargetMs.at(ut)
                                                                  : 10.0;
        }
    }
}

void
SixGAbstractNetworkSimulator::PrintSummary(std::ostream& os) const
{
    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string ut(cp);
        double sumThr = 0.0;
        double sumLat = 0.0;
        double sumSinr = 0.0;
        double sumPdr = 0.0;
        size_t n = 0;
        std::vector<double> latv;
        for (const auto& row : m_metrics)
        {
            if (row.ueType != ut || row.time < m_cfg.warmupTimeS)
            {
                continue;
            }
            sumThr += row.throughputMbps;
            sumLat += row.latencyMs;
            sumSinr += row.sinrDb;
            sumPdr += row.pdr;
            latv.push_back(row.latencyMs);
            n++;
        }
        uint32_t nUes = 0;
        uint32_t nUesPostWarmActive = 0;
        double postWarmSumEnergyJ = 0.0;
        for (const auto& ue : m_ues)
        {
            if (ue.ueType != ut)
            {
                continue;
            }
            nUes++;
            if (ue.energyWarmupBaselineDone)
            {
                nUesPostWarmActive++;
                postWarmSumEnergyJ += std::max(0.0, ue.energyConsumedJ - ue.energyJAtWarmupStart);
            }
        }
        const double postDurS = std::max(1e-9, m_cfg.simTimeS - m_cfg.warmupTimeS);
        const double avgPowPerUeW =
            (nUesPostWarmActive > 0)
                ? (postWarmSumEnergyJ / static_cast<double>(nUesPostWarmActive) / postDurS)
                : 0.0;

        os << std::fixed << std::setprecision(3);
        os << ut << " n=" << n;
        if (n > 0)
        {
            os << " avgThrMbps=" << (sumThr / n) << " avgLatMs=" << (sumLat / n)
               << " avgSinrDb=" << (sumSinr / n) << " avgPdr=" << (sumPdr / n);
        }
        else
        {
            os << " (no throughput samples)";
        }
        os << " nUes=" << nUes << " nUesPostWarm=" << nUesPostWarmActive << " postWarmSumEnergyJ="
           << postWarmSumEnergyJ << " postWarmAvgPowWUe=" << avgPowPerUeW << "\n";
    }
}

bool
SixGAbstractNetworkSimulator::WriteMetricsCsv(const std::string& path) const
{
    if (path.empty())
    {
        return false;
    }
    EnsureParentDir(path);
    std::ofstream out(path);
    if (!out)
    {
        return false;
    }
    out << "time,ue_id,ue_type,bs,mobility_model,packet_size_bytes,sinr_db,throughput_mbps,latency_ms,ber,pdr,"
           "energy_packet_j,energy_cumulative_j\n";
    out << std::fixed << std::setprecision(6);
    for (const auto& r : m_metrics)
    {
        if (r.time < m_cfg.warmupTimeS)
        {
            continue;
        }
        out << r.time << ',' << r.ueId << ',' << r.ueType << ",gNB_" << (r.bsIndex + 1) << ',' << r.mobilityModel
            << ',' << r.packetSizeBytes << ',' << r.sinrDb << ',' << r.throughputMbps << ',' << r.latencyMs << ','
            << r.ber << ',' << r.pdr << ',' << r.energyPacketJ << ',' << r.energyCumulativeJ << '\n';
    }
    return true;
}

bool
SixGAbstractNetworkSimulator::WriteSummaryCsv(const std::string& path) const
{
    if (path.empty())
    {
        return false;
    }
    EnsureParentDir(path);
    std::ofstream out(path);
    if (!out)
    {
        return false;
    }
    out << "traffic_type,n_samples,avg_throughput_mbps,avg_latency_ms,p50_latency_ms,p90_latency_ms,p99_latency_ms,"
           "avg_sinr_db,avg_pdr,n_ues,n_ues_post_warm_active,total_energy_j,post_warmup_sum_energy_j,"
           "post_warmup_avg_power_w_per_active_ue,sla_thr_violation_rate,sla_lat_violation_rate,"
           "jain_throughput_fairness,alloc_frac_end,satisfaction_sc\n";
    out << std::fixed << std::setprecision(6);

    const SixGTelemetrySnapshot endTel =
        NrSatisfactionScorer::Collect(m_cfg.simTimeS,
                                      m_cfg.scheduler,
                                      m_metrics,
                                      m_calibThr,
                                      m_calibLat);

    std::map<uint32_t, std::pair<double, size_t>> ueThrAgg;
    for (const auto& row : m_metrics)
    {
        if (row.time < m_cfg.warmupTimeS)
        {
            continue;
        }
        auto& pr = ueThrAgg[row.ueId];
        pr.first += row.throughputMbps;
        pr.second++;
    }
    std::vector<double> ueMeanThr;
    ueMeanThr.reserve(ueThrAgg.size());
    for (const auto& kv : ueThrAgg)
    {
        if (kv.second.second > 0)
        {
            ueMeanThr.push_back(kv.second.first / static_cast<double>(kv.second.second));
        }
    }
    const double jainFair = JainThroughputFairness(ueMeanThr);

    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string ut(cp);
        const double thrTarget = m_cfg.scheduler.throughputTargetMbps.count(ut)
                                     ? m_cfg.scheduler.throughputTargetMbps.at(ut)
                                     : 100.0;
        const double latTarget =
            m_cfg.scheduler.latencyTargetMs.count(ut) ? m_cfg.scheduler.latencyTargetMs.at(ut) : 10.0;
        const double allocEnd =
            m_cfg.scheduler.allocFrac.count(ut) ? m_cfg.scheduler.allocFrac.at(ut) : 0.0;
        double sumThr = 0.0;
        double sumLat = 0.0;
        double sumSinr = 0.0;
        double sumPdr = 0.0;
        size_t n = 0;
        size_t nThrViol = 0;
        size_t nLatViol = 0;
        std::vector<double> latv;
        for (const auto& row : m_metrics)
        {
            if (row.ueType != ut || row.time < m_cfg.warmupTimeS)
            {
                continue;
            }
            sumThr += row.throughputMbps;
            sumLat += row.latencyMs;
            sumSinr += row.sinrDb;
            sumPdr += row.pdr;
            latv.push_back(row.latencyMs);
            n++;
            if (row.throughputMbps < thrTarget - 1e-12)
            {
                nThrViol++;
            }
            if (row.latencyMs > latTarget + 1e-12)
            {
                nLatViol++;
            }
        }
        const double thrViolRate =
            (n > 0) ? (static_cast<double>(nThrViol) / static_cast<double>(n)) : 0.0;
        const double latViolRate =
            (n > 0) ? (static_cast<double>(nLatViol) / static_cast<double>(n)) : 0.0;
        uint32_t nUes = 0;
        uint32_t nUesPostWarmActive = 0;
        double totalEnergyJ = 0.0;
        double postWarmSumEnergyJ = 0.0;
        for (const auto& ue : m_ues)
        {
            if (ue.ueType != ut)
            {
                continue;
            }
            nUes++;
            totalEnergyJ += ue.energyConsumedJ;
            if (ue.energyWarmupBaselineDone)
            {
                nUesPostWarmActive++;
                postWarmSumEnergyJ += std::max(0.0, ue.energyConsumedJ - ue.energyJAtWarmupStart);
            }
        }
        const double postDurS = std::max(1e-9, m_cfg.simTimeS - m_cfg.warmupTimeS);
        const double avgPowPerUeW =
            (nUesPostWarmActive > 0)
                ? (postWarmSumEnergyJ / static_cast<double>(nUesPostWarmActive) / postDurS)
                : 0.0;
        const double satSc =
            endTel.satisfaction.count(ut) ? endTel.satisfaction.at(ut) : 0.0;

        out << ut << ',' << n << ',';
        if (n > 0)
        {
            out << (sumThr / static_cast<double>(n)) << ',' << (sumLat / static_cast<double>(n)) << ','
                << LatencyQuantile(latv, 0.50) << ',' << LatencyQuantile(latv, 0.90) << ','
                << LatencyQuantile(latv, 0.99) << ',' << (sumSinr / static_cast<double>(n)) << ','
                << (sumPdr / static_cast<double>(n)) << ',' << nUes << ',' << nUesPostWarmActive << ','
                << totalEnergyJ << ',' << postWarmSumEnergyJ << ',' << avgPowPerUeW << ','
                << thrViolRate << ',' << latViolRate << ',' << jainFair << ',' << allocEnd << ','
                << satSc << '\n';
        }
        else
        {
            out << "0,0,0,0,0,0,0," << nUes << ',' << nUesPostWarmActive << ',' << totalEnergyJ << ','
                << postWarmSumEnergyJ << ',' << avgPowPerUeW << ',' << thrViolRate << ',' << latViolRate
                << ',' << jainFair << ',' << allocEnd << ',' << satSc << '\n';
        }
    }
    return true;
}

} // namespace ns3
