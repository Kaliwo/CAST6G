#include "nr-mac-scheduler-fcf.h"

#include <cmath>
#include <limits>
#include <string>

namespace ns3
{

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

double
GetMembership(const std::array<TriangularMembership, 3>& mfs, const std::string& label, double x)
{
    for (const auto& mf : mfs)
    {
        if (label == mf.label)
        {
            return TriMfExact(x, mf.a, mf.b, mf.c);
        }
    }
    return 0.0;
}
} // namespace

std::string
NrCybertwinControllerFcf::GetName() const
{
    return "FCF";
}

double
NrCybertwinControllerFcf::TriMf(double x, double a, double b, double c)
{
    return TriMfExact(x, a, b, c);
}

CybertwinActions
NrCybertwinControllerFcf::ComputeActions(const SixGTelemetrySnapshot& telemetry)
{
    CybertwinActions actions;
    const auto& satMfs = GetSatMfs();
    const auto& allocTs = GetFcfTsAlloc();
    const auto& mcsTs = GetFcfTsMcs();

    for (const char* cp : NrSatisfactionScorer::kTrafficClasses)
    {
        const std::string c(cp);
        const double sat = telemetry.satisfaction.count(c) ? telemetry.satisfaction.at(c) : 1.0;
        const double x2n = NormalizeX2ForClass(telemetry, c);
        const auto& x2Mfs = GetX2MfsForClass(c);
        const auto& specs = GetFcfRuleSpecs(c);

        double sumW = 0.0;
        double sumAlloc = 0.0;
        double sumMcs = 0.0;

        for (const auto& spec : specs)
        {
            const double wSat = GetMembership(satMfs, spec.satLabel, sat);
            double wX2 = 0.0;
            if (spec.x2Label == nullptr)
            {
                for (const auto& mf : x2Mfs)
                {
                    wX2 = std::max(wX2, TriMf(x2n, mf.a, mf.b, mf.c));
                }
            }
            else
            {
                wX2 = GetMembership(x2Mfs, spec.x2Label, x2n);
            }

            const double w = wSat * wX2;
            if (w <= 0.0)
            {
                continue;
            }
            TsCoeff pAlloc{};
            TsCoeff pMcs{};
            if (!GetTsCoeffByKey(allocTs, spec.key, pAlloc) || !GetTsCoeffByKey(mcsTs, spec.key, pMcs))
            {
                continue;
            }

            const double zAlloc = pAlloc.p0 + pAlloc.p1 * sat + pAlloc.p2 * x2n;
            const double zMcs = pMcs.p0 + pMcs.p1 * sat + pMcs.p2 * x2n;

            sumW += w;
            sumAlloc += w * zAlloc;
            sumMcs += w * zMcs;
            actions.firedRules.push_back(c + ":" + spec.key + ":w=" + std::to_string(w) +
                                         ":za=" + std::to_string(zAlloc) +
                                         ":zm=" + std::to_string(zMcs));
        }
        if (sumW > 1e-12)
        {
            const double zOutAlloc =
                std::clamp(sumAlloc / sumW, -m_sched->maxAllocShiftPerStep, m_sched->maxAllocShiftPerStep);
            if (std::abs(zOutAlloc) > 1e-4)
            {
                actions.allocFracDelta[c] = zOutAlloc;
            }
            const double zOutMcs = sumMcs / sumW;
            if (zOutMcs > 0.5)
            {
                actions.mcsFloorDelta[c] = 1;
            }
            else if (zOutMcs < -0.5)
            {
                actions.mcsFloorDelta[c] = -1;
            }
        }
    }
    return actions;
}

} // namespace ns3
