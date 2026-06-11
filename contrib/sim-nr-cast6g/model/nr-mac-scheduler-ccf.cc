#include "nr-mac-scheduler-ccf.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ns3
{

NrCybertwinController::NrCybertwinController(SixGSchedulerConfig* sched)
    : m_sched(sched)
{
}

std::string
NrCybertwinController::GetName() const
{
    return "Cybertwin";
}

void
NrCybertwinController::SetCalibrationMaps(const std::map<std::string, double>& thrRef,
                                          const std::map<std::string, double>& latRef)
{
    m_calibThr = thrRef;
    m_calibLat = latRef;
}

void
NrCybertwinController::SetScheduler(SixGSchedulerConfig* sched)
{
    m_sched = sched;
}

uint32_t
NrCybertwinController::GetStepCount() const
{
    return m_stepCount;
}

CybertwinActions
NrCybertwinController::ComputeActions(const SixGTelemetrySnapshot& telemetry)
{
    CybertwinActions actions;
    const auto& satisfaction = telemetry.satisfaction;
    const auto& sinr = telemetry.sinrDb;
    SixGSchedulerConfig& cfg = *m_sched;

    std::vector<std::tuple<std::string, double, int>> donors;
    std::vector<std::tuple<std::string, double, int>> recipients;

    std::vector<std::string> sortedClasses;
    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        sortedClasses.emplace_back(cp);
    }
    std::sort(sortedClasses.begin(), sortedClasses.end(), [&](const std::string& a, const std::string& b) {
        return satisfaction.at(a) < satisfaction.at(b);
    });

    double avgSatisfaction = 0.0;
    for (const auto& c : NrSatisfactionScorer::kTrafficClasses)
    {
        avgSatisfaction += satisfaction.at(std::string(c));
    }
    avgSatisfaction /= static_cast<double>(NrSatisfactionScorer::kTrafficClasses.size());

    const double minSat = satisfaction.at(sortedClasses.front());
    const double maxSat = satisfaction.at(sortedClasses.back());
    if (maxSat - minSat < 0.1)
    {
        return actions;
    }

    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string c(cp);
        const double sat = satisfaction.at(c);
        const int priority = cfg.servicePriority.count(c) ? cfg.servicePriority.at(c) : 3;
        if (sat > avgSatisfaction + 0.05 && sat > 0.7)
        {
            donors.emplace_back(c, sat, priority);
        }
        else if (sat < avgSatisfaction - 0.05 && sat < 0.85)
        {
            recipients.emplace_back(c, sat, priority);
        }
    }

    if (!donors.empty() && !recipients.empty())
    {
        std::sort(donors.begin(), donors.end(), [](const auto& x, const auto& y) {
        return std::get<2>(x) < std::get<2>(y);
    });
    std::sort(recipients.begin(), recipients.end(), [](const auto& x, const auto& y) {
        return std::get<2>(x) > std::get<2>(y);
    });

    double totalDonated = 0.0;
    for (const auto& donorTuple : donors)
    {
        const std::string& donor = std::get<0>(donorTuple);
        const double dSat = std::get<1>(donorTuple);
        const double currentAlloc = cfg.allocFrac.count(donor) ? cfg.allocFrac.at(donor) : 0.0;
        const double minAlloc = cfg.allocFracMin.count(donor) ? cfg.allocFracMin.at(donor) : 0.05;
        const double safeAlloc = minAlloc + cfg.allocMargin;
        if (currentAlloc <= safeAlloc)
        {
            continue;
        }
        double donation = std::min(0.01, currentAlloc - safeAlloc);
        donation *= (dSat - avgSatisfaction);
        if (donation > 0.001)
        {
            actions.allocFracDelta[donor] = actions.allocFracDelta.count(donor)
                                                ? actions.allocFracDelta[donor] - donation
                                                : -donation;
            totalDonated += donation;
        }
    }

    if (totalDonated > 0.0 && !recipients.empty())
    {
        double denom = 0.0;
        for (const auto& r : recipients)
        {
            const int rPri = std::get<2>(r);
            const double rSat = std::get<1>(r);
            denom += rPri * std::max(0.0, avgSatisfaction - rSat);
        }
        denom = std::max(denom, 0.001);

        for (const auto& recipTuple : recipients)
        {
            const std::string& recip = std::get<0>(recipTuple);
            const double rSat = std::get<1>(recipTuple);
            const int rPri = std::get<2>(recipTuple);
            const double deficit = std::max(0.0, avgSatisfaction - rSat);
            const double weight = rPri * deficit;
            double share = totalDonated * (weight / denom);
            share = std::min(share, 0.01);
            if (share > 0.001)
            {
                actions.allocFracDelta[recip] =
                    actions.allocFracDelta.count(recip) ? actions.allocFracDelta[recip] + share : share;
            }
        }
    }
    }

    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string c(cp);
        const double s = sinr.count(c) ? sinr.at(c) : 10.0;
        if (s > 20.0 && satisfaction.at(c) < 0.8)
        {
            actions.mcsFloorDelta[c] = 1;
        }
        else if (s < 5.0 && satisfaction.at(c) < 0.6)
        {
            actions.mcsFloorDelta[c] = -1;
        }
    }
    return actions;
}

void
NrCybertwinController::ApplyActions(const CybertwinActions& actions,
                                    const SixGTelemetrySnapshot* telemetry)
{
    SixGSchedulerConfig& cfg = *m_sched;

    for (const auto& kv : actions.allocFracDelta)
    {
        const std::string& cls = kv.first;
        double delta = kv.second;
        delta = std::clamp(delta, -cfg.maxAllocShiftPerStep, cfg.maxAllocShiftPerStep);
        double current = cfg.allocFrac.count(cls) ? cfg.allocFrac.at(cls) : 0.0;
        double newVal = current + delta;
        const double minAllowed = cfg.allocFracMin.count(cls) ? cfg.allocFracMin.at(cls) : 0.04;
        double sumMinOthers = 0.0;
        for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
        {
            const std::string c(cp);
            if (c != cls)
            {
                sumMinOthers += cfg.allocFracMin.count(c) ? cfg.allocFracMin.at(c) : 0.04;
            }
        }
        const double maxAllowed = cfg.schedUtilCap - sumMinOthers;
        newVal = std::max(minAllowed, std::min(newVal, maxAllowed));
        if (std::abs(newVal - current) > 0.0005)
        {
            cfg.allocFrac[cls] = newVal;
        }
    }

    for (const auto& kv : actions.mcsFloorDelta)
    {
        const std::string& cls = kv.first;
        const int d = kv.second;
        if (d != 0)
        {
            int cur = cfg.mcsFloor.count(cls) ? cfg.mcsFloor.at(cls) : 0;
            int nv = std::clamp(cur + d, 0, 31);
            cfg.mcsFloor[cls] = nv;
        }
    }

    double total = 0.0;
    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string c(cp);
        total += cfg.allocFrac.count(c) ? cfg.allocFrac.at(c) : 0.0;
    }
    if (total > cfg.schedUtilCap + 0.001)
    {
        const double scale = cfg.schedUtilCap / total;
        for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
        {
            const std::string c(cp);
            const double minv = cfg.allocFracMin.count(c) ? cfg.allocFracMin.at(c) : 0.04;
            cfg.allocFrac[c] = std::max(minv, cfg.allocFrac[c] * scale);
        }
    }

    m_stepCount++;
    (void)telemetry;
}

std::string
NrCybertwinControllerCcf::GetName() const
{
    return "CCF";
}

namespace
{

double
NormalizeX2ForClass(const SixGTelemetrySnapshot& telemetry, const std::string& cls)
{
    if (cls == "ERLLC" || cls == "FeMBB")
    {
        const double sinr = telemetry.sinrDb.count(cls) ? telemetry.sinrDb.at(cls) : 0.0;
        return NormSinr(sinr);
    }
    if (cls == "LDHMC")
    {
        const double speed = telemetry.speedMps.count(cls) ? telemetry.speedMps.at(cls) : 0.0;
        return NormSpeed(speed);
    }
    if (cls == "umMTC")
    {
        const double load = telemetry.loadRatio.count(cls) ? telemetry.loadRatio.at(cls) : 0.0;
        return NormLoad(load);
    }
    const double en = telemetry.energyRatio.count(cls) ? telemetry.energyRatio.at(cls) : 0.0;
    return NormEnergy(en);
}

std::string
SatLabelFromBounds(double s)
{
    if (s < 0.4167)
    {
        return "POOR";
    }
    if (s < 0.7750)
    {
        return "FAIR";
    }
    return "GOOD";
}

std::string
X2LabelFromBounds(const std::string& cls, double x2n)
{
    if (cls == "ERLLC" || cls == "FeMBB")
    {
        if (x2n < 0.3167)
        {
            return "LOW";
        }
        if (x2n < 0.6833)
        {
            return "MED";
        }
        return "HIGH";
    }
    if (cls == "LDHMC")
    {
        if (x2n < 0.2917)
        {
            return "LOW";
        }
        if (x2n < 0.6417)
        {
            return "MED";
        }
        return "HIGH";
    }
    if (cls == "umMTC")
    {
        if (x2n < 0.3042)
        {
            return "NORMAL";
        }
        if (x2n < 0.6625)
        {
            return "ELEVATED";
        }
        return "OVERLOAD";
    }
    if (x2n < 0.3417)
    {
        return "CRITICAL";
    }
    if (x2n < 0.7333)
    {
        return "ADEQUATE";
    }
    return "HIGH_E";
}

} // namespace

CybertwinActions
NrCybertwinControllerCcf::ComputeActions(const SixGTelemetrySnapshot& telemetry)
{
    CybertwinActions actions;

    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string cls(cp);
        const double sat = telemetry.satisfaction.count(cls) ? telemetry.satisfaction.at(cls) : 1.0;
        const double x2n = NormalizeX2ForClass(telemetry, cls);
        const std::string satLbl = SatLabelFromBounds(sat);
        const std::string x2Lbl = X2LabelFromBounds(cls, x2n);

        auto applyMatchedRule = [&](const auto& rules) {
            for (const auto& rule : rules)
            {
                if (satLbl != rule.satLabel)
                {
                    continue;
                }
                if (rule.x2Label != nullptr && x2Lbl != rule.x2Label)
                {
                    continue;
                }
                if (std::abs(rule.allocDelta) > 1e-4)
                {
                    actions.allocFracDelta[cls] = rule.allocDelta;
                }
                if (rule.mcsDelta != 0)
                {
                    actions.mcsFloorDelta[cls] = rule.mcsDelta;
                }
                actions.firedRules.push_back(cls + ":" + satLbl + ":" +
                                             (rule.x2Label ? std::string(rule.x2Label) : "ANY") +
                                             ":da=" + std::to_string(rule.allocDelta) +
                                             ":dm=" + std::to_string(rule.mcsDelta));
                break;
            }
        };

        if (cls == "ERLLC")
        {
            applyMatchedRule(GetCcfRulesErlcc());
        }
        else if (cls == "LDHMC")
        {
            applyMatchedRule(GetCcfRulesLdhmc());
        }
        else if (cls == "FeMBB")
        {
            applyMatchedRule(GetCcfRulesFeMbb());
        }
        else if (cls == "umMTC")
        {
            applyMatchedRule(GetCcfRulesUmMtc());
        }
        else if (cls == "ELPC")
        {
            applyMatchedRule(GetCcfRulesElpc());
        }
    }
    return actions;
}

} // namespace ns3
