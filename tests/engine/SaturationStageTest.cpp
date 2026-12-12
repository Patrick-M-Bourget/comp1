#include "SaturationStage.h"
#include "comp1/Engine.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

using namespace comp1;

// Both checks drive the stage the way the Engine does and compare whole buffers, one CHECK per channel, so the
// tests catch any drift in the residual or any sample leaking past the bypass. The input is 2 channels of
// 256 samples of 0.9f, 1 kHz, which at Drive 12 dB puts the driven signal well over the knee at 1.

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int numSamples = 256;
constexpr double driveDb = 12.0;

inline std::vector<float> inputSamples()
{
    std::vector<float> samples (static_cast<std::size_t> (numSamples));
    for (int i = 0; i < numSamples; ++i)
        samples[static_cast<std::size_t> (i)] = static_cast<float> (0.9f * std::sin (2.0 * std::numbers::pi * 1000.0 * i / sampleRate));
    return samples;
}

} // namespace

TEST_CASE ("SaturationStage off leaves audio bit for bit")
{
    SaturationStage stage;
    stage.prepare (sampleRate, 2);
    Settings s;
    s.driveDb = driveDb;
    s.saturation = false;
    stage.setSettings (s, true);

    CHECK (! stage.heardAt (SaturationPosition::After));
    CHECK (! stage.heardAt (SaturationPosition::Before));

    auto in0 = inputSamples();
    auto in1 = in0;
    auto out0 = in0;
    auto out1 = in1;
    std::vector<float*> channels { out0.data(), out1.data() };
    stage.process (SaturationPosition::After, AudioBlock { channels.data(), 2, numSamples });
    std::vector<float*> channelsB { out0.data(), out1.data() };
    stage.process (SaturationPosition::Before, AudioBlock { channelsB.data(), 2, numSamples });

    CHECK (std::memcmp (out0.data(), in0.data(), in0.size() * sizeof (float)) == 0);
    CHECK (std::memcmp (out1.data(), in1.data(), in1.size() * sizeof (float)) == 0);
}

TEST_CASE ("SaturationStage on at After adds the exact residual there only")
{
    SaturationStage stage;
    stage.prepare (sampleRate, 2);
    Settings s;
    s.driveDb = driveDb;
    s.saturation = true;
    stage.setSettings (s, true);

    CHECK (stage.heardAt (SaturationPosition::After));
    CHECK (! stage.heardAt (SaturationPosition::Before));

    auto in0 = inputSamples();
    auto in1 = in0;

    // Before the stage: untouched, bit for bit.
    auto before0 = in0;
    auto before1 = in1;
    std::vector<float*> channelsC { before0.data(), before1.data() };
    stage.process (SaturationPosition::Before, AudioBlock { channelsC.data(), 2, numSamples });
    CHECK (std::memcmp (before0.data(), in0.data(), in0.size() * sizeof (float)) == 0);
    CHECK (std::memcmp (before1.data(), in1.data(), in1.size() * sizeof (float)) == 0);

    // At the stage: each sample is x + r(g x) / g with r the channel's fresh ADAA residual, w = 1.0.
    const double g = plugkit::decibelsToGain (driveDb);
    auto out0 = in0;
    auto out1 = in1;
    std::vector<float*> channels { out0.data(), out1.data() };
    stage.process (SaturationPosition::After, AudioBlock { channels.data(), 2, numSamples });

    std::vector<float> expected0 (static_cast<std::size_t> (numSamples));
    std::vector<float> expected1 (static_cast<std::size_t> (numSamples));
    saturation::AntiAliased aa0, aa1;
    for (int i = 0; i < numSamples; ++i)
    {
        const double x = in0[static_cast<std::size_t> (i)];
        expected0[static_cast<std::size_t> (i)] = static_cast<float> (x + 1.0 * aa0.process (g * x) / g);
        const double y = in1[static_cast<std::size_t> (i)];
        expected1[static_cast<std::size_t> (i)] = static_cast<float> (y + 1.0 * aa1.process (g * y) / g);
    }

    CHECK (std::memcmp (out0.data(), expected0.data(), expected0.size() * sizeof (float)) == 0);
    CHECK (std::memcmp (out1.data(), expected1.data(), expected1.size() * sizeof (float)) == 0);

    int different = 0;
    for (int i = 0; i < numSamples; ++i)
        if (out0[static_cast<std::size_t> (i)] != in0[static_cast<std::size_t> (i)]) ++different;
    CHECK (different > 0);
}
