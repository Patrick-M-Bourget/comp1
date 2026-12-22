#include "Measure.h"
#include "comp1/Latency.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <plugkit/Placement.h>

#include <array>
#include <cmath>
#include <optional>
#include <limits>
#include <string>
#include <vector>

using namespace comp1;

namespace
{

constexpr double sampleRate = 48000.0;
// Lengths of spectrumLength the coloured tone plays for, the last measured, as the lab measures its second.
constexpr int lengths = 8;

// A bin-centred sine near 1 kHz at levelDb, compressed on settings' Character by a steady Gain Reduction.
std::vector<float> colouredTone (const Settings& settings, double levelDb, double scale = 1.0)
{
    return test::steadilyCompressedTone (settings, sampleRate, test::toneBin (1000.0, sampleRate), levelDb, lengths, scale);
}
} // namespace

TEST_CASE ("At Colour 0% VCA adds no distortion: doubling the main input doubles the output bit for bit, under compression")
{
    // 10 dB of Gain Reduction, set by the Sidechain alone, so it is the same for both inputs.
    const double levelDb = test::levelForReductionDb (10.0);
    const auto once = colouredTone ({ .character = Character::VCA, .colour = 0.0 }, levelDb);
    const auto twice = colouredTone ({ .character = Character::VCA, .colour = 0.0 }, levelDb, 2.0);
    const auto tone = test::binCentredTone (test::toneBin (1000.0, sampleRate), levelDb, lengths);
    bool exact = true, compressed = false;
    for (std::size_t i = 0; i < once.size(); ++i)
    {
        exact = exact && twice[i] == 2.0f * once[i];
        compressed = compressed || std::abs (once[i]) < 0.5f * std::abs (tone[i]);
    }
    CHECK (exact);
    CHECK (compressed);

    // At Colour 100% the residual isn't linear in the input, so doubling it doesn't double the output.
    const auto colouredOnce = colouredTone ({ .character = Character::VCA, .colour = 100.0 }, levelDb);
    const auto colouredTwice = colouredTone ({ .character = Character::VCA, .colour = 100.0 }, levelDb, 2.0);
    bool doubled = true;
    for (std::size_t i = 0; i < colouredOnce.size(); ++i)
        doubled = doubled && colouredTwice[i] == 2.0f * colouredOnce[i];
    CHECK_FALSE (doubled);
}

TEST_CASE ("The detector never hears Colour: VCA's, FET's and Opto's Gain Reduction is the same at Colour 0% and 100%, in each Processing Mode")
{
    // FET's and Opto's loop too: it hears the detection signal times the gain, never the coloured output.
    const auto character = GENERATE (Character::VCA, Character::FET, Character::Opto);
    // Zero Latency, and High Quality with Colour oversampled.
    const auto mode = GENERATE (ProcessingMode::ZeroLatency, ProcessingMode::HighQuality);
    CAPTURE (static_cast<int> (character), static_cast<int> (mode));
    // Noise under deep compression, where Colour is at its most.
    const auto input = test::noise (2, 24000);
    const auto at = [&] (double colour) {
        return Settings { .character = character, .thresholdDb = -40.0, .colour = colour, .processingMode = mode, .oversampling = Oversampling::x4 };
    };
    const auto off = test::levelHistory (at (0.0), sampleRate, input);
    const auto full = test::levelHistory (at (100.0), sampleRate, input);
    REQUIRE (off.size() == full.size());
    bool same = true;
    for (std::size_t r = 0; r < off.size(); ++r)
        same = same && off[r].gainReductionDb == full[r].gainReductionDb && off[r].detectionLevelDb == full[r].detectionLevelDb;
    CHECK (same);
    CHECK (test::played (at (0.0), sampleRate, input) != test::played (at (100.0), sampleRate, input));
}

TEST_CASE ("Under Stereo Placement Mid or Side, Colour shapes only the part compressed and the other passes, in Zero Latency and oversampled", "[sweep]")
{
    const bool midLoud = GENERATE (true, false);
    // Zero Latency, and High Quality oversampled at 2x and 8x.
    const auto oversampling = GENERATE (std::optional<Oversampling> {}, std::optional { Oversampling::x2 }, std::optional { Oversampling::x8 });
    CAPTURE (midLoud, oversampling ? factorOf (*oversampling) : 0);
    // The compressed part: the tone at 20 dB of Gain Reduction, held steady by a mono Sidechain, which drives every
    // Placement; the other part, quiet noise.
    const int bin = test::toneBin (1000.0, sampleRate);
    const double levelDb = test::levelForReductionDb (20.0);
    const auto loud = test::binCentredTone (bin, levelDb, lengths);
    auto quiet = test::noise (1, static_cast<int> (loud.size())).front();
    for (auto& sample : quiet)
        sample *= 0.01f;
    test::Channels input (2);
    for (std::size_t i = 0; i < loud.size(); ++i)
    {
        const float mid = midLoud ? loud[i] : quiet[i], side = midLoud ? quiet[i] : loud[i];
        input[0].push_back (plugkit::decodeLeft (mid, side));
        input[1].push_back (plugkit::decodeRight (mid, side));
    }
    const auto sidechain = test::steadyLevel (1, static_cast<int> (loud.size()), levelDb - test::sineCalibrationDb);
    const Settings settings { .character = Character::VCA,
                              .colour = 100.0,
                              .detectionSource = DetectionSource::External,
                              .stereoPlacement = midLoud ? StereoPlacement::Mid : StereoPlacement::Side,
                              .processingMode = oversampling ? ProcessingMode::HighQuality : ProcessingMode::ZeroLatency,
                              .oversampling = oversampling.value_or (Oversampling::x1) };
    // High Quality's output, brought back in line with its input.
    const int latency = oversampling ? latencySamples (ProcessingMode::HighQuality, sampleRate) : 0;
    auto output = test::played (settings, sampleRate, input, { 512 }, &sidechain);
    for (auto& channel : output)
        channel.erase (channel.begin(), channel.begin() + latency);
    std::vector<float> loudOut;
    double largestChange = 0.0;
    for (std::size_t i = 0; i + static_cast<std::size_t> (latency) < loud.size(); ++i)
    {
        const auto encode = [midLoud] (const test::Channels& stereo, std::size_t n, bool loudPart) {
            return loudPart == midLoud ? plugkit::encodeMid (stereo[0][n], stereo[1][n]) : plugkit::encodeSide (stereo[0][n], stereo[1][n]);
        };
        loudOut.push_back (encode (output, i, true));
        largestChange = std::max (largestChange, std::abs (static_cast<double> (encode (output, i, false)) - encode (input, i, false)));
    }
    // The quiet part passes, but for the rounding of Left and Right, which carry the loud part, under 2.7 (+8.67 dB):
    // a float step there is 2^-22. Colour on Left and Right each, rather than on the part, would move it by its whole
    // change.
    CHECK (largestChange <= 0x1p-21);
    const auto spectrum = test::amplitudes (loudOut);
    const auto b = static_cast<std::size_t> (bin);
    CHECK (spectrum[3 * b] / spectrum[b] > 0.001);
}

TEST_CASE ("Colour adds a progressive residual at unity and compression ratios with exact bypass for every Character")
{
    const auto character = GENERATE (Character::Clean, Character::VCA, Character::FET, Character::Opto);
    const auto mode = GENERATE (ProcessingMode::HighQuality, ProcessingMode::ZeroLatency);
    const double peak = GENERATE (-18.0, -12.0);
    const double ratio = GENERATE (1.0, 4.0);
    Settings settings { .character = character, .ratio = ratio, .processingMode = mode, .oversampling = Oversampling::x4 };
    const test::Channels tone { test::binCentredTone (test::toneBin (1000.0, sampleRate), peak) };
    const auto dry = test::played (settings, sampleRate, tone);
    double previous = 0.0;
    for (double amount : { 25.0, 50.0, 75.0, 100.0 })
    {
        settings.colour = amount;
        const auto wet = test::played (settings, sampleRate, tone);
        double energy = 0.0;
        for (std::size_t i = wet[0].size() / 2; i < wet[0].size(); ++i)
        {
            const double d = wet[0][i] - dry[0][i];
            energy += d * d;
        }
        CHECK (energy > previous);
        previous = energy;
    }
    settings.colourEnabled = false;
    CHECK (test::played (settings, sampleRate, tone) == dry);
}
