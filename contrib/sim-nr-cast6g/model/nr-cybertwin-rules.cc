#include "nr-cybertwin-rules.h"

#include "ns3/double.h"
#include "ns3/log.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("SixGCybertwinRules");

double
TelecomUtils::DbToLinear(double db)
{
    return std::pow(10.0, db / 10.0);
}

double
TelecomUtils::LinearToDb(double lin)
{
    return 10.0 * std::log10(std::max(lin, 1e-30));
}

double
TelecomUtils::Calculate3gppPathLoss(double dM,
                                    double fcHz,
                                    const std::string& scenario,
                                    bool isLos,
                                    double heightUe,
                                    double heightBs)
{
    const double fcGhz = fcHz / 1e9;
    const double d3d = std::max(dM, 1.0);
    const double c = 3e8;
    const double dBp = 4 * heightBs * heightUe * fcHz / c;

    if (scenario == "UMa")
    {
        if (isLos)
        {
            if (d3d <= dBp)
            {
                return 28.0 + 22.0 * std::log10(d3d) + 20.0 * std::log10(fcGhz);
            }
            return 28.0 + 40.0 * std::log10(d3d) + 20.0 * std::log10(fcGhz) -
                   9.0 * std::log10(dBp * dBp + std::pow(heightBs - heightUe, 2));
        }
        const double plPrime =
            13.54 + 39.08 * std::log10(d3d) + 20.0 * std::log10(fcGhz) - 0.6 * (heightUe - 1.5);
        return std::max(plPrime,
                        Calculate3gppPathLoss(dM, fcHz, scenario, true, heightUe, heightBs));
    }
    if (scenario == "UMi")
    {
        if (isLos)
        {
            if (d3d <= dBp)
            {
                return 32.4 + 21.0 * std::log10(d3d) + 20.0 * std::log10(fcGhz);
            }
            return 32.4 + 40.0 * std::log10(d3d) + 20.0 * std::log10(fcGhz) -
                   9.5 * std::log10(dBp * dBp + std::pow(heightBs - heightUe, 2));
        }
        const double plPrime =
            35.3 * std::log10(d3d) + 22.4 + 21.3 * std::log10(fcGhz) - 0.3 * (heightUe - 1.5);
        return std::max(plPrime,
                        Calculate3gppPathLoss(dM, fcHz, scenario, true, heightUe, heightBs));
    }
    return 20.0 * std::log10(40.0 * M_PI * fcGhz * 1e9 / c) + 23.6 * std::log10(d3d);
}

double
TelecomUtils::GetLosProbability(double d2d, const std::string& scenario, double heightUe)
{
    if (scenario == "UMa")
    {
        if (d2d <= 18)
        {
            return 1.0;
        }
        const double cPrime =
            (heightUe <= 13) ? 0.0 : std::pow((heightUe - 13) / 10.0, 1.5);
        return (18 / d2d + std::exp(-d2d / 63) * (1 - 18 / d2d)) *
               (1 + cPrime * 5.0 / 4.0 * std::pow(d2d / 100.0, 3) * std::exp(-d2d / 150.0));
    }
    if (scenario == "UMi")
    {
        if (d2d <= 18)
        {
            return 1.0;
        }
        return 18 / d2d + std::exp(-d2d / 36) * (1 - 18 / d2d);
    }
    return 0.5;
}

double
TelecomUtils::SinrToBler(double sinrDb, int mcs, int packetSizeBytes)
{
    const double effectiveSinr = sinrDb - (mcs * 0.5);
    const double sizeFactor = std::log10(std::max(packetSizeBytes, 32)) / 5.0;
    double bler;
    if (effectiveSinr > 15)
    {
        bler = std::max(0.001, 0.01 * sizeFactor);
    }
    else if (effectiveSinr < -10)
    {
        bler = std::min(0.5, 0.3 * sizeFactor);
    }
    else
    {
        bler = std::exp(-effectiveSinr * 0.3) * sizeFactor * 0.1;
    }
    return std::max(0.001, std::min(0.3, bler));
}

double
TelecomUtils::SinrToThroughputMbps(double sinrDb,
                                 double bandwidthHz,
                                 int layers,
                                 double allocFrac,
                                 int mcs)
{
    int modOrder;
    double codeRate;
    if (mcs <= 9)
    {
        modOrder = 2;
        codeRate = (mcs + 1) / 10.0 * 0.5 + 0.5;
    }
    else if (mcs <= 16)
    {
        modOrder = 4;
        codeRate = (mcs - 9) / 7.0 * 0.4 + 0.6;
    }
    else if (mcs <= 22)
    {
        modOrder = 6;
        codeRate = (mcs - 16) / 6.0 * 0.3 + 0.7;
    }
    else if (mcs <= 27)
    {
        modOrder = 8;
        codeRate = (mcs - 22) / 5.0 * 0.25 + 0.75;
    }
    else
    {
        modOrder = 10;
        codeRate = (mcs - 27) / 3.0 * 0.2 + 0.8;
    }

    double spectralEfficiency = modOrder * codeRate;
    const double sinrLin = DbToLinear(sinrDb);
    const double maxSe = std::log2(1 + sinrLin * 0.8);
    spectralEfficiency = std::min(spectralEfficiency, maxSe);
    const double overhead = 0.86;
    const double throughput = spectralEfficiency * bandwidthHz * layers * allocFrac * overhead /
                              1e6;
    return std::max(0.001, throughput);
}

double
TelecomUtils::CalculateBeamformingGain(int txAntennas, int rxAntennas, const std::string& bfMode)
{
    double gainLinear;
    if (bfMode == "txrx")
    {
        gainLinear = std::min(txAntennas * rxAntennas, 256);
    }
    else
    {
        gainLinear = std::min(txAntennas, 64);
    }
    return 10.0 * std::log10(std::max(gainLinear, 1.0));
}

int
TelecomUtils::SelectMcs(double sinrDb, int floor, int ceiling)
{
    int mcs = 0;
    if (sinrDb < -6.5)
    {
        mcs = 0;
    }
    else if (sinrDb < -4)
    {
        mcs = 2;
    }
    else if (sinrDb < -2)
    {
        mcs = 4;
    }
    else if (sinrDb < 1)
    {
        mcs = 6;
    }
    else if (sinrDb < 3)
    {
        mcs = 8;
    }
    else if (sinrDb < 6)
    {
        mcs = 10;
    }
    else if (sinrDb < 9)
    {
        mcs = 12;
    }
    else if (sinrDb < 12)
    {
        mcs = 14;
    }
    else if (sinrDb < 15)
    {
        mcs = 16;
    }
    else if (sinrDb < 18)
    {
        mcs = 18;
    }
    else if (sinrDb < 21)
    {
        mcs = 20;
    }
    else if (sinrDb < 24)
    {
        mcs = 22;
    }
    else if (sinrDb < 27)
    {
        mcs = 24;
    }
    else if (sinrDb < 30)
    {
        mcs = 26;
    }
    else
    {
        mcs = 28;
    }
    return std::clamp(mcs, floor, ceiling);
}

// --- Mobility ---

SixGMobilityManager::SixGMobilityManager()
    : m_uniform(CreateObject<UniformRandomVariable>()),
      m_uniform01(CreateObject<UniformRandomVariable>())
{
    m_uniform01->SetAttribute("Min", DoubleValue(0.0));
    m_uniform01->SetAttribute("Max", DoubleValue(1.0));
}

void
SixGMobilityManager::SetConfig(const SixGSimulationConfig* cfg)
{
    m_cfg = cfg;
    m_manhattanIntersections.clear();
    if (!m_cfg)
    {
        return;
    }
    const int bs = static_cast<int>(m_cfg->mobility.manhattanBlockSizeM);
    for (int x = 0; x < static_cast<int>(m_cfg->areaWidthM); x += bs)
    {
        for (int y = 0; y < static_cast<int>(m_cfg->areaHeightM); y += bs)
        {
            m_manhattanIntersections.insert({x, y});
        }
    }
}

void
SixGMobilityManager::SetStream(int64_t stream)
{
    m_uniform->SetStream(static_cast<uint64_t>(stream));
    m_uniform01->SetStream(static_cast<uint64_t>(stream + 1));
}

SixGMobilityModel
SixGMobilityManager::AssignMobilityModel(uint32_t /* ueId */)
{
    if (!m_cfg)
    {
        return SixGMobilityModel::STATIC;
    }
    double r = m_uniform01->GetValue();
    double acc = 0.0;
    for (const auto& kv : m_cfg->mobility.mobilityMix)
    {
        acc += kv.second;
        if (r <= acc)
        {
            if (kv.first == "static")
            {
                return SixGMobilityModel::STATIC;
            }
            if (kv.first == "random_waypoint")
            {
                return SixGMobilityModel::RANDOM_WAYPOINT;
            }
            if (kv.first == "random_walk")
            {
                return SixGMobilityModel::RANDOM_WALK;
            }
            if (kv.first == "manhattan")
            {
                return SixGMobilityModel::MANHATTAN;
            }
            if (kv.first == "random_direction")
            {
                return SixGMobilityModel::RANDOM_DIRECTION;
            }
        }
    }
    return SixGMobilityModel::STATIC;
}

double
SixGMobilityManager::GetSpeed(uint32_t ueId) const
{
    auto it = m_mobilityStates.find(ueId);
    if (it == m_mobilityStates.end())
    {
        return 0.0;
    }
    return it->second.speed;
}

Vector
SixGMobilityManager::ClipToBoundary(const Vector& pos, bool bounce) const
{
    if (!m_cfg)
    {
        return pos;
    }
    const double buf = m_cfg->mobility.boundaryBufferM;
    const double xMin = buf;
    const double xMax = m_cfg->areaWidthM - buf;
    const double yMin = buf;
    const double yMax = m_cfg->areaHeightM - buf;
    Vector p = pos;
    if (bounce)
    {
        if (p.x < xMin)
        {
            p.x = xMin + (xMin - p.x);
        }
        else if (p.x > xMax)
        {
            p.x = xMax - (p.x - xMax);
        }
        if (p.y < yMin)
        {
            p.y = yMin + (yMin - p.y);
        }
        else if (p.y > yMax)
        {
            p.y = yMax - (p.y - yMax);
        }
    }
    p.x = std::clamp(p.x, xMin, xMax);
    p.y = std::clamp(p.y, yMin, yMax);
    p.z = 0;
    return p;
}

Vector
SixGMobilityManager::UpdateRandomWaypoint(uint32_t ueId,
                                          UeMobState& state,
                                          const Vector& pos,
                                          double dt)
{
    if (m_waypointTargets.find(ueId) == m_waypointTargets.end() || state.state == "paused")
    {
        if (state.pauseUntil <= 0.0)
        {
            m_waypointTargets[ueId] =
                Vector(m_uniform->GetValue(0, m_cfg->areaWidthM),
                       m_uniform->GetValue(0, m_cfg->areaHeightM),
                       0);
            state.state = "moving";
            state.speed = m_uniform->GetValue(m_cfg->mobility.minSpeedMps, m_cfg->mobility.maxSpeedMps);
        }
        else
        {
            state.pauseUntil -= dt;
            return pos;
        }
    }
    const Vector target = m_waypointTargets[ueId];
    Vector direction = target - pos;
    const double distance = std::hypot(direction.x, direction.y);
    if (distance < 1.0)
    {
        state.state = "paused";
        state.pauseUntil = m_cfg->mobility.pauseTimeS;
        return pos;
    }
    direction.x /= distance;
    direction.y /= distance;
    const double step = state.speed * dt;
    Vector newPos = (step >= distance) ? target : pos + direction * step;
    return ClipToBoundary(newPos, false);
}

Vector
SixGMobilityManager::UpdateRandomWalk(uint32_t ueId, UeMobState& state, const Vector& pos, double dt)
{
    if (m_directionVectors.find(ueId) == m_directionVectors.end() || m_uniform01->GetValue() < 0.1)
    {
        const double angle = m_uniform->GetValue(0, 2 * M_PI);
        m_directionVectors[ueId] = Vector(std::cos(angle), std::sin(angle), 0);
    }
    const Vector& d = m_directionVectors[ueId];
    Vector newPos = pos + d * static_cast<float>(state.speed * dt);
    return ClipToBoundary(newPos, true);
}

Vector
SixGMobilityManager::UpdateManhattan(uint32_t ueId, UeMobState& state, const Vector& pos, double dt)
{
    if (m_manhattanDirections.find(ueId) == m_manhattanDirections.end())
    {
        m_manhattanDirections[ueId] = static_cast<int>(m_uniform->GetInteger(0, 3));
    }
    bool atIntersection = false;
    for (const auto& ij : m_manhattanIntersections)
    {
        if (std::abs(pos.x - ij.first) < 5 && std::abs(pos.y - ij.second) < 5)
        {
            atIntersection = true;
            break;
        }
    }
    if (atIntersection && m_uniform01->GetValue() < m_cfg->mobility.manhattanTurnProbability)
    {
        int cur = m_manhattanDirections[ueId];
        if (cur == 0 || cur == 2)
        {
            m_manhattanDirections[ueId] = (m_uniform01->GetValue() < 0.5) ? 1 : 3;
        }
        else
        {
            m_manhattanDirections[ueId] = (m_uniform01->GetValue() < 0.5) ? 0 : 2;
        }
    }
    static const std::array<Vector, 4> dirMap{Vector{1, 0, 0}, Vector{0, 1, 0}, Vector{-1, 0, 0}, Vector{0, -1, 0}};
    const int dir = m_manhattanDirections[ueId];
    Vector newPos = pos + dirMap[dir] * static_cast<float>(state.speed * dt);
    return ClipToBoundary(newPos, true);
}

Vector
SixGMobilityManager::UpdateRandomDirection(uint32_t ueId,
                                           UeMobState& state,
                                           const Vector& pos,
                                           double dt)
{
    if (m_directionVectors.find(ueId) == m_directionVectors.end())
    {
        const double angle = m_uniform->GetValue(0, 2 * M_PI);
        m_directionVectors[ueId] = Vector(std::cos(angle), std::sin(angle), 0);
    }
    Vector newPos = pos + m_directionVectors[ueId] * static_cast<float>(state.speed * dt);
    if (!(newPos.x > 0 && newPos.x < m_cfg->areaWidthM && newPos.y > 0 && newPos.y < m_cfg->areaHeightM))
    {
        const double angle = m_uniform->GetValue(0, 2 * M_PI);
        m_directionVectors[ueId] = Vector(std::cos(angle), std::sin(angle), 0);
    }
    return ClipToBoundary(newPos, true);
}

Vector
SixGMobilityManager::UpdatePosition(uint32_t ueId,
                                    SixGMobilityModel model,
                                    const Vector& position,
                                    double timeDelta)
{
    if (!m_cfg)
    {
        return position;
    }
    if (m_mobilityStates.find(ueId) == m_mobilityStates.end())
    {
        UeMobState st;
        st.model = model;
        st.speed = m_uniform->GetValue(m_cfg->mobility.minSpeedMps, m_cfg->mobility.maxSpeedMps);
        st.pauseUntil = 0.0;
        st.state = "moving";
        m_mobilityStates[ueId] = st;
    }
    UeMobState& state = m_mobilityStates[ueId];
    if (model == SixGMobilityModel::STATIC)
    {
        return position;
    }
    if (model == SixGMobilityModel::RANDOM_WAYPOINT)
    {
        return UpdateRandomWaypoint(ueId, state, position, timeDelta);
    }
    if (model == SixGMobilityModel::RANDOM_WALK)
    {
        return UpdateRandomWalk(ueId, state, position, timeDelta);
    }
    if (model == SixGMobilityModel::MANHATTAN)
    {
        return UpdateManhattan(ueId, state, position, timeDelta);
    }
    if (model == SixGMobilityModel::RANDOM_DIRECTION)
    {
        return UpdateRandomDirection(ueId, state, position, timeDelta);
    }
    return position;
}

} // namespace ns3
