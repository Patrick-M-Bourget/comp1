#include "Measure.h"
#include "comp1/Latency.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <plugkit/test/AllocationGuard.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

using namespace comp1;

TEST_CASE ("Mix blends aligned dry audio and the complete processed path in both modes", "[sweep]")
{
    const auto mode = GENERATE (ProcessingMode::ZeroLatency, ProcessingMode::HighQuality);
    const double rate = GENERATE (from_range (test::sampleRates()));
    const auto input = test::noise (2, 8192);
    Settings settings { .thresholdDb = -30.0, .colour = 70.0, .autoGain = true, .processingMode = mode, .lookaheadMs = 3.0 };
    const auto wet = test::played (settings, rate, input);
    const auto dry = test::delayed (input, latencySamples (mode, rate));
    CHECK (wet != dry);
    settings.mix = 0.0;
    CHECK (test::played (settings, rate, input) == dry);
    settings.mix = 0.25;
    const auto blend = test::played (settings, rate, input, { 1, 16, 23, 512 });
    double error = 0;
    for (std::size_t ch = 0; ch < dry.size(); ++ch)
        for (std::size_t i = 0; i < dry[ch].size(); ++i)
            error = std::max (error, std::abs (blend[ch][i] - (0.75 * dry[ch][i] + 0.25 * wet[ch][i])));
    CHECK (error < 1.e-6);
}
