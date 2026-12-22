#include "Measure.h"
#include "comp1/Latency.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <utility>
#include <vector>

using namespace comp1;

namespace
{

// High Quality's latency at one sample rate and its two parts, in host samples.
struct Row
{
    double sampleRate;
    int highQuality, oversampling, lookahead;
};

const std::vector<Row>& table()
{
    static const std::vector<Row> rows {
        { 44100, 285, 64, 221 },  { 48000, 304, 64, 240 },     { 88200, 505, 64, 441 },
        { 96000, 544, 64, 480 },  { 176400, 946, 64, 882 }, { 192000, 1024, 64, 960 },
    };
    return rows;
}

} // namespace

TEST_CASE ("The latency table covers every sample rate comp1 supports")
{
    std::vector<double> rates;
    for (const auto& row : table())
        rates.push_back (row.sampleRate);
    CHECK (rates == test::sampleRates());
}

TEST_CASE ("Zero Latency reports 0, and High Quality reports the fixed lookahead and Colour delay, at every sample rate")
{
    const auto& row = GENERATE (from_range (table()));
    CAPTURE (row.sampleRate);
    CHECK (latencySamples (ProcessingMode::ZeroLatency, row.sampleRate) == 0);
    CHECK (latencySamples (ProcessingMode::HighQuality, row.sampleRate) == row.highQuality);
    CHECK (oversamplingReserveSamples == row.oversampling);
    CHECK (lookaheadBudgetSamples (row.sampleRate) == row.lookahead);
}

TEST_CASE ("The Wet path's delay up to the Dry/Wet sum is the Oversampling reserve and the Lookahead budget")
{
    const auto& row = GENERATE (from_range (table()));
    CAPTURE (row.sampleRate);
    CHECK (wetPathLatencySamples (ProcessingMode::ZeroLatency, row.sampleRate) == 0);
    CHECK (wetPathLatencySamples (ProcessingMode::HighQuality, row.sampleRate) == row.oversampling + row.lookahead);
}

namespace
{

// The largest Oversampling allowed at each sample rate, from python3 tools/dyn-lab/dynlab.py oversampling, copied as
// printed: the internal rate at or under 384 kHz (ADR 0001).
const std::vector<std::pair<double, Oversampling>>& oversamplingCaps()
{
    static const std::vector<std::pair<double, Oversampling>> rows {
        { 44100, Oversampling::x8 }, { 48000, Oversampling::x8 },   { 88200, Oversampling::x4 },
        { 96000, Oversampling::x4 }, { 176400, Oversampling::x2 }, { 192000, Oversampling::x2 },
    };
    return rows;
}

} // namespace

TEST_CASE ("The largest Oversampling allowed is dyn-lab's at every sample rate")
{
    std::vector<double> rates;
    for (const auto& [sampleRate, cap] : oversamplingCaps())
    {
        CAPTURE (sampleRate);
        CHECK (maxOversampling (sampleRate) == cap);
        rates.push_back (sampleRate);
    }
    CHECK (rates == test::sampleRates());
}

TEST_CASE ("One post-compression Colour section fills the Oversampling reserve")
{
    // dyn-lab's OVERSAMPLING_SECTION_SAMPLES: the two sections together take the whole reserve.
    CHECK (oversamplingSectionSamples == 64);
    CHECK (oversamplingSectionSamples == oversamplingReserveSamples);
}

TEST_CASE ("With every stage on, High Quality's impulse comes out at the reported latency, at every sample rate", "[sweep]")
{
    const double sampleRate = GENERATE (from_range (test::sampleRates()));
    const Settings settings {
                              .character = Character::VCA,
                              .ratio = 1.0,
                              .colour = 100.0,
                              .processingMode = ProcessingMode::HighQuality,
                              .lookaheadMs = parameterRanges::lookahead.high,
                              .oversampling = Oversampling::x8 };
    CHECK (test::impulseDelaySamples (settings, sampleRate) == latencySamples (ProcessingMode::HighQuality, sampleRate));
}
