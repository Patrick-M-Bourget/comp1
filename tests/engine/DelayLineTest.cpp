#include "DelayLine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <vector>

using namespace comp1;

// The tests feed a ramp (sample n = n + 1, so silence (0) is distinct from every input) and check exact float
// equality, with absolute stream positions tracked across blocks.

static std::vector<float> rampBlock (int firstAbsoluteIndex, int size)
{
    std::vector<float> block (static_cast<std::size_t> (size));
    for (int i = 0; i < size; ++i)
        block[static_cast<std::size_t> (i)] = static_cast<float> (firstAbsoluteIndex + i + 1);
    return block;
}

TEST_CASE ("Delay Line delays by the full length in place")
{
    const int length = GENERATE (1, 5, 64);
    CAPTURE (length);
    const std::vector<int> blocks { 3, 7, 1, 20, 2, 30, 21, 7, 10 };

    DelayLine line;
    line.prepare (1, length);
    REQUIRE (line.getLength() == length);

    int absoluteIndex = 0;
    for (const int size : blocks)
    {
        auto samples = rampBlock (absoluteIndex, size);
        const auto original = samples;
        std::vector<float*> channels { samples.data() };
        AudioBlock block { channels.data(), 1, size };
        line.process (block);
        for (int i = 0; i < size; ++i)
        {
            const int n = absoluteIndex + i;
            const float expected = n < length ? 0.0f : static_cast<float> (n - length + 1);
            CAPTURE (n);
            CHECK (samples[static_cast<std::size_t> (i)] == expected);
        }
        absoluteIndex += size;
    }
}

TEST_CASE ("Delay Line passes delays from 0 to the length, and 0 passes the input through")
{
    const int delay = GENERATE (0, 1, 7, 8);
    CAPTURE (delay);
    constexpr int length = 8;
    const std::vector<int> blocks { 3, 7, 1, 20, 2 };

    DelayLine line;
    line.prepare (1, length);

    int absoluteIndex = 0;
    for (const int size : blocks)
    {
        auto in = rampBlock (absoluteIndex, size);
        std::vector<float> out (static_cast<std::size_t> (size), -1.0f);
        std::vector<const float*> inChannels { in.data() };
        std::vector<float*> outChannels { out.data() };
        ConstAudioBlock inBlock { inChannels.data(), 1, size };
        AudioBlock outBlock { outChannels.data(), 1, size };
        line.process (inBlock, outBlock, delay);
        for (int i = 0; i < size; ++i)
        {
            const int n = absoluteIndex + i;
            const float expected = n < delay ? 0.0f : static_cast<float> (n - delay + 1);
            CAPTURE (n);
            CHECK (out[static_cast<std::size_t> (i)] == expected);
        }
        absoluteIndex += size;
    }
}

TEST_CASE ("Delay Line leaves the input block untouched")
{
    DelayLine line;
    line.prepare (1, 8);

    auto in = rampBlock (0, 33);
    auto original = in;
    std::vector<float> out (static_cast<std::size_t> (in.size()), 0.0f);
    std::vector<const float*> inChannels { in.data() };
    std::vector<float*> outChannels { out.data() };
    const ConstAudioBlock inBlock { inChannels.data(), 1, 33 };
    AudioBlock outBlock { outChannels.data(), 1, 33 };
    line.process (inBlock, outBlock, 8);

    CHECK (in == original);
    for (int n = 0; n < 33; ++n)
    {
        const float expected = n < 8 ? 0.0f : static_cast<float> (n - 8 + 1);
        CAPTURE (n);
        CHECK (out[static_cast<std::size_t> (n)] == expected);
    }
}

TEST_CASE ("Delay Line delays channels independently, and works from one of its channels")
{
    DelayLine line;
    line.prepare (2, 8);

    std::vector<float> channelA = rampBlock (0, 33);
    std::vector<float> channelB (static_cast<std::size_t> (channelA.size()));
    for (int n = 0; n < 33; ++n)
        channelB[static_cast<std::size_t> (n)] = 1000.0f + static_cast<float> (n + 1);

    std::vector<float*> channels { channelA.data(), channelB.data() };
    AudioBlock block { channels.data(), 2, 33 };
    line.process (block);

    for (int n = 0; n < 33; ++n)
    {
        float expectedA;
        float expectedB;
        if (n < 8)
        {
            expectedA = 0.0f;
            expectedB = 0.0f;
        }
        else
        {
            expectedA = static_cast<float> (n - 8 + 1);
            expectedB = 1000.0f + static_cast<float> (n - 8 + 1);
        }
        CAPTURE (n);
        CHECK (channelA[static_cast<std::size_t> (n)] == expectedA);
        CHECK (channelB[static_cast<std::size_t> (n)] == expectedB);
    }

    // One of the two channels, processed from the same line, still works on its own.
    DelayLine line2;
    line2.prepare (2, 8);
    std::vector<float> channelC = rampBlock (0, 12);
    std::vector<float*> oneChannel { channelC.data() };
    AudioBlock oneBlock { oneChannel.data(), 1, 12 };
    line2.process (oneBlock);
    for (int n = 0; n < 12; ++n)
    {
        const float expected = n < 8 ? 0.0f : static_cast<float> (n - 8 + 1);
        CAPTURE (n);
        CHECK (channelC[static_cast<std::size_t> (n)] == expected);
    }
}

TEST_CASE ("Delay Line reads back written samples as history")
{
    DelayLine line;
    line.prepare (1, 5);

    auto written = rampBlock (0, 10);
    std::vector<const float*> writtenChannels { written.data() };
    const ConstAudioBlock writtenBlock { writtenChannels.data(), 1, 10 };
    line.write (writtenBlock);

    auto fed = rampBlock (10, 7);
    std::vector<float> out (static_cast<std::size_t> (fed.size()), -1.0f);
    std::vector<const float*> fedChannels { fed.data() };
    std::vector<float*> outChannels { out.data() };
    const ConstAudioBlock fedBlock { fedChannels.data(), 1, 7 };
    AudioBlock outBlock { outChannels.data(), 1, 7 };
    line.process (fedBlock, outBlock, 5);

    // The first outputs are the written samples' tail (stream positions 5..9), not silence.
    for (int n = 0; n < 7; ++n)
    {
        const int absoluteIndex = 10 + n;
        const float expected = static_cast<float> (absoluteIndex - 5 + 1);
        CAPTURE (absoluteIndex);
        CHECK (out[static_cast<std::size_t> (n)] == expected);
    }
}

TEST_CASE ("Delay Line starts silent again after re-prepare")
{
    DelayLine line;
    line.prepare (1, 8);

    std::vector<float> first = rampBlock (0, 12);
    std::vector<float*> firstChannels { first.data() };
    AudioBlock firstBlock { firstChannels.data(), 1, 12 };
    line.process (firstBlock);

    line.prepare (1, 8);
    REQUIRE (line.getLength() == 8);

    std::vector<float> second = rampBlock (0, 23);
    std::vector<float*> secondChannels { second.data() };
    AudioBlock secondBlock { secondChannels.data(), 1, 23 };
    line.process (secondBlock);
    for (int n = 0; n < 23; ++n)
    {
        const float expected = n < 8 ? 0.0f : static_cast<float> (n - 8 + 1);
        CAPTURE (n);
        CHECK (second[static_cast<std::size_t> (n)] == expected);
    }

    // Much smaller than the first phase: the position from the audio above must not outlive the new ring.
    line.prepare (1, 1);
    REQUIRE (line.getLength() == 1);

    std::vector<float> third = rampBlock (0, 10);
    std::vector<float*> thirdChannels { third.data() };
    AudioBlock thirdBlock { thirdChannels.data(), 1, 10 };
    line.process (thirdBlock);
    for (int n = 0; n < 10; ++n)
    {
        const float expected = n < 1 ? 0.0f : static_cast<float> (n - 1 + 1);
        CAPTURE (n);
        CHECK (third[static_cast<std::size_t> (n)] == expected);
    }
}

TEST_CASE ("Delay Line passes through with a negative length")
{
    DelayLine line;
    line.prepare (1, -5);
    REQUIRE (line.getLength() == 0);

    std::vector<float> samples = rampBlock (0, 12);
    const auto original = samples;
    std::vector<float*> channels { samples.data() };
    AudioBlock block { channels.data(), 1, 12 };
    line.process (block);

    CHECK (samples == original);
}
