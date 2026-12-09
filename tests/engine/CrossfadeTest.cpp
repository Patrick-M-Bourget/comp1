#include "Crossfade.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

using namespace comp1;

// The tests use 2 channels with different content in both piece and reference, so a channel mix-up shows:
// piece ch0 = n + 1, ch1 = -(n + 1); reference ch0 = 1000 + n, ch1 = 0.5 n. Buffers stay short (256 samples) so the
// focus run stays inside comp1's CI budget.

static std::vector<float> pieceChannel0 (int firstAbsoluteIndex, int size)
{
    std::vector<float> ch (static_cast<std::size_t> (size));
    for (int n = 0; n < size; ++n)
        ch[static_cast<std::size_t> (n)] = static_cast<float> (firstAbsoluteIndex + n + 1);
    return ch;
}

static std::vector<float> pieceChannel1 (int firstAbsoluteIndex, int size)
{
    std::vector<float> ch (static_cast<std::size_t> (size));
    for (int n = 0; n < size; ++n)
        ch[static_cast<std::size_t> (n)] = -(static_cast<float> (firstAbsoluteIndex + n + 1));
    return ch;
}

static std::vector<float> referenceChannel0 (int firstAbsoluteIndex, int size)
{
    std::vector<float> ch (static_cast<std::size_t> (size));
    for (int n = 0; n < size; ++n)
        ch[static_cast<std::size_t> (n)] = 1000.0f + static_cast<float> (firstAbsoluteIndex + n);
    return ch;
}

static std::vector<float> referenceChannel1 (int firstAbsoluteIndex, int size)
{
    std::vector<float> ch (static_cast<std::size_t> (size));
    for (int n = 0; n < size; ++n)
        ch[static_cast<std::size_t> (n)] = 0.5f * static_cast<float> (firstAbsoluteIndex + n);
    return ch;
}

// Raw bits, so NaN and inf survive the comparison.
static std::vector<uint32_t> bitsOf (const std::vector<float>& ch)
{
    std::vector<uint32_t> bits (ch.size());
    for (std::size_t i = 0; i < ch.size(); ++i)
        std::memcpy (&bits[i], &ch[i], sizeof (uint32_t));
    return bits;
}

static std::vector<uint32_t> bitsOf (const std::vector<float>& ch0, const std::vector<float>& ch1)
{
    auto bits = bitsOf (ch0);
    auto bits1 = bitsOf (ch1);
    bits.insert (bits.end(), bits1.begin(), bits1.end());
    return bits;
}

struct Blocks
{
    AudioBlock piece;
    ConstAudioBlock reference;
    std::vector<float> pieceCh0;
    std::vector<float> pieceCh1;
    std::vector<float> referenceCh0;
    std::vector<float> referenceCh1;
    std::vector<float*> pieceChannels;
    std::vector<const float*> referenceChannels;

    Blocks (int firstAbsoluteIndex, int size) :
        pieceCh0 (pieceChannel0 (firstAbsoluteIndex, size)),
        pieceCh1 (pieceChannel1 (firstAbsoluteIndex, size)),
        referenceCh0 (referenceChannel0 (firstAbsoluteIndex, size)),
        referenceCh1 (referenceChannel1 (firstAbsoluteIndex, size)),
        pieceChannels { pieceCh0.data(), pieceCh1.data() },
        referenceChannels { referenceCh0.data(), referenceCh1.data() }
    {
        piece = AudioBlock { pieceChannels.data(), 2, size };
        reference = ConstAudioBlock { referenceChannels.data(), 2, size };
    }
};

// The expected piece, with the same logic crossfade runs: a twin Smoother with the same settings, next() once per
// sample while it glides, then the rest is the reference (settled at 1) or left as it is (settled at 0).
static std::pair<std::vector<float>, std::vector<float>> expected (plugkit::Smoother& witness, const Blocks& blocks)
{
    auto ch0 = blocks.pieceCh0;
    auto ch1 = blocks.pieceCh1;
    int i = 0;
    const int size = static_cast<int> (ch0.size());
    while (i < size && ! witness.isSettled())
    {
        const double s = witness.next();
        ch0[static_cast<std::size_t> (i)] = static_cast<float> (
            (1.0 - s) * blocks.pieceCh0[static_cast<std::size_t> (i)] + s * blocks.referenceCh0[static_cast<std::size_t> (i)]);
        ch1[static_cast<std::size_t> (i)] = static_cast<float> (
            (1.0 - s) * blocks.pieceCh1[static_cast<std::size_t> (i)] + s * blocks.referenceCh1[static_cast<std::size_t> (i)]);
        ++i;
    }
    if (witness.value() != 0.0)
    {
        std::copy (blocks.referenceCh0.begin() + i, blocks.referenceCh0.end(), ch0.begin() + i);
        std::copy (blocks.referenceCh1.begin() + i, blocks.referenceCh1.end(), ch1.begin() + i);
    }
    return { ch0, ch1 };
}

TEST_CASE ("Crossfade: settled at 0 leaves the piece bit for bit")
{
    Blocks blocks (0, 256);
    blocks.pieceCh0[5] = std::numeric_limits<float>::quiet_NaN();
    blocks.pieceCh1[10] = std::numeric_limits<float>::infinity();

    plugkit::Smoother share;
    share.configure (8.0, 1e-6);
    share.reset (0.0);

    auto originalBits = bitsOf (blocks.pieceCh0, blocks.pieceCh1);

    crossfade (share, blocks.piece, blocks.reference);

    CHECK (bitsOf (blocks.pieceCh0, blocks.pieceCh1) == originalBits);
}

TEST_CASE ("Crossfade: settled at 1 makes the piece the reference exactly")
{
    Blocks blocks (0, 256);
    blocks.pieceCh0[5] = std::numeric_limits<float>::quiet_NaN();
    blocks.pieceCh1[10] = std::numeric_limits<float>::infinity();

    plugkit::Smoother share;
    share.configure (8.0, 1e-6);
    share.reset (1.0);
    share.setTarget (1.0);

    crossfade (share, blocks.piece, blocks.reference);

    CHECK (bitsOf (blocks.pieceCh0, blocks.pieceCh1) == bitsOf (blocks.referenceCh0, blocks.referenceCh1));
}

TEST_CASE ("Crossfade: a glide mixes each sample by its share")
{
    Blocks blocks (0, 256);

    plugkit::Smoother share;
    share.configure (8.0, 1e-6);
    share.reset (0.0);
    share.setTarget (1.0);

    plugkit::Smoother twin;
    twin.configure (8.0, 1e-6);
    twin.reset (0.0);
    twin.setTarget (1.0);

    const auto [expectedCh0, expectedCh1] = expected (twin, blocks);

    crossfade (share, blocks.piece, blocks.reference);

    CHECK (blocks.pieceCh0 == expectedCh0);
    CHECK (blocks.pieceCh1 == expectedCh1);
}

TEST_CASE ("Crossfade: settling part-way at 0 leaves the rest untouched, at 1 copies the rest")
{
    constexpr int size = 256;

    // 0 to 1: the glided prefix is the twin's, the rest is the reference's.
    {
        Blocks blocks (0, size);
        plugkit::Smoother share;
        share.configure (8.0, 1e-3);
        share.reset (0.0);
        share.setTarget (1.0);

        plugkit::Smoother twin;
        twin.configure (8.0, 1e-3);
        twin.reset (0.0);
        twin.setTarget (1.0);

        const auto [expectedCh0, expectedCh1] = expected (twin, blocks);

        crossfade (share, blocks.piece, blocks.reference);
        REQUIRE (share.isSettled());
        REQUIRE (share.value() == 1.0);

        CHECK (blocks.pieceCh0 == expectedCh0);
        CHECK (blocks.pieceCh1 == expectedCh1);
    }

    // 1 to 0: the glided prefix is the twin's, the rest is left as it is.
    {
        Blocks blocks (0, size);
        plugkit::Smoother share;
        share.configure (8.0, 1e-3);
        share.reset (1.0);
        share.setTarget (0.0);

        plugkit::Smoother twin;
        twin.configure (8.0, 1e-3);
        twin.reset (1.0);
        twin.setTarget (0.0);

        const auto [expectedCh0, expectedCh1] = expected (twin, blocks);

        crossfade (share, blocks.piece, blocks.reference);
        REQUIRE (share.isSettled());
        REQUIRE (share.value() == 0.0);

        CHECK (blocks.pieceCh0 == expectedCh0);
        CHECK (blocks.pieceCh1 == expectedCh1);
    }
}

TEST_CASE ("Crossfade: the same however the audio is cut")
{
    constexpr int size = 256;
    const std::vector<int> cutSizes { 1, 7, 64, 184 };

    // One piece of 256: the reference result.
    plugkit::Smoother wholeShare;
    wholeShare.configure (8.0, 1e-6);
    wholeShare.reset (0.0);
    wholeShare.setTarget (1.0);
    Blocks whole (0, size);
    crossfade (wholeShare, whole.piece, whole.reference);
    const auto wholeBits = bitsOf (whole.pieceCh0, whole.pieceCh1);

    // The same piece, cut into slices of each size, each from a fresh Smoother.
    for (const int cutSize : cutSizes)
    {
        plugkit::Smoother fresh;
        fresh.configure (8.0, 1e-6);
        fresh.reset (0.0);
        fresh.setTarget (1.0);

        std::vector<float> cutCh0;
        std::vector<float> cutCh1;
        for (int offset = 0; offset < size; offset += cutSize)
        {
            const int n = std::min (cutSize, size - offset);
            Blocks piece (offset, n);
            crossfade (fresh, piece.piece, piece.reference);
            cutCh0.insert (cutCh0.end(), piece.pieceCh0.begin(), piece.pieceCh0.end());
            cutCh1.insert (cutCh1.end(), piece.pieceCh1.begin(), piece.pieceCh1.end());
        }

        CHECK (bitsOf (cutCh0, cutCh1) == wholeBits);
    }
}
