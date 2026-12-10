#include "GlidingGain.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace comp1;

namespace
{

using Samples = std::vector<std::vector<float>>;

// audio through gain in place, cut into blocks of the sizes given, in turn.
static void processInBlocks (GlidingGain& gain, Samples& audio, const std::vector<int>& cuts)
{
    const int numSamples = static_cast<int> (audio.front().size());
    std::vector<float*> channels (audio.size());
    for (int start = 0, block = 0; start < numSamples; ++block)
    {
        const int count = std::min (cuts[static_cast<std::size_t> (block) % cuts.size()], numSamples - start);
        for (std::size_t ch = 0; ch < audio.size(); ++ch)
            channels[ch] = audio[ch].data() + start;
        gain.process ({ channels.data(), static_cast<int> (channels.size()), count });
        start += count;
    }
}

// Audio through a fresh GlidingGain, prepared at sampleRate, with the target set up front, cut as cuts.
static Samples rendered (const Samples& audio, double sampleRate, const std::vector<int>& cuts, double targetDb, bool snap)
{
    auto out = audio;
    GlidingGain gain;
    gain.prepare (sampleRate);
    gain.setTargetDb (targetDb, snap);
    processInBlocks (gain, out, cuts);
    return out;
}

} // namespace

TEST_CASE ("Gliding Gain: after prepare, 0 dB leaves the audio bit for bit")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0);
    CAPTURE (sampleRate);

    const auto values = std::vector<float> { 0.3f, -0.71f, 1e-3f, 0.999f, 0.5f, -0.25f };
    Samples input (2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 8; ++i)
            input[static_cast<std::size_t> (ch)].push_back (values[static_cast<std::size_t> ((ch * 3 + i) % values.size())]);

    auto audio = input;
    GlidingGain gain;
    gain.prepare (sampleRate);
    gain.setTargetDb (0.0, false);
    processInBlocks (gain, audio, { 2 });
    CHECK (audio == input);

    // Glide to -20 dB and settle, then back to 0 dB and settle again: bit for bit again.
    Samples settling (2, std::vector<float> (48000, 0.5f));
    gain.setTargetDb (-20.0, false);
    processInBlocks (gain, settling, { 48000 });
    gain.setTargetDb (0.0, false);
    processInBlocks (gain, settling, { 48000 });
    auto rest = input;
    processInBlocks (gain, rest, { 16 });
    CHECK (rest == input);
}

TEST_CASE ("Gliding Gain: with snap the new gain applies from the first sample")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0);
    CAPTURE (sampleRate);

    const auto values = std::vector<float> { 0.3f, -0.71f, 1e-3f, 0.999f };
    Samples input (2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 64; ++i)
            input[static_cast<std::size_t> (ch)].push_back (values[static_cast<std::size_t> ((ch + i) % values.size())]);

    auto audio = input;
    GlidingGain gain;
    gain.prepare (sampleRate);
    gain.setTargetDb (-6.0, true);
    processInBlocks (gain, audio, { 64 });

    for (std::size_t ch = 0; ch < audio.size(); ++ch)
        for (std::size_t i = 0; i < audio[ch].size(); ++i)
            CHECK (audio[ch][i] == static_cast<float> (plugkit::decibelsToGain (-6.0) * input[ch][i]));
}

TEST_CASE ("Gliding Gain: without snap it glides from the old gain and arrives")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0);
    CAPTURE (sampleRate);

    Samples input { std::vector<float> (48000, 1.0f) };
    auto audio = input;
    GlidingGain gain;
    gain.prepare (sampleRate);
    gain.setTargetDb (-20.0, false);
    processInBlocks (gain, audio, { 48000 });

    REQUIRE (audio[0].size() == 48000);
    CHECK (audio[0][0] < 1.0f);
    CHECK (audio[0][0] > 0.1f);
    for (std::size_t i = 1; i < audio[0].size(); ++i)
        CHECK (audio[0][i] <= audio[0][i - 1]);
    const auto goal = static_cast<float> (plugkit::decibelsToGain (-20.0));
    for (std::size_t i = 48000 - 100; i < 48000; ++i)
        CHECK (audio[0][i] == goal);
}

TEST_CASE ("Gliding Gain: every channel gets the same gain")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0);
    CAPTURE (sampleRate);

    Samples input (2, std::vector<float> (512, 0.5f));
    auto audio = input;
    GlidingGain gain;
    gain.prepare (sampleRate);
    gain.setTargetDb (-12.0, false);
    processInBlocks (gain, audio, { 512 });

    for (std::size_t i = 0; i < audio[0].size(); ++i)
        CHECK (audio[0][i] == audio[1][i]);
}

TEST_CASE ("Gliding Gain: however the audio is cut, the output is the same")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0);
    CAPTURE (sampleRate);

    Samples input (2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 4000; ++i)
            input[static_cast<std::size_t> (ch)].push_back (0.5f * std::sin (i * 0.01) + (ch == 0 ? 0.0f : 0.1f));
    const auto whole = rendered (input, sampleRate, { 4000 }, -18.0, false);
    const auto piecemeal = rendered (input, sampleRate, { 1, 7, 64, 333 }, -18.0, false);
    const auto oneByOne = rendered (input, sampleRate, { 1 }, -18.0, false);
    CHECK (whole == piecemeal);
    CHECK (whole == oneByOne);
}
