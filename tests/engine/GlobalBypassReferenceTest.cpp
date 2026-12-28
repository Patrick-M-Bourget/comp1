#include "GlobalBypass.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstring>
#include <vector>

using namespace comp1;

// The tests feed ramps: channel 0 sample n is n + 1 and channel 1 is 1001 + n, so silence (0) and the two channels
// cannot be confused. Pieces cycle 16, 7 and 1 samples, plugkit::runSamples at the pinned tag, so run-size boundaries
// are exercised.

static std::vector<std::vector<float>> rampChannels (int firstAbsoluteIndex, int size, int numChannels)
{
    std::vector<std::vector<float>> channels (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (size)));
    for (int i = 0; i < size; ++i)
    {
        const int n = firstAbsoluteIndex + i;
        channels[0][static_cast<std::size_t> (i)] = static_cast<float> (n + 1);
        if (numChannels > 1)
            channels[1][static_cast<std::size_t> (i)] = 1001.0f + static_cast<float> (n);
    }
    return channels;
}

// In an anonymous namespace: other test files define a Piece of their own, and two inline constructors of one name
// let the linker keep either (an ODR violation that crashed this file's tests on GitHub's macOS runners).
namespace
{
struct Piece
{
    std::vector<float*> pointers;
    AudioBlock block;

    Piece (std::vector<std::vector<float>>& channels, int numSamples)
    {
        for (auto& channel : channels)
            pointers.push_back (channel.data());
        block = { pointers.data(), static_cast<int> (pointers.size()), numSamples };
    }
};
} // namespace

TEST_CASE ("GlobalBypass on plays the input delayed by the latency in High Quality, by nothing in Zero Latency, and keeps the delay fed")
{
    const int numChannels = 2;
    const double sampleRate = 48000.0;
    const int latency = latencySamples (ProcessingMode::HighQuality, sampleRate);

    GlobalBypass globalBypass;
    globalBypass.prepare (sampleRate, numChannels);
    globalBypass.setOn (true, true);

    const int zeroLatencySamples = 480;
    const int totalSamples = 960;
    const std::vector<int> pieceSizes { 16, 7, 1 };

    const auto input = rampChannels (0, totalSamples, numChannels);

    std::vector<std::vector<float>> output (static_cast<std::size_t> (numChannels), std::vector<float> (totalSamples));

    int absoluteIndex = 0;
    int pieceIndex = 0;
    while (absoluteIndex < totalSamples)
    {
        const auto mode = absoluteIndex < zeroLatencySamples ? ProcessingMode::ZeroLatency : ProcessingMode::HighQuality;
        const int size = std::min (pieceSizes[static_cast<std::size_t> (pieceIndex % pieceSizes.size())], totalSamples - absoluteIndex);

        std::vector<std::vector<float>> pieceChannels (static_cast<std::size_t> (numChannels));
        for (int ch = 0; ch < numChannels; ++ch)
            pieceChannels[static_cast<std::size_t> (ch)].assign (input[static_cast<std::size_t> (ch)].begin() + absoluteIndex,
                                                                input[static_cast<std::size_t> (ch)].begin() + absoluteIndex + size);
        Piece piece (pieceChannels, size);
        std::vector<const float*> takenPointers (piece.pointers.begin(), piece.pointers.end());
        ConstAudioBlock taken { takenPointers.data(), static_cast<int> (takenPointers.size()), size };
        globalBypass.takeInput (taken, mode);

        std::vector<std::vector<float>> processedChannels (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (size), 0.0f));
        Piece processed (processedChannels, size);
        globalBypass.process (processed.block);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < size; ++i)
                output[static_cast<std::size_t> (ch)][static_cast<std::size_t> (absoluteIndex + i)] = processedChannels[static_cast<std::size_t> (ch)][static_cast<std::size_t> (i)];

        absoluteIndex += size;
        pieceIndex += 1;
    }

    std::vector<float> expectedCh0 (totalSamples);
    std::vector<float> expectedCh1 (totalSamples);
    for (int n = 0; n < totalSamples; ++n)
    {
        if (n < zeroLatencySamples)
        {
            expectedCh0[static_cast<std::size_t> (n)] = input[0][static_cast<std::size_t> (n)];
            expectedCh1[static_cast<std::size_t> (n)] = input[1][static_cast<std::size_t> (n)];
        }
        else if (n >= latency)
        {
            expectedCh0[static_cast<std::size_t> (n)] = input[0][static_cast<std::size_t> (n - latency)];
            expectedCh1[static_cast<std::size_t> (n)] = input[1][static_cast<std::size_t> (n - latency)];
        }
        else
        {
            expectedCh0[static_cast<std::size_t> (n)] = 0.0f;
            expectedCh1[static_cast<std::size_t> (n)] = 0.0f;
        }
    }

    auto phase = [&] (int begin, int end)
    {
        std::vector<float> actualCh0 (output[0].begin() + begin, output[0].begin() + end);
        std::vector<float> actualCh1 (output[1].begin() + begin, output[1].begin() + end);
        std::vector<float> expectedCh0Out (expectedCh0.begin() + begin, expectedCh0.begin() + end);
        std::vector<float> expectedCh1Out (expectedCh1.begin() + begin, expectedCh1.begin() + end);
        return actualCh0 == expectedCh0Out && actualCh1 == expectedCh1Out;
    };

    CHECK (phase (0, zeroLatencySamples));
    CHECK (phase (zeroLatencySamples, totalSamples));
}

TEST_CASE ("GlobalBypass off leaves the processed piece bit for bit")
{
    const int numChannels = 2;
    const double sampleRate = 48000.0;

    GlobalBypass globalBypass;
    globalBypass.prepare (sampleRate, numChannels);
    globalBypass.setOn (true, true);
    globalBypass.setOn (false, true);

    auto channels = rampChannels (0, 16, numChannels);
    std::vector<const float*> takenPointers { channels[0].data(), channels[1].data() };
    ConstAudioBlock taken { takenPointers.data(), static_cast<int> (takenPointers.size()), 16 };

    std::vector<float> ch0 = { -0.0f, 0.5f, -2.0f, 1.5f, -0.5f, 2.0f, 0.25f, -1.0f, 3.0f, -1.5f, 0.75f, 0.0f, -2.5f, 1.0f, -0.25f, 2.5f };
    std::vector<float> ch1 = { -0.0f, -2.0f, 0.5f, -1.0f, 2.0f, -0.5f, 1.5f, 0.25f, -2.5f, 0.75f, -1.5f, 0.0f, 2.5f, -1.0f, 1.0f, -0.25f };

    globalBypass.takeInput (taken, ProcessingMode::ZeroLatency);

    const std::vector<float> beforeCh0 = ch0;
    const std::vector<float> beforeCh1 = ch1;

    std::vector<float*> processedPointers { ch0.data(), ch1.data() };
    AudioBlock processed { processedPointers.data(), numChannels, 16 };
    globalBypass.process (processed);

    CHECK (std::memcmp (ch0.data(), beforeCh0.data(), ch0.size() * sizeof (float)) == 0);
    CHECK (std::memcmp (ch1.data(), beforeCh1.data(), ch1.size() * sizeof (float)) == 0);
}

TEST_CASE ("GlobalBypass keeps the latency reference warm while off")
{
    GlobalBypass bypass;
    bypass.prepare (48000.0, 1);
    bypass.setOn (false, true);
    const int latency = latencySamples (ProcessingMode::HighQuality, 48000.0);
    REQUIRE (latency > 0);
    for (int i = 0; i <= latency; ++i)
    {
        const float input = static_cast<float> (i + 1);
        const float* in = &input;
        float output = -1.0f;
        float* out = &output;
        if (i == latency)
            bypass.setOn (true, true);
        bypass.takeInput ({ &in, 1, 1 }, ProcessingMode::HighQuality);
        bypass.process ({ &out, 1, 1 });
        CHECK (output == (i == latency ? 1.0f : -1.0f));
    }
}
