#include "Vca.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using namespace comp1;
using Catch::Matchers::WithinAbs;

// The RMS Detection Level's 5 ms one-pole mean square, sine-calibrated: each case feeds a known signal, one
// process call per sample, and checks the reading in dB. Silence reads -infinity.

TEST_CASE ("VCA RMS reads -infinity for silence")
{
    vca::RmsLevel level;
    level.prepare (48000.0);
    CHECK (std::isinf (level.process (0.0f)));
    CHECK (level.process (0.0f) < 0.0);
    double silence = 0.0;
    for (int i = 0; i < 100; ++i)
        silence = level.process (0.0f);
    CHECK (std::isinf (silence));
    CHECK (silence < 0.0);
}

TEST_CASE ("VCA RMS covers 1 - 1/e of a step in 5 ms: at sample 240 at 48000, not at 239, and at sample 480 at 96000")
{
    // 10·log10(0.5·(1 - 1/e)) = -5.0023008, a mean square of 0.25·(1 - 1/e) at 5 ms.
    constexpr double target = -5.00230080291763;
    vca::RmsLevel level;
    level.prepare (48000.0);
    double reading = 0.0;
    for (int i = 1; i <= 240; ++i)
        reading = level.process (0.5f);
    CHECK_THAT (reading, WithinAbs (target, 1.0e-9));
    // One sample earlier it is lower, still ramping up.
    vca::RmsLevel earlier;
    earlier.prepare (48000.0);
    for (int i = 1; i < 240; ++i)
        reading = earlier.process (0.5f);
    CHECK (reading < target);
    // At 96000 the same 5 ms takes 480 samples.
    vca::RmsLevel doubled;
    doubled.prepare (96000.0);
    reading = 0.0;
    for (int i = 1; i <= 480; ++i)
        reading = doubled.process (0.5f);
    CHECK_THAT (reading, WithinAbs (target, 1.0e-9));
}

TEST_CASE ("VCA RMS reads 3.01 dB over a constant 0.5's peak level, and the same for -0.5")
{
    const double peakDb = 20.0 * std::log10 (0.5); // -6.0206, the 0.5 peak level
    for (const float value : { 0.5f, -0.5f })
    {
        vca::RmsLevel level;
        level.prepare (48000.0);
        double reading = 0.0;
        for (int i = 0; i < 4800; ++i)
            reading = level.process (value);
        CHECK_THAT (reading, WithinAbs (-3.0103, 1.0e-4));
        CHECK (std::abs (reading - peakDb - 3.0103) < 1.0e-2);
    }
}

TEST_CASE ("VCA RMS reads a 1 kHz sine's peak level, within 0.1 dB over the last 48 samples")
{
    vca::RmsLevel level;
    level.prepare (48000.0);
    constexpr int numSamples = 4800;
    for (int i = 0; i < numSamples; ++i)
    {
        const double sine = 0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / 48000.0);
        const double reading = level.process (static_cast<float> (sine));
        if (i >= numSamples - 48)
            CHECK_THAT (reading, WithinAbs (-6.0206, 0.1));
    }
}

TEST_CASE ("VCA RMS reset() returns silence to -infinity")
{
    vca::RmsLevel level;
    level.prepare (48000.0);
    for (int i = 0; i < 4800; ++i)
        level.process (0.5f);
    level.reset();
    const double reading = level.process (0.0f);
    CHECK (std::isinf (reading));
    CHECK (reading < 0.0);
}

TEST_CASE ("VCA RMS prepare() restarts from silence and the new sample rate")
{
    vca::RmsLevel level;
    level.prepare (48000.0);
    for (int i = 0; i < 4800; ++i)
        level.process (0.5f);
    level.prepare (96000.0);
    // The re-prepare restarts from silence: a step from silence, not from the old mean square.
    double reading = 0.0;
    for (int i = 1; i <= 480; ++i)
        reading = level.process (0.5f);
    CHECK_THAT (reading, WithinAbs (-5.00230080291763, 1.0e-9));
}
