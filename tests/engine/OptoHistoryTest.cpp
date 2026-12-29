#include "Opto.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace comp1;
using Catch::Matchers::WithinAbs;

// Opto's history-driven slow release and the re-split after leave(): the history charges over 3 s and discharges over
// 5 s, the slow part's pole is worked out from it at the next step, and while following, a step ignores the Gain
// Reduction held. The final test exercises feedback.

TEST_CASE ("Opto history: the slow part's release lengthens as the history charges and shortens as it discharges, and an attack ignores it")
{
    const double pole = std::exp (-1000.0 / (100.0 * 48000.0));
    const clean::Curve curve { .thresholdDb = -20.0, .inverseRatio = 0.25, .kneeDb = 6.0, .rangeDb = 40.0 };

    opto::TwoStage charged;
    charged.prepare (48000.0);
    for (int n = 0; n < 144000; ++n) charged.hear (true);
    charged.startRun();
    CHECK_THAT (charged.step (10.0, -100.0, 0.0, pole, curve, false), WithinAbs (9.998725214063999, 1.0e-12));

    opto::TwoStage discharged;
    discharged.prepare (48000.0);
    for (int n = 0; n < 144000; ++n) discharged.hear (true);
    discharged.startRun();
    for (int n = 0; n < 240000; ++n) discharged.hear (false);
    discharged.startRun();
    CHECK_THAT (discharged.step (10.0, -100.0, 0.0, pole, curve, false), WithinAbs (9.998696243658188, 1.0e-12));

    opto::TwoStage attack;
    attack.prepare (48000.0);
    for (int n = 0; n < 144000; ++n) attack.hear (true);
    attack.startRun();
    CHECK_THAT (attack.step (0.0, -100.0, 20.0, pole, curve, false), WithinAbs (0.00833159746332246, 1.0e-12));
}

TEST_CASE ("Opto history: while following, a step ignores the Gain Reduction held; after leave() the next step splits it again")
{
    const double pole = std::exp (-1000.0 / (100.0 * 48000.0));
    const clean::Curve curve { .thresholdDb = -20.0, .inverseRatio = 0.25, .kneeDb = 6.0, .rangeDb = 40.0 };

    opto::TwoStage stage;
    stage.prepare (48000.0);
    CHECK_THAT (stage.step (10.0, -100.0, 0.0, pole, curve, false), WithinAbs (9.9985834670048, 1.0e-12));
    CHECK_THAT (stage.step (3.0, -100.0, 0.0, pole, curve, false), WithinAbs (9.997167201316172, 1.0e-12));

    stage.leave();
    CHECK_THAT (stage.step (3.0, -100.0, 0.0, pole, curve, false), WithinAbs (2.9995750401014396, 1.0e-12));
}

TEST_CASE ("Opto feedback: release caps follow both Release and the changing history on the first sample")
{
    // At 10:1 both parts hit the speed limit as the held 9.5 dB falls towards 9 dB.
    // Reference values use each pole raised to speedupMax afresh on every step.
    const clean::Curve curve { .thresholdDb = -20.0, .inverseRatio = 0.1, .kneeDb = 0.0, .rangeDb = 40.0 };
    opto::TwoStage stage;
    stage.prepare (48000.0);
    double held = 9.5;
    const auto release = [&] (double ms) {
        for (int i = 0; i < 32; ++i)
            stage.hear (true);
        stage.startRun();
        const double pole = std::exp (-1000.0 / (ms * 48000.0));
        held = stage.step (held, -10.0, 9.0, pole, curve, true);
        return held;
    };
    CHECK_THAT (release (100.0), WithinAbs (9.4997168400971734, 1.0e-12));
    CHECK_THAT (release (100.0), WithinAbs (9.4994339601111264, 1.0e-12));
    CHECK_THAT (release (20.0), WithinAbs (9.4981555170938687, 1.0e-12));
}
