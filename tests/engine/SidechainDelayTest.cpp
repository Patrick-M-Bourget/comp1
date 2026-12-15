#include "SidechainDelay.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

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

TEST_CASE ("Sidechain Delay returns the Zero Latency piece's own pointer")
{
    SidechainDelay delay;
    delay.prepare (16);

    auto channels = rampChannels (0, 5, 2);
    Piece piece (channels, 5);
    CHECK (delay.process (&piece.block, 5, false) == &piece.block);

    auto monoChannels = rampChannels (0, 4, 1);
    Piece monoPiece (monoChannels, 4);
    CHECK (delay.process (&monoPiece.block, 4, false) == &monoPiece.block);

    CHECK (delay.process (nullptr, 8, false) == nullptr);
}

TEST_CASE ("Sidechain Delay delays each channel by the full length in High Quality")
{
    const int length = GENERATE (1, 16, 64);
    CAPTURE (length);

    SidechainDelay delay;
    delay.prepare (length);

    const std::vector<int> sizes { 3, 16, 1, 9, 16, 7, 16, 9 };
    int nextAbsoluteIndex = 0;
    for (const int size : sizes)
    {
        auto channels = rampChannels (nextAbsoluteIndex, size, 2);
        Piece piece (channels, size);
        const ConstAudioBlock* hearing = delay.process (&piece.block, size, true);
        REQUIRE (hearing != nullptr);
        CHECK (hearing->numChannels == 2);
        CHECK (hearing->numSamples == size);
        for (int i = 0; i < size; ++i)
        {
            const int n = nextAbsoluteIndex + i;
            // 0 before the length's worth of silence behind the piece; the input at n - length after that.
            const float expected0 = n < length ? 0.0f : static_cast<float> (n - length + 1);
            const float expected1 = n < length ? 0.0f : 1001.0f + static_cast<float> (n - length);
            CAPTURE (n);
            CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == expected0);
            CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == expected1);
        }
        nextAbsoluteIndex += size;
    }
}

TEST_CASE ("Sidechain Delay delays a mono piece, and feeds both delay channels from it")
{
    const int length = 8;

    SidechainDelay delay;
    delay.prepare (length);

    // A mono stream: pieces of 3, 6 and 6, absolute positions 0..14.
    const std::vector<int> monoPieces { 3, 6, 6 };
    int nextAbsoluteIndex = 0;
    for (const int size : monoPieces)
    {
        auto channels = rampChannels (nextAbsoluteIndex, size, 1);
        Piece piece (channels, size);
        const ConstAudioBlock* hearing = delay.process (&piece.block, size, true);
        REQUIRE (hearing != nullptr);
        CHECK (hearing->numChannels == 1);
        CHECK (hearing->numSamples == size);
        for (int i = 0; i < size; ++i)
        {
            const int n = nextAbsoluteIndex + i;
            const float expected = n < length ? 0.0f : static_cast<float> (n - length + 1);
            CAPTURE (n);
            CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == expected);
        }
        nextAbsoluteIndex += size;
    }
    REQUIRE (nextAbsoluteIndex == 15);

    // Stereo pieces after the mono stream: both delay channels hold the mono stream, so the first 8 outputs are
    // the mono channel's samples at positions 7..14, on both channels.
    auto stereoChannels = rampChannels (15, 8, 2);
    Piece stereoPiece (stereoChannels, 8);
    const ConstAudioBlock* hearing = delay.process (&stereoPiece.block, 8, true);
    REQUIRE (hearing != nullptr);
    CHECK (hearing->numChannels == 2);
    CHECK (hearing->numSamples == 8);
    for (int i = 0; i < 8; ++i)
    {
        const float expected = static_cast<float> (7 + i + 1);
        CAPTURE (i);
        CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == expected);
        CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == expected);
    }
}

TEST_CASE ("Sidechain Delay returns nothing over silence, then drains the old ramp and the new one")
{
    const int length = 16;

    SidechainDelay delay;
    delay.prepare (length);

    // A ramp of 16 samples, in pieces of 3 and 13: every output is 0, the delay is not yet filled.
    int nextAbsoluteIndex = 0;
    for (const int size : { 3, 13 })
    {
        auto channels = rampChannels (nextAbsoluteIndex, size, 2);
        Piece piece (channels, size);
        const ConstAudioBlock* hearing = delay.process (&piece.block, size, true);
        REQUIRE (hearing != nullptr);
        REQUIRE (hearing->numChannels == 2);
        REQUIRE (hearing->numSamples == size);
        for (int i = 0; i < size; ++i)
        {
            const int n = nextAbsoluteIndex + i;
            CAPTURE (n);
            CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == 0.0f);
            CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == 0.0f);
        }
        nextAbsoluteIndex += size;
    }
    REQUIRE (nextAbsoluteIndex == 16);

    // 8 samples of nothing connected: the delay is fed silence and the returned block is gone.
    CHECK (delay.process (nullptr, 8, true) == nullptr);
    nextAbsoluteIndex += 8;
    REQUIRE (nextAbsoluteIndex == 24);

    // A new ramp of 32 samples. The output is the old ramp's last 8 samples, then 8 zeros, then the new ramp.
    auto newRampChannels = [&] (int size)
    {
        std::vector<std::vector<float>> channels (2, std::vector<float> (static_cast<std::size_t> (size)));
        for (int j = nextAbsoluteIndex; j < nextAbsoluteIndex + size; ++j)
        {
            channels[0][static_cast<std::size_t> (j - nextAbsoluteIndex)] = static_cast<float> (j - 24 + 1);
            channels[1][static_cast<std::size_t> (j - nextAbsoluteIndex)] = 1001.0f + static_cast<float> (j - 24);
        }
        return channels;
    };
    for (const int size : { 16, 16 })
    {
        auto channels = newRampChannels (size);
        Piece piece (channels, size);
        const ConstAudioBlock* hearing = delay.process (&piece.block, size, true);
        REQUIRE (hearing != nullptr);
        REQUIRE (hearing->numChannels == 2);
        REQUIRE (hearing->numSamples == size);
        for (int i = 0; i < size; ++i)
        {
            const int n = nextAbsoluteIndex + i;
            const int j = n - length;
            // The input at position j: the old ramp for j < 16, silence for 16 <= j < 24, the new ramp after.
            const float expected0 = j < 16 ? static_cast<float> (j + 1) : (j < 24 ? 0.0f : static_cast<float> (j - 24 + 1));
            const float expected1 = j < 16 ? 1001.0f + static_cast<float> (j) : (j < 24 ? 0.0f : 1001.0f + static_cast<float> (j - 24));
            CAPTURE (n);
            CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == expected0);
            CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == expected1);
        }
        nextAbsoluteIndex += size;
    }
    REQUIRE (nextAbsoluteIndex == 56);
}

TEST_CASE ("Sidechain Delay feeds the delay in Zero Latency, and High Quality reads it back")
{
    const int length = 8;

    SidechainDelay delay;
    delay.prepare (length);

    auto channels = rampChannels (0, 16, 2);
    Piece piece (channels, 16);
    CHECK (delay.process (&piece.block, 16, false) == &piece.block);

    auto nextChannels = rampChannels (16, 8, 2);
    Piece nextPiece (nextChannels, 8);
    const ConstAudioBlock* hearing = delay.process (&nextPiece.block, 8, true);
    REQUIRE (hearing != nullptr);
    CHECK (hearing->numChannels == 2);
    CHECK (hearing->numSamples == 8);
    for (int i = 0; i < 8; ++i)
    {
        // The first 8 outputs are the Zero Latency audio's last 8 samples (positions 8..15).
        const float expected0 = static_cast<float> (8 + i + 1);
        const float expected1 = 1001.0f + static_cast<float> (8 + i);
        CAPTURE (i);
        CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == expected0);
        CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == expected1);
    }
}

TEST_CASE ("Sidechain Delay writes silence in Zero Latency when nothing is connected")
{
    const int length = 8;

    SidechainDelay delay;
    delay.prepare (length);

    // Fill the delay with an 8-sample ramp first.
    auto channels = rampChannels (0, 8, 2);
    Piece piece (channels, 8);
    CHECK (delay.process (&piece.block, 8, false) == &piece.block);

    // 8 samples of nothing connected in Zero Latency.
    CHECK (delay.process (nullptr, 8, false) == nullptr);

    // High Quality: the first 8 outputs are silence, not the ramp.
    auto newChannels = rampChannels (8, 8, 2);
    Piece newPiece (newChannels, 8);
    const ConstAudioBlock* hearing = delay.process (&newPiece.block, 8, true);
    REQUIRE (hearing != nullptr);
    REQUIRE (hearing->numChannels == 2);
    REQUIRE (hearing->numSamples == 8);
    for (int i = 0; i < 8; ++i)
    {
        CAPTURE (i);
        CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == 0.0f);
        CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == 0.0f);
    }
}

TEST_CASE ("Sidechain Delay starts silent again after re-prepare")
{
    SidechainDelay delay;
    delay.prepare (16);

    auto firstChannels = rampChannels (0, 16, 2);
    Piece firstPiece (firstChannels, 16);
    const ConstAudioBlock* hearing = delay.process (&firstPiece.block, 16, true);
    REQUIRE (hearing != nullptr);
    for (int i = 0; i < 16; ++i)
        CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == 0.0f);

    delay.prepare (4);

    auto secondChannels = rampChannels (0, 12, 2);
    Piece secondPiece (secondChannels, 12);
    hearing = delay.process (&secondPiece.block, 12, true);
    REQUIRE (hearing != nullptr);
    REQUIRE (hearing->numChannels == 2);
    REQUIRE (hearing->numSamples == 12);
    for (int i = 0; i < 12; ++i)
    {
        const int n = i;
        const float expected0 = n < 4 ? 0.0f : static_cast<float> (n - 4 + 1);
        const float expected1 = n < 4 ? 0.0f : 1001.0f + static_cast<float> (n - 4);
        CAPTURE (n);
        CHECK (hearing->channels[0][static_cast<std::size_t> (i)] == expected0);
        CHECK (hearing->channels[1][static_cast<std::size_t> (i)] == expected1);
    }
}
