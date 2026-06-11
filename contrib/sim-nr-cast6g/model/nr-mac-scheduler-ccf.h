#ifndef NR_MAC_SCHEDULER_CCF_H
#define NR_MAC_SCHEDULER_CCF_H

#include "nr-satisfaction-scorer.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ns3
{

struct CybertwinActions
{
    std::map<std::string, double> allocFracDelta;
    std::map<std::string, int> mcsFloorDelta;
    std::vector<std::string> firedRules;
};

/**
 * CAST6G cybertwin launchpad: plug-in interface between telemetry and
 * guardrailed scheduler actuation. Subclass ComputeActions() to attach
 * custom edge policies; nullptr controller runs Baseline (telemetry only).
 */
class NrCybertwinController
{
  public:
    explicit NrCybertwinController(SixGSchedulerConfig* sched);
    virtual ~NrCybertwinController() = default;

    virtual std::string GetName() const;
    virtual CybertwinActions ComputeActions(const SixGTelemetrySnapshot& telemetry);

    void ApplyActions(const CybertwinActions& actions, const SixGTelemetrySnapshot* telemetry);
    void SetScheduler(SixGSchedulerConfig* sched);

    void SetCalibrationMaps(const std::map<std::string, double>& thrRef,
                            const std::map<std::string, double>& latRef);

    uint32_t GetStepCount() const;

  protected:
    SixGSchedulerConfig* m_sched;
    std::map<std::string, double> m_calibThr;
    std::map<std::string, double> m_calibLat;
    uint32_t m_stepCount{0};
};

/** Reference controller shipped with CAST6G (crisp CCF rules). */
class NrCybertwinControllerCcf : public NrCybertwinController
{
  public:
    using NrCybertwinController::NrCybertwinController;
    std::string GetName() const override;
    CybertwinActions ComputeActions(const SixGTelemetrySnapshot& telemetry) override;
};

} // namespace ns3

#endif /* NR_MAC_SCHEDULER_CCF_H */
