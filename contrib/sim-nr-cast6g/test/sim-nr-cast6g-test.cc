#include "ns3/test.h"

using namespace ns3;

class SimNrCast6gTestSuite : public TestSuite
{
  public:
    SimNrCast6gTestSuite()
        : TestSuite("sim-nr-cast6g", Type::UNIT)
    {
    }
};

static SimNrCast6gTestSuite g_simNrCast6gTestSuite;
