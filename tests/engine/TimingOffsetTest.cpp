#include "comp1/AutoGain.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace comp1;
using Catch::Matchers::WithinAbs;

// Auto Gain's direct Timing Offset and reference-level functions: the clamped grid edges, Auto Release's length of
// Release, Hold's move toward the held offset (and never down), and the average Gain Reduction each reference level is
// read. No Engine, no rendering.

TEST_CASE ("Auto Gain's Timing Offset: the reference timing gives each Character's offsetDb")
{
    autogain::Timing timing { .character = Character::Clean };
    CHECK_THAT (autogain::timingOffsetDb (timing), WithinAbs (-1.2690, 1.0e-12));
    timing.character = Character::VCA;
    CHECK_THAT (autogain::timingOffsetDb (timing), WithinAbs (0.9240, 1.0e-12));
    timing.character = Character::FET;
    CHECK_THAT (autogain::timingOffsetDb (timing), WithinAbs (0.4186, 1.0e-12));
    timing.character = Character::Opto;
    CHECK_THAT (autogain::timingOffsetDb (timing), WithinAbs (0.4233, 1.0e-12));
}

TEST_CASE ("Auto Gain's Timing Offset: Attack clamps at the grid edges")
{
    autogain::Timing timing { .releaseMs = 100.0, .character = Character::Clean };
    timing.attackMs = 0.05;
    const double below = autogain::timingOffsetDb (timing);
    timing.attackMs = 0.5;
    const double lowEdge = autogain::timingOffsetDb (timing);
    CHECK (below == lowEdge);
    CHECK_THAT (lowEdge, WithinAbs (3.410512117594481, 1.0e-12));
    timing.attackMs = 0.6;
    CHECK_THAT (autogain::timingOffsetDb (timing), WithinAbs (3.2290222020304857, 1.0e-12));
    timing.attackMs = 100.0;
    const double above = autogain::timingOffsetDb (timing);
    timing.attackMs = 30.0;
    const double highEdge = autogain::timingOffsetDb (timing);
    CHECK (above == highEdge);
    CHECK_THAT (highEdge, WithinAbs (-3.8910145705895784, 1.0e-12));
}

TEST_CASE ("Auto Gain's Timing Offset: Release clamps at the grid edge even with Auto Release off")
{
    autogain::Timing timing { .attackMs = 10.0, .character = Character::Clean };
    timing.releaseMs = 1000.0;
    const double inside = autogain::timingOffsetDb (timing);
    CHECK_THAT (inside, WithinAbs (2.273086172258979, 1.0e-12));
    timing.releaseMs = 400.0;
    const double reference = autogain::timingOffsetDb (timing);
    CHECK_THAT (reference, WithinAbs (1.095241728426361, 1.0e-12));
    CHECK (inside != reference);
    timing.releaseMs = 3000.0;
    const double wayAbove = autogain::timingOffsetDb (timing);
    timing.releaseMs = 1600.0;
    const double clamped = autogain::timingOffsetDb (timing);
    CHECK (wayAbove == clamped);
    CHECK_THAT (clamped, WithinAbs (2.7584064189432835, 1.0e-12));
    timing.releaseMs = 10.0;
    const double below = autogain::timingOffsetDb (timing);
    timing.releaseMs = 20.0;
    const double lowEdge = autogain::timingOffsetDb (timing);
    CHECK (below == lowEdge);
}

TEST_CASE ("Auto Gain's Timing Offset: Auto Release lengthens Release by the Character's factor")
{
    // Clean's factor is 4.0, so Release 100 with Auto Release on is Release 400 with it off.
    autogain::Timing on { .attackMs = 10.0, .releaseMs = 100.0, .autoRelease = true, .character = Character::Clean };
    autogain::Timing off { .attackMs = 10.0, .releaseMs = 400.0, .autoRelease = false, .character = Character::Clean };
    CHECK (autogain::timingOffsetDb (on) == autogain::timingOffsetDb (off));
    CHECK_THAT (autogain::timingOffsetDb (on), WithinAbs (1.095241728426361, 1.0e-12));
}

TEST_CASE ("Auto Gain's Timing Offset: Hold moves the offset 1 - 1/e of the way at the Character's hold time")
{
    // Clean Hold 6.6, VCA 135, FET 11.6 and Opto 10.6 ms, the Characters' own hold times, at the reference timing.
    autogain::Timing cleanTiming { .holdMs = 6.6, .character = Character::Clean };
    CHECK_THAT (autogain::timingOffsetDb (cleanTiming), WithinAbs (1.7537373002622803, 1.0e-12));
    autogain::Timing vcaTiming { .holdMs = 135.0, .character = Character::VCA };
    CHECK_THAT (autogain::timingOffsetDb (vcaTiming), WithinAbs (2.0934230338328317, 1.0e-12));
    autogain::Timing fetTiming { .holdMs = 11.6, .character = Character::FET };
    CHECK_THAT (autogain::timingOffsetDb (fetTiming), WithinAbs (3.2274277031546963, 1.0e-12));
    autogain::Timing optoTiming { .holdMs = 10.6, .character = Character::Opto };
    CHECK_THAT (autogain::timingOffsetDb (optoTiming), WithinAbs (2.9224518413845857, 1.0e-12));
}

TEST_CASE ("Auto Gain's Timing Offset: Hold never lowers the offset")
{
    // At the Attack low edge and the Release upper edge, with Auto Release on, every offset is above the held offset.
    for (const Character character : { Character::Clean, Character::VCA, Character::FET, Character::Opto })
    {
        autogain::Timing timing { .attackMs = 0.5, .releaseMs = 400.0, .autoRelease = true, .character = character };
        const double reference = autogain::timingOffsetDb (timing);
        CHECK (reference > autogain::constantsOf (character).heldDb);
        timing.holdMs = 100.0;
        CHECK (autogain::timingOffsetDb (timing) == reference);
    }
    autogain::Timing cleanTiming { .attackMs = 0.5, .releaseMs = 400.0, .autoRelease = true, .character = Character::Clean };
    CHECK_THAT (autogain::timingOffsetDb (cleanTiming), WithinAbs (5.020061289883004, 1.0e-12));
    autogain::Timing vcaTiming { .attackMs = 0.5, .releaseMs = 400.0, .autoRelease = true, .character = Character::VCA };
    CHECK_THAT (autogain::timingOffsetDb (vcaTiming), WithinAbs (3.400640197541264, 1.0e-12));
    autogain::Timing fetTiming { .attackMs = 0.5, .releaseMs = 400.0, .autoRelease = true, .character = Character::FET };
    CHECK_THAT (autogain::timingOffsetDb (fetTiming), WithinAbs (5.5349953470208115, 1.0e-12));
    autogain::Timing optoTiming { .attackMs = 0.5, .releaseMs = 400.0, .autoRelease = true, .character = Character::Opto };
    CHECK_THAT (autogain::timingOffsetDb (optoTiming), WithinAbs (6.24692063755488, 1.0e-12));
}

TEST_CASE ("Auto Gain's reference levels: the average Gain Reduction over the reference levels")
{
    clean::Curve curve { .thresholdDb = -40.0, .inverseRatio = 0.0, .kneeDb = 0.0, .rangeDb = 60.0 };
    CHECK_THAT (clean::averageGainReductionDb (curve, 0.0), WithinAbs (20.0, 1.0e-12));
    CHECK_THAT (clean::averageGainReductionDb (curve, 1.0), WithinAbs (21.0, 1.0e-12));
    clean::Curve capped { .thresholdDb = -40.0, .inverseRatio = 0.0, .kneeDb = 0.0, .rangeDb = 10.0 };
    CHECK_THAT (clean::averageGainReductionDb (capped, 0.0), WithinAbs (180.0 / 21.0, 1.0e-12));
    clean::Curve unity { .thresholdDb = -40.0, .inverseRatio = 1.0, .kneeDb = 0.0, .rangeDb = 60.0 };
    CHECK (clean::averageGainReductionDb (unity, 5.0) == 0.0);
}
