#include "nr-satisfaction-scorer.h"

#include <algorithm>
#include <cmath>

namespace ns3
{

const std::array<const char*, 5> NrSatisfactionScorer::kTrafficClasses{
    {"FeMBB", "ERLLC", "LDHMC", "umMTC", "ELPC"}};

static double
Quantile(std::vector<double> v, double q)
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
    const double pos = q * (v.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(pos));
    const size_t hi = std::min(lo + 1, v.size() - 1);
    const double w = pos - lo;
    return v[lo] * (1 - w) + v[hi] * w;
}

SixGTelemetrySnapshot
NrSatisfactionScorer::Collect(double now,
                            const SixGSchedulerConfig& sched,
                            const std::deque<SixGMetricSample>& tail,
                            const std::map<std::string, double>& calibThr,
                            const std::map<std::string, double>& calibLat)
{
    SixGTelemetrySnapshot t;
    t.timestamp = now;
    t.allocFrac = sched.allocFrac;
    t.baselineThrMbps = calibThr;
    t.baselineLatMs = calibLat;

    constexpr size_t kTail = 2000;
    size_t start = 0;
    if (tail.size() > kTail)
    {
        start = tail.size() - kTail;
    }

    for (const char* c : kTrafficClasses)
    {
        std::string cls(c);
        std::vector<double> thr;
        std::vector<double> lat;
        std::vector<double> sinr;
        std::vector<double> pdr;
        for (size_t i = start; i < tail.size(); ++i)
        {
            if (tail[i].ueType != cls)
            {
                continue;
            }
            thr.push_back(tail[i].throughputMbps);
            lat.push_back(tail[i].latencyMs);
            sinr.push_back(tail[i].sinrDb);
            pdr.push_back(tail[i].pdr);
        }
        if (!thr.empty())
        {
            const size_t n = thr.size();
            const size_t m = std::min<size_t>(50, n);
            double sum = 0.0;
            for (size_t i = n - m; i < n; ++i)
            {
                sum += thr[i];
            }
            t.throughputMbps[cls] = sum / static_cast<double>(m);
        }
        else
        {
            t.throughputMbps[cls] = 0.0;
        }
        if (!lat.empty())
        {
            t.latencyMs[cls] = Quantile(lat, 0.90);
        }
        else
        {
            t.latencyMs[cls] = sched.latencyTargetMs.count(cls) ? sched.latencyTargetMs.at(cls) : 10.0;
        }
        if (!sinr.empty())
        {
            double s = 0.0;
            for (double x : sinr)
            {
                s += x;
            }
            t.sinrDb[cls] = s / sinr.size();
        }
        else
        {
            t.sinrDb[cls] = 10.0;
        }
        if (!pdr.empty())
        {
            double s = 0.0;
            for (double x : pdr)
            {
                s += x;
            }
            t.pdr[cls] = s / pdr.size();
        }
        else
        {
            t.pdr[cls] = 0.99;
        }

        const double thrTarget =
            sched.throughputTargetMbps.count(cls) ? sched.throughputTargetMbps.at(cls) : 100.0;
        const double latTarget =
            sched.latencyTargetMs.count(cls) ? sched.latencyTargetMs.at(cls) : 10.0;
        const double thrScore = std::min(1.0,
                                         std::log1p(std::max(0.0, t.throughputMbps[cls])) /
                                             std::log1p(std::max(thrTarget, 0.001)));
        const double latScore =
            std::min(1.0, latTarget / std::max(t.latencyMs[cls], 0.001));
        const int priority = sched.servicePriority.count(cls) ? sched.servicePriority.at(cls) : 3;
        if (priority >= 4)
        {
            t.satisfaction[cls] = 0.3 * thrScore + 0.7 * latScore;
        }
        else
        {
            t.satisfaction[cls] = 0.6 * thrScore + 0.4 * latScore;
        }
    }
    return t;
}

} // namespace ns3
