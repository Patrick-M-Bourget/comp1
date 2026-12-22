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

TEST_CASE ("Oversampling reduces high frequency Colour aliasing on each Character", "[sweep]")
{
    constexpr double rate = 48000.0;
    const auto character = GENERATE (Character::Clean, Character::VCA, Character::FET, Character::Opto);
    const auto frequency = GENERATE (3133.0, 5071.0, 6971.0);
    const int bin = test::toneBin (frequency, rate);
    const test::Channels tone { test::binCentredTone (bin, -12.0) };
    const auto alias = [&] (Oversampling factor) {
        const Settings settings { .character = character, .ratio = 1.0, .colour = 100.0, .processingMode = ProcessingMode::HighQuality, .oversampling = factor };
        const auto wet = test::played (settings, rate, tone);
        return test::worstAliasDb (test::amplitudes (wet.front()), bin);
    };
    CAPTURE (frequency, static_cast<int> (character));
    const auto oversampled = alias (Oversampling::x8);
    CHECK (oversampled < alias (Oversampling::x1));
    CHECK (oversampled < -60.0);
}
