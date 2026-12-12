#include "Opto.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace comp1;
using Catch::Matchers::WithinAbs;

// Opto's pieces, feedforward only: attackScale's smoothstep between 2 at 0 dB and 0.5 at 20 dB, and TwoStage's
// feedforward step, where the Gain Reduction held splits 60/40 into the fast and slow parts, the slow part releases
// at a 500 ms pole while the history is empty, and an attack rescales the pole by the overshoot.

TEST_CASE ("Opto two-stage: attackScale is 2 up to 0 dB, a smoothstep in its logarithm to 0.5 at 20 dB, and 0.5 beyond")
{
    CHECK_THAT (opto::attackScale (-5.0), WithinAbs (2.0, 1.0e-12));
    CHECK_THAT (opto::attackScale (0.0), WithinAbs (2.0, 1.0e-12));
    CHECK_THAT (opto::attackScale (5.0), WithinAbs (1.6104903319492543, 1.0e-12));
    CHECK_THAT (opto::attackScale (10.0), WithinAbs (1.0, 1.0e-12));
    CHECK_THAT (opto::attackScale (15.0), WithinAbs (0.620928906036742, 1.0e-12));
    CHECK_THAT (opto::attackScale (20.0), WithinAbs (0.5, 1.0e-12));
    CHECK_THAT (opto::attackScale (40.0), WithinAbs (0.5, 1.0e-12));
}

TEST_CASE ("Opto two-stage: feedforward, the held Gain Reduction splits 60/40, the slow part releases at 500 ms, and an attack scales the pole")
{
    const clean::Curve curve { .thresholdDb = -20.0, .inverseRatio = 0.25, .kneeDb = 6.0, .rangeDb = 40.0 };
    const double pole = std::exp (-1000.0 / (100.0 * 48000.0));

    {
        opto::TwoStage twoStage;
        twoStage.prepare (48000.0);
        CHECK_THAT (twoStage.step (10.0, -100.0, 0.0, pole, curve, false), WithinAbs (9.9985834670048, 1.0e-12));
    }
    {
        opto::TwoStage twoStage;
        twoStage.prepare (48000.0);
        CHECK_THAT (twoStage.step (0.0, -100.0, 20.0, pole, curve, false), WithinAbs (0.00833159746332246, 1.0e-12));
    }
}
