#include "DryWet.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <limits>
#include <vector>

using namespace comp1;

// The tests feed ramps: channel 0 sample n is n + 1 and channel 1 is 1001 + n, so silence (0) and the two channels
// cannot be confused. Pieces cycle 16, 7, 1 samples; one CHECK per phase compares whole buffers.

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

// One piece of a ramp. The piece keeps its own slices, so the block is valid for the piece's lifetime.
// In an anonymous namespace: other test files define a Piece of their own, and two inline constructors of one name
// let the linker keep either (an ODR violation that crashed this file's tests on GitHub's macOS runners).
namespace
{
struct Piece
{
    std::vector<const float*> pointers;
    ConstAudioBlock block;
    std::vector<std::vector<float>> slices;

    Piece (const std::vector<std::vector<float>>& channels, int numSamples)
    {
        for (const auto& channel : channels)
        {
            slices.push_back (std::vector<float> (channel.begin(), channel.begin() + numSamples));
            pointers.push_back (slices.back().data());
        }
        block = { pointers.data(), static_cast<int> (pointers.size()), numSamples };
    }
};
} // namespace

TEST_CASE ("DryWet split delays the Dry path by the Wet path's latency in High Quality, by nothing in Zero Latency, and keeps the delay fed")
{
    constexpr double sampleRate = 48000.0;
    constexpr int total = 960; // 480 Zero Latency + 480 High Quality
    constexpr int phaseSize = 480;
    constexpr int pieceSizes[] = { 16, 7, 1 };

    const int latency = wetPathLatencySamples (ProcessingMode::HighQuality, sampleRate);
    REQUIRE (latency > 0);
    REQUIRE (latency <= phaseSize);

    const auto ramp = rampChannels (0, total, 2);

    DryWet dryWet;
    dryWet.prepare (sampleRate, 2, 16);
    dryWet.setLevels (0.0, -std::numeric_limits<double>::infinity(), true);

    std::vector<float> zeroLatencyOut0 (static_cast<std::size_t> (phaseSize));
    std::vector<float> zeroLatencyOut1 (static_cast<std::size_t> (phaseSize));
    std::vector<float> highQualityOut0 (static_cast<std::size_t> (phaseSize));
    std::vector<float> highQualityOut1 (static_cast<std::size_t> (phaseSize));

    int sizeIndex = 0;
    for (int phase = 0; phase < 2; ++phase)
    {
        const bool zeroLatency = phase == 0;
        const int phaseStart = phase * phaseSize;
        int cursor = 0;
        while (cursor < phaseSize)
        {
            const int size = pieceSizes[sizeIndex % 3];
            ++sizeIndex;
            const auto slice = rampChannels (phaseStart + cursor, size, 2);
            Piece piece (slice, size);
            dryWet.split (piece.block, zeroLatency ? ProcessingMode::ZeroLatency : ProcessingMode::HighQuality);

            std::vector<float> wet0 (static_cast<std::size_t> (size), 0.0f);
            std::vector<float> wet1 (static_cast<std::size_t> (size), 0.0f);
            std::vector<float*> wetPointers { wet0.data(), wet1.data() };
            AudioBlock wet { wetPointers.data(), 2, size };
            dryWet.sum (wet);

            auto& out0 = zeroLatency ? zeroLatencyOut0 : highQualityOut0;
            auto& out1 = zeroLatency ? zeroLatencyOut1 : highQualityOut1;
            for (int i = 0; i < size; ++i)
            {
                out0[static_cast<std::size_t> (cursor + i)] = wet0[static_cast<std::size_t> (i)];
                out1[static_cast<std::size_t> (cursor + i)] = wet1[static_cast<std::size_t> (i)];
            }
            cursor += size;
        }
    }

    const auto zeroExpected = [&ramp, phaseSize] {
        std::vector<float> expected (static_cast<std::size_t> (2 * phaseSize));
        for (int i = 0; i < phaseSize; ++i)
        {
            expected[static_cast<std::size_t> (i)] = ramp[0][static_cast<std::size_t> (i)];
            expected[static_cast<std::size_t> (phaseSize + i)] = ramp[1][static_cast<std::size_t> (i)];
        }
        return expected;
    }();
    std::vector<float> zeroActual (static_cast<std::size_t> (2 * phaseSize));
    for (int i = 0; i < phaseSize; ++i)
    {
        zeroActual[static_cast<std::size_t> (i)] = zeroLatencyOut0[static_cast<std::size_t> (i)];
        zeroActual[static_cast<std::size_t> (phaseSize + i)] = zeroLatencyOut1[static_cast<std::size_t> (i)];
    }
    CHECK (zeroActual == zeroExpected);

    const auto highExpected = [&ramp, phaseSize, latency] {
        std::vector<float> expected (static_cast<std::size_t> (2 * phaseSize));
        for (int i = 0; i < phaseSize; ++i)
        {
            const int source = phaseSize + i - latency;
            expected[static_cast<std::size_t> (i)] = ramp[0][static_cast<std::size_t> (source)];
            expected[static_cast<std::size_t> (phaseSize + i)] = ramp[1][static_cast<std::size_t> (source)];
        }
        return expected;
    }();
    std::vector<float> highActual (static_cast<std::size_t> (2 * phaseSize));
    for (int i = 0; i < phaseSize; ++i)
    {
        highActual[static_cast<std::size_t> (i)] = highQualityOut0[static_cast<std::size_t> (i)];
        highActual[static_cast<std::size_t> (phaseSize + i)] = highQualityOut1[static_cast<std::size_t> (i)];
    }
    CHECK (highActual == highExpected);
}

TEST_CASE ("DryWet sum leaves the Wet piece bit for bit at Dry Off and Wet 0 dB, and adds the two at both 0 dB")
{
    constexpr double sampleRate = 48000.0;

    DryWet dryWet;
    dryWet.prepare (sampleRate, 1, 16);

    const std::vector<float> input (16, 3.0f);
    const std::vector<float> wetOriginal { -0.0f, 0.5f, -2.0f, 1.5f, -1.5f, 2.5f, -3.5f, 4.5f, -5.5f, 6.5f, -7.5f, 8.5f, -9.5f, 10.5f, -11.5f, 12.5f };

    std::vector<std::vector<float>> inputChannels { input };
    Piece inputPiece (inputChannels, 16);

    dryWet.setLevels (-std::numeric_limits<double>::infinity(), 0.0, true);
    dryWet.split (inputPiece.block, ProcessingMode::ZeroLatency);
    std::vector<float> wetCopy (wetOriginal.begin(), wetOriginal.end());
    std::vector<float*> wetPointers { wetCopy.data() };
    AudioBlock wet { wetPointers.data(), 1, 16 };
    dryWet.sum (wet);
    CHECK (std::memcmp (wetCopy.data(), wetOriginal.data(), 16 * sizeof (float)) == 0);

    dryWet.setLevels (0.0, 0.0, true);
    dryWet.split (inputPiece.block, ProcessingMode::ZeroLatency);
    std::vector<float> wetFresh (wetOriginal.begin(), wetOriginal.end());
    std::vector<float*> wetFreshPointers { wetFresh.data() };
    AudioBlock wetFreshBlock { wetFreshPointers.data(), 1, 16 };
    dryWet.sum (wetFreshBlock);
    std::vector<float> expected (16);
    for (int i = 0; i < 16; ++i)
        expected[static_cast<std::size_t> (i)] = wetOriginal[static_cast<std::size_t> (i)] + 3.0f;
    CHECK (wetFresh == expected);
}
