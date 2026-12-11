#include "OversampledSection.h"

#include "comp1/Latency.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace comp1;

// Every check is exact bit equality at 48000 Hz: the whole output buffer against a buffer built from the
// input, channel for channel, with std::memcmp (it keeps the sign of -0.0f, which a float comparison would not).
// The tests drive the section the way the Engine does: startRun() before every piece, each piece at most the
// prepared size. The residual is silent throughout (heard false), so the section is the linear part alone.

namespace
{

constexpr int sampleCount = 1000;

std::vector<float> inputAt (int channel)
{
    std::vector<float> out (static_cast<std::size_t> (sampleCount));
    for (int n = 0; n < sampleCount; ++n)
    {
        const float v = 0.5f * std::sin (0.01f * static_cast<float> (n));
        out[static_cast<std::size_t> (n)] = channel == 0 ? v : -v;
    }
    for (const auto i : { 200, 333, 777 })
        out[static_cast<std::size_t> (i)] = -0.0f;
    return out;
}

std::vector<float> expectedAt (const std::vector<float>& in)
{
    std::vector<float> out (static_cast<std::size_t> (sampleCount), 0.0f);
    for (int n = 64; n < sampleCount; ++n)
        out[static_cast<std::size_t> (n)] = in[static_cast<std::size_t> (n - 64)];
    return out;
}

std::vector<float> zeros (int n)
{
    return std::vector<float> (static_cast<std::size_t> (n), 0.0f);
}

bool sameBits (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size()
           && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
}

bool bothChannelsBitForBit (const std::vector<float>& a0, const std::vector<float>& b0,
                            const std::vector<float>& a1, const std::vector<float>& b1)
{
    return sameBits (a0, b0) && sameBits (a1, b1);
}

} // namespace

TEST_CASE ("OversampledSection silent is a 64-sample delay bit for bit")
{
    for (const auto oversampling : { Oversampling::x1, Oversampling::x2, Oversampling::x4, Oversampling::x8 })
    {
        OversampledSection section;
        section.prepare (48000.0, 2, 64);
        section.setOversampling (oversampling, true);
        auto in0 = inputAt (0);
        auto in1 = inputAt (1);
        const auto expected0 = expectedAt (in0);
        const auto expected1 = expectedAt (in1);
        const int cuts[] { 1, 16, 64, 7 };
        int placed = 0;
        int cutIndex = 0;
        while (placed < sampleCount)
        {
            const int n = std::min (sampleCount - placed, cuts[cutIndex % 4]);
            float* pieceChannels[2] { in0.data() + placed, in1.data() + placed };
            AudioBlock block { pieceChannels, 2, n };
            section.startRun();
            section.process (block, false, [] (ConstAudioBlock, double* const*, int) { return false; });
            placed += n;
            ++cutIndex;
        }
        CHECK (bothChannelsBitForBit (in0, expected0, in1, expected1));
    }
}

TEST_CASE ("OversampledSection write fills the delay")
{
    OversampledSection section;
    section.prepare (48000.0, 2, 64);
    auto channel0 = std::vector<float> (100);
    auto channel1 = std::vector<float> (100);
    for (int n = 0; n < 100; ++n)
    {
        const float v = 0.01f * static_cast<float> (n + 1);
        channel0[static_cast<std::size_t> (n)] = v;
        channel1[static_cast<std::size_t> (n)] = v;
    }
    const float* firstChannels[2] { channel0.data(), channel1.data() };
    const float* secondChannels[2] { channel0.data() + 64, channel1.data() + 64 };
    section.write ({ firstChannels, 2, 64 });
    section.write ({ secondChannels, 2, 36 });
    section.startRun();
    auto out0 = zeros (64);
    auto out1 = zeros (64);
    float* outChannels[2] { out0.data(), out1.data() };
    AudioBlock block { outChannels, 2, 64 };
    section.process (block, false, [] (ConstAudioBlock, double* const*, int) { return false; });
    std::vector<float> expected (64);
    for (int i = 0; i < 64; ++i)
        expected[static_cast<std::size_t> (i)] = 0.01f * static_cast<float> (36 + i + 1);
    CHECK (bothChannelsBitForBit (out0, expected, out1, expected));
}
