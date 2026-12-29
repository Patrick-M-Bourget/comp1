#include "Fet.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace comp1;
using Catch::Matchers::WithinAbs;

namespace
{

// Curve A: Threshold −20, 1/Ratio 0.25 (4:1), Knee 6, Range 40.
clean::Curve curveA()
{
    return { .thresholdDb = -20.0, .inverseRatio = 0.25, .kneeDb = 6.0, .rangeDb = 40.0 };
}

// The level and the Gain Reduction built backwards from an input x at a = 4.5 and b = 0.1: w is the Transfer
// Curve's Gain Reduction at x, G is a + b·w, and the level whose output is the x the loop reads is x − w + G.
std::pair<double, double> backwardsCase (double xDb, double a, double b, const clean::Curve& curve)
{
    const double w = clean::gainReduction (xDb, curve);
    const double g = a + b * w;
    return { xDb - w + g, g };
}

} // namespace

TEST_CASE ("FET loop: loopFrom solves its equation in every region of the Transfer Curve")
{
    const auto curve = curveA();
    const double a = 4.5, b = 0.1;
    for (const double x : { -30.0, -23.0, -20.0, -17.0, -10.0, 50.0 })
    {
        CAPTURE (x);
        const auto [level, g] = backwardsCase (x, a, b, curve);
        CHECK_THAT (fet::loopFrom (a, b, 1.0 - b, level, curve), WithinAbs (g, 1.0e-9));
    }
    // The same construction at x −20, whose printed numbers are a check on the construction itself.
    const auto [level, g] = backwardsCase (-20.0, a, b, curve);
    CHECK_THAT (level, WithinAbs (-16.00625, 1.0e-9));
    CHECK_THAT (g, WithinAbs (4.55625, 1.0e-9));
}

TEST_CASE ("FET loop: loopFrom solves its equation with Knee 0")
{
    auto curve = curveA();
    curve.kneeDb = 0.0;
    const double a = 4.5, b = 0.1;
    for (const double x : { -25.0, -10.0, 50.0 })
    {
        CAPTURE (x);
        const auto [level, g] = backwardsCase (x, a, b, curve);
        CHECK_THAT (fet::loopFrom (a, b, 1.0 - b, level, curve), WithinAbs (g, 1.0e-9));
    }
}

TEST_CASE ("FET loop: a steady state is given back by loop")
{
    const std::pair<double, double> combos[] = { { 0.25, 6.0 }, { 0.0, 6.0 }, { 0.0, 0.0 }, { 1.0, 6.0 } };
    for (const auto [inverseRatio, kneeDb] : combos)
    {
        const clean::Curve curve { .thresholdDb = -20.0,
                                   .inverseRatio = inverseRatio,
                                   .kneeDb = kneeDb,
                                   .rangeDb = 40.0 };
        const double combo = inverseRatio;
        for (const double level : { -40.0, -21.0, -18.0, 0.0, 60.0 })
        {
            CAPTURE (combo, level);
            const double g = clean::gainReduction (level, curve);
            CHECK_THAT (fet::loop (g, level, 0.9, curve), WithinAbs (g, 1.0e-9));
        }
    }
}

TEST_CASE ("FET speed cap tracks timing changes on both sides of the detector")
{
    fet::SpeedCap cap;
    for (double pole : { 0.9, 0.999, 0.75, 0.9 })
    {
        for (int i = 0; i < 3; ++i)
        {
            CHECK (cap.fastest (pole, true) == std::pow (pole, fet::speedupMax));
            CHECK (cap.fastest (pole * 0.99, false) == std::pow (pole * 0.99, fet::speedupMax));
        }
    }
}

TEST_CASE ("FET loop: step's speed cap binds on attack and does not on a slow one")
{
    const clean::Curve curve { .thresholdDb = -20.0, .inverseRatio = 0.001, .kneeDb = 0.0, .rangeDb = 100.0 };
    // Attack, the cap binds: wanted = gainReduction (0) = 19.98, loop gives about 19.8, but step gives the cap.
    const double wanted = clean::gainReduction (0.0, curve);
    CHECK_THAT (wanted, WithinAbs (19.98, 1.0e-9));
    const double previous = 0.0, level = 0.0, pole = 0.9;
    fet::SpeedCap cap;
    const double fastest = std::pow (pole, fet::speedupMax);
    const double capped = fastest * previous + (1.0 - fastest) * wanted;
    const double solved = fet::loop (previous, level, pole, curve);
    REQUIRE (solved > capped);
    CHECK_THAT (fet::step (previous, level, wanted, pole, curve, cap), WithinAbs (capped, 1.0e-9));
    CHECK_THAT (capped, WithinAbs (6.871122, 1.0e-6));

    // Attack, the cap does not bind: 1/Ratio 0.5, loop and step both give 1.8181818….
    const clean::Curve slow { .thresholdDb = -20.0, .inverseRatio = 0.5, .kneeDb = 0.0, .rangeDb = 100.0 };
    const double slowWanted = clean::gainReduction (0.0, slow);
    const double slowLoop = fet::loop (previous, level, pole, slow);
    CHECK_THAT (slowLoop, WithinAbs (1.0 / 0.55, 1.0e-9));
    CHECK_THAT (fet::step (previous, level, slowWanted, pole, slow, cap), WithinAbs (slowLoop, 1.0e-9));
}

TEST_CASE ("FET loop: step's speed cap does not move a release past the loop")
{
    const clean::Curve curve { .thresholdDb = -20.0, .inverseRatio = 0.5, .kneeDb = 0.0, .rangeDb = 100.0 };
    const double previous = 10.0, level = -20.0, wanted = 0.0, pole = 0.9;
    fet::SpeedCap cap;
    const double fastest = std::pow (pole, fet::speedupMax);
    const double capped = fastest * previous + (1.0 - fastest) * wanted;
    const double solved = fet::loop (previous, level, pole, curve);
    CHECK_THAT (solved, WithinAbs (9.0, 1.0e-9));
    CHECK_THAT (fet::step (previous, level, wanted, pole, curve, cap), WithinAbs (9.0, 1.0e-9));
    CHECK (capped < 9.0); // the release must not be pulled to the cap's 6.561…
}
