#include "Audition.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

using namespace comp1;

// The tests feed ramps: channel 0 sample n is n + 1 and channel 1 is 1001 + n, so silence (0) and the two channels
// cannot be confused. A piece is cut into sizes of at most 16 samples, plugkit::runSamples at the pinned tag.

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
    std::vector<const float*> pointers;
    ConstAudioBlock block;

    Piece (const std::vector<std::vector<float>>& channels, int numSamples)
    {
        for (const auto& channel : channels)
            pointers.push_back (channel.data());
        block = { pointers.data(), static_cast<int> (pointers.size()), numSamples };
    }
};
} // namespace

TEST_CASE ("Audition stage: held under Stereo, a mono detection signal plays on every output channel and a stereo one on a mono output as the average")
{
    // (i) a mono detection signal plays on every channel of a stereo output
    {
        Audition audition;
        audition.prepare (48000.0, 2);
        audition.setHeld (true, true);

        std::vector<std::vector<float>> detectionChannels (1);
        detectionChannels[0].assign (16, 0.0f);
        for (int i = 0; i < 16; ++i)
            detectionChannels[0][static_cast<std::size_t> (i)] = static_cast<float> (i + 1);
        Piece detectionPiece (detectionChannels, 16);
        DetectionSignal detection { .channels = detectionPiece.block.channels, .numChannels = 1, .numSamples = 16 };

        std::vector<std::vector<float>> wetChannels (2, std::vector<float> (16, -7.0f));
        std::vector<float*> wetPointers (2);
        for (int ch = 0; ch < 2; ++ch)
            wetPointers[static_cast<std::size_t> (ch)] = wetChannels[static_cast<std::size_t> (ch)].data();
        AudioBlock wetBlock { wetPointers.data(), 2, 16 };

        audition.process (detection, wetBlock, false);

        std::vector<float> expected (16);
        for (int i = 0; i < 16; ++i)
            expected[static_cast<std::size_t> (i)] = static_cast<float> (i + 1);
        CHECK (wetChannels[0] == expected);
        CHECK (wetChannels[1] == expected);
    }

    // (ii) a stereo detection signal plays on a mono output as the average of its two channels
    {
        Audition audition;
        audition.prepare (48000.0, 1);
        audition.setHeld (true, true);

        std::vector<std::vector<float>> detectionChannels (2);
        detectionChannels[0].assign (16, 0.0f);
        detectionChannels[1].assign (16, 0.0f);
        for (int i = 0; i < 16; ++i)
        {
            detectionChannels[0][static_cast<std::size_t> (i)] = static_cast<float> (i + 1);
            detectionChannels[1][static_cast<std::size_t> (i)] = 3.0f * static_cast<float> (i + 1);
        }
        Piece detectionPiece (detectionChannels, 16);
        DetectionSignal detection { .channels = detectionPiece.block.channels, .numChannels = 2, .numSamples = 16 };

        std::vector<std::vector<float>> wetChannels (1, std::vector<float> (16, -7.0f));
        std::vector<float*> wetPointers (1);
        wetPointers[0] = wetChannels[0].data();
        AudioBlock wetBlock { wetPointers.data(), 1, 16 };

        audition.process (detection, wetBlock, false);

        std::vector<float> expected (16);
        for (int i = 0; i < 16; ++i)
            expected[static_cast<std::size_t> (i)] = 2.0f * static_cast<float> (i + 1);
        CHECK (wetChannels[0] == expected);
    }
}

TEST_CASE ("Audition stage: High Quality delays the detection signal by the Wet path's latency less one Oversampling section, and Zero Latency keeps the delay fed")
{
    const double sampleRate = 48000.0;
    const int totalSamples = 960;
    const int splitSamples = 480; // Zero Latency runs the first half, High Quality the second
    const int delay = wetPathLatencySamples (ProcessingMode::HighQuality, sampleRate) - oversamplingSectionSamples;

    // The detection signal, kept at full size so pieces can point into it.
    auto stream = rampChannels (0, totalSamples, 2);

    Audition audition;
    audition.prepare (sampleRate, 2);
    audition.setHeld (true, true);

    std::vector<float> zeroLatencyOut (static_cast<std::size_t> (splitSamples) * 2, 0.0f);
    std::vector<float> highQualityOut (static_cast<std::size_t> (totalSamples - splitSamples) * 2, 0.0f);

    const int sizes[3] { 16, 7, 1 };
    int sizeIndex = 0;
    int written = 0;
    while (written < totalSamples)
    {
        const int pieceSize = std::min (sizes[sizeIndex], totalSamples - written);
        ++sizeIndex;
        if (sizeIndex == 3)
            sizeIndex = 0;

        std::vector<const float*> pointers (2);
        for (int ch = 0; ch < 2; ++ch)
            pointers[static_cast<std::size_t> (ch)] = stream[static_cast<std::size_t> (ch)].data() + written;
        DetectionSignal detection { .channels = pointers.data(), .numChannels = 2, .numSamples = pieceSize };

        std::vector<std::vector<float>> wetChannels (2, std::vector<float> (static_cast<std::size_t> (pieceSize), 0.0f));
        std::vector<float*> wetPointers (2);
        for (int ch = 0; ch < 2; ++ch)
            wetPointers[static_cast<std::size_t> (ch)] = wetChannels[static_cast<std::size_t> (ch)].data();
        AudioBlock wetBlock { wetPointers.data(), 2, pieceSize };

        audition.process (detection, wetBlock, written >= splitSamples);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < pieceSize; ++i)
            {
                if (written < splitSamples)
                    zeroLatencyOut[static_cast<std::size_t> (written + i) * 2 + ch] = wetChannels[static_cast<std::size_t> (ch)][static_cast<std::size_t> (i)];
                else
                    highQualityOut[static_cast<std::size_t> ((written - splitSamples) + i) * 2 + ch] = wetChannels[static_cast<std::size_t> (ch)][static_cast<std::size_t> (i)];
            }
        written += pieceSize;
    }

    // Zero Latency: the Wet piece is the detection signal as heard, bit for bit.
    std::vector<float> expectedZeroLatency (static_cast<std::size_t> (splitSamples) * 2);
    for (int i = 0; i < splitSamples; ++i)
    {
        expectedZeroLatency[static_cast<std::size_t> (i) * 2 + 0] = stream[0][static_cast<std::size_t> (i)];
        expectedZeroLatency[static_cast<std::size_t> (i) * 2 + 1] = stream[1][static_cast<std::size_t> (i)];
    }
    CHECK (zeroLatencyOut == expectedZeroLatency);

    // High Quality: the Wet piece is the detection signal delayed by the Wet path's latency less one Oversampling section.
    std::vector<float> expectedHighQuality (static_cast<std::size_t> (totalSamples - splitSamples) * 2, 0.0f);
    for (int i = 0; i < totalSamples - splitSamples; ++i)
    {
        const int source = splitSamples + i - delay;
        if (source >= 0)
        {
            expectedHighQuality[static_cast<std::size_t> (i) * 2 + 0] = stream[0][static_cast<std::size_t> (source)];
            expectedHighQuality[static_cast<std::size_t> (i) * 2 + 1] = stream[1][static_cast<std::size_t> (source)];
        }
    }
    CHECK (highQualityOut == expectedHighQuality);
}
