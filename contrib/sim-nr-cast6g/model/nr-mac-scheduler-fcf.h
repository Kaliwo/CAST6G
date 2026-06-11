#ifndef NR_MAC_SCHEDULER_FCF_H
#define NR_MAC_SCHEDULER_FCF_H

#include "nr-mac-scheduler-ccf.h"

namespace ns3
{

/**
 * Reference controller (FCF): Takagi–Sugeno style fuzzy inference — fuzzy rule antecedents (membership
 * on satisfaction / SINR) with crisp consequents (real affine control outputs: alloc deltas,
 * MCS nudges). Defuzzification is therefore crisp, matching a TS controller rather than
 * Mamdani max–min composition.
 */
class NrCybertwinControllerFcf : public NrCybertwinController
{
  public:
    using NrCybertwinController::NrCybertwinController;
    std::string GetName() const override;
    CybertwinActions ComputeActions(const SixGTelemetrySnapshot& telemetry) override;

  private:
    static double TriMf(double x, double a, double b, double c);
};

} // namespace ns3

#endif /* NR_MAC_SCHEDULER_FCF_H */
