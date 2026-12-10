#include "ModeFade.h"
#include "comp1/Latency.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <climits>
#include <vector>

using namespace comp1;

// Every check is exact float equality at 48000 Hz. The tests drive a ModeFade the way the Engine does: startPiece()
// before every piece, each piece cut to pieceLimit() (Engine.cpp), so the paths swap between pieces. The input is
// 2 channels of 1.0f, so each output sample is the gain itself, and the expected gain at position p is
// static_cast<float> (plugkit::smoothstep (static_cast<double> (p) / fade)), with fade = lround (ModeFade::fadeMs *
// sampleRate / 1000.0) and wait = latencySamples (ProcessingMode::HighQuality, sampleRate).

namespace
{

constexpr double sampleRate = 48000.0;

static int fadeSamplesAt (double rate)
{
    return std::max (1, static_cast<int> (std::lround (ModeFade::fadeMs * rate / 1000.0)));
}

static float expectedGain (int position, int fade)
{
    return static_cast<float> (plugkit::smoothstep (static_cast<double> (position) / fade));
}

// Plays at most maxSamples of 1.0f audio (both channels), cut to the piece limit as the Engine cuts pieces, and
// pushes the gains (each output sample is the gain itself) into out, requiring both channels to agree.
static void pieceSamples (ModeFade& modeFade, int cut, int maxSamples, std::vector<float>& out)
{
    modeFade.startPiece();
    int n = std::min (cut, modeFade.pieceLimit());
    if (n > maxSamples) n = maxSamples;
    // A piece of 0 samples would spin the caller's loop: a stuck pieceLimit() (a bug) fails here instead.
    REQUIRE (n > 0);
    std::vector<float> in0 (static_cast<std::size_t> (n), 1.0f);
    std::vector<float> in1 (static_cast<std::size_t> (n), 1.0f);
    std::vector<float*> channels { in0.data(), in1.data() };
    AudioBlock block { channels.data(), 2, n };
    modeFade.process (block);
    for (int i = 0; i < n; ++i)
    {
        REQUIRE (in1[static_cast<std::size_t> (i)] == in0[static_cast<std::size_t> (i)]);
        out.push_back (in0[static_cast<std::size_t> (i)]);
    }
}

// Plays a piece the way the Engine does and pushes its gains: startPiece() before every piece, the piece cut to
// pieceLimit(). A stuck fade (a bug that leaves pieceLimit() at 0, or process() without advancing) is REQUIRE'd
// as a failure, never looped forever.
static void driveSamples (ModeFade& modeFade, int cut, int target, std::vector<float>& out)
{
    int guard = 0;
    while (static_cast<int> (out.size()) < target)
    {
        ++guard;
        REQUIRE (guard < target * 4 + 1000);
        pieceSamples (modeFade, cut, target - static_cast<int> (out.size()), out);
    }
}

// A settled block at full level: passes bit for bit.
static void checkSettledBlock (ModeFade& modeFade)
{
    const std::vector<float> mixed { 0.3f, -1.7f, 1e-30f, 1e-40f, 2.5f, -0.0f, 1e30f, 1.0f };
    auto in0 = mixed;
    auto in1 = mixed;
    std::vector<float*> channels { in0.data(), in1.data() };
    AudioBlock block { channels.data(), 2, static_cast<int> (mixed.size()) };
    modeFade.startPiece();
    modeFade.process (block);
    CHECK (in0 == mixed);
    CHECK (in1 == mixed);
}

// The full Zero Latency -> High Quality switch: fade-out, wait, fade-in, then a settle block.
static std::vector<float> runFullSwitch (int cut, int settleSamples)
{
    const int fade = fadeSamplesAt (sampleRate);
    const int wait = latencySamples (ProcessingMode::HighQuality, sampleRate);
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);
    std::vector<float> gains;
    driveSamples (modeFade, cut, fade, gains);
    const int total = fade + wait + fade;
    driveSamples (modeFade, cut, total, gains);
    driveSamples (modeFade, cut, total + settleSamples, gains);
    return gains;
}

// The same switch with a back to Zero Latency switchBackAt samples into the fade-out: the fade then rises from
// where it was to full level, with no wait.
static std::vector<float> runSwitchBackAt (int cut, int switchBackAt, int settleSamples)
{
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);
    std::vector<float> gains;
    driveSamples (modeFade, cut, switchBackAt, gains);
    modeFade.setTarget (ProcessingMode::ZeroLatency);
    const int total = switchBackAt * 2; // fade back into full level: switchBackAt samples
    driveSamples (modeFade, cut, total, gains);
    driveSamples (modeFade, cut, total + settleSamples, gains);
    return gains;
}

} // namespace

TEST_CASE ("Mode Fade settled after prepare leaves the audio unchanged")
{
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    REQUIRE (modeFade.startPiece() == ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);

    checkSettledBlock (modeFade);
}

TEST_CASE ("Mode Fade fades from Zero Latency into High Quality: out, wait, in")
{
    const int fade = fadeSamplesAt (sampleRate);
    const int wait = latencySamples (ProcessingMode::HighQuality, sampleRate);
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);
    REQUIRE (modeFade.pieceLimit() == fade);

    std::vector<float> gains;
    driveSamples (modeFade, 1000, fade, gains);
    for (int i = 0; i < fade; ++i)
        CHECK (gains[static_cast<std::size_t> (i)] == expectedGain (fade - 1 - i, fade));
    CHECK (gains[static_cast<std::size_t> (fade - 1)] == 0.0f);

    // The fade-out's last sample ends the piece at position 0, so the next startPiece() swaps the paths.
    REQUIRE (modeFade.pieceLimit() == 0);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);

    // Exactly `wait` samples of silence, then the fade-in.
    driveSamples (modeFade, 1000, fade + wait, gains);
    for (int i = fade; i < fade + wait; ++i)
        CHECK (gains[static_cast<std::size_t> (i)] == 0.0f);
    CHECK (gains[static_cast<std::size_t> (fade + wait - 1)] == 0.0f); // the wait's last sample

    driveSamples (modeFade, 1000, fade + wait + fade, gains);
    for (int k = 1; k <= fade; ++k)
        CHECK (gains[static_cast<std::size_t> (fade + wait + k - 1)] == expectedGain (k, fade));
    CHECK (gains[static_cast<std::size_t> (fade + wait)] == expectedGain (1, fade));      // the fade-in's first sample
    CHECK (gains[static_cast<std::size_t> (fade + wait + fade - 1)] == 1.0f);

    // The settled block: unchanged, bit for bit.
    REQUIRE (modeFade.pieceLimit() == INT_MAX);
    checkSettledBlock (modeFade);
}

TEST_CASE ("Mode Fade fades from High Quality back to Zero Latency with no wait")
{
    const int fade = fadeSamplesAt (sampleRate);
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.reset (ProcessingMode::HighQuality);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);
    modeFade.setTarget (ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == fade);

    std::vector<float> gains;
    driveSamples (modeFade, 1000, fade, gains);
    for (int i = 0; i < fade; ++i)
        CHECK (gains[static_cast<std::size_t> (i)] == expectedGain (fade - 1 - i, fade));
    CHECK (gains[static_cast<std::size_t> (fade - 1)] == 0.0f);

    REQUIRE (modeFade.pieceLimit() == 0);
    REQUIRE (modeFade.startPiece() == ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);

    // The fade-in starts on the first sample after the swap: no wait.
    std::vector<float> fadeIn;
    driveSamples (modeFade, 1000, fade, fadeIn);
    for (int k = 1; k <= fade; ++k)
        CHECK (fadeIn[static_cast<std::size_t> (k - 1)] == expectedGain (k, fade));
    CHECK (fadeIn.back() == 1.0f);
}

TEST_CASE ("Mode Fade back during the fade-out fades back in from where it was, no wait")
{
    const int fade = fadeSamplesAt (sampleRate);
    constexpr int switchBackAt = 100;
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);

    std::vector<float> gains;
    driveSamples (modeFade, 64, switchBackAt, gains);
    REQUIRE (gains.size() == static_cast<std::size_t> (switchBackAt));
    REQUIRE (modeFade.pieceLimit() == fade - switchBackAt);
    modeFade.setTarget (ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);
    REQUIRE (modeFade.startPiece() == ProcessingMode::ZeroLatency);

    // The gains rise from where they were: the next sample is at fade - 99.
    driveSamples (modeFade, 64, switchBackAt * 2, gains);
    for (int k = 1; k <= switchBackAt; ++k)
        CHECK (gains[static_cast<std::size_t> (switchBackAt + k - 1)] == expectedGain (fade - switchBackAt + k, fade));
    CHECK (gains[static_cast<std::size_t> (switchBackAt * 2 - 1)] == 1.0f);

    // Full level, then settled: unchanged.
    checkSettledBlock (modeFade);
}

TEST_CASE ("Mode Fade back during the fade-in fades from where it was down to silence")
{
    const int fade = fadeSamplesAt (sampleRate);
    const int wait = latencySamples (ProcessingMode::HighQuality, sampleRate);
    constexpr int fadeInAt = 100;
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);

    std::vector<float> gains;
    driveSamples (modeFade, 1000, fade + wait + fadeInAt, gains);
    REQUIRE (gains.size() == static_cast<std::size_t> (fade + wait + fadeInAt));
    modeFade.setTarget (ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == fadeInAt);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);

    // The gains fall from 99 to 0.
    driveSamples (modeFade, 1000, fade + wait + fadeInAt + fadeInAt, gains);
    for (int i = 0; i < fadeInAt; ++i)
        CHECK (gains[static_cast<std::size_t> (fade + wait + fadeInAt + i)] == expectedGain (fadeInAt - 1 - i, fade));
    CHECK (gains[static_cast<std::size_t> (fade + wait + fadeInAt + fadeInAt - 1)] == 0.0f);

    // Then the swap to Zero Latency, and the fade-in starts again from the bottom.
    REQUIRE (modeFade.pieceLimit() == 0);
    REQUIRE (modeFade.startPiece() == ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);
    pieceSamples (modeFade, 1000, 1, gains);
    CHECK (gains.back() == expectedGain (1, fade));
}

TEST_CASE ("Mode Fade back during High Quality's fill starts fading in at once")
{
    const int fade = fadeSamplesAt (sampleRate);
    constexpr int intoWait = 10;
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);

    std::vector<float> gains;
    driveSamples (modeFade, 1000, fade, gains);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);
    driveSamples (modeFade, 1000, fade + intoWait, gains);
    for (int i = fade; i < fade + intoWait; ++i)
        CHECK (gains[static_cast<std::size_t> (i)] == 0.0f);

    modeFade.setTarget (ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == 0);
    REQUIRE (modeFade.startPiece() == ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);

    // The fade-in starts on the next sample with no more wait.
    driveSamples (modeFade, 1000, fade + intoWait + fade, gains);
    for (int k = 1; k <= fade; ++k)
        CHECK (gains[static_cast<std::size_t> (fade + intoWait + k - 1)] == expectedGain (k, fade));
    CHECK (gains.back() == 1.0f);
}

TEST_CASE ("Mode Fade reset part-way through High Quality's fill passes the next block bit for bit")
{
    const int fade = fadeSamplesAt (sampleRate);
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);

    std::vector<float> gains;
    driveSamples (modeFade, 1000, fade, gains);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);
    pieceSamples (modeFade, 1000, 10, gains);
    for (int i = fade; i < fade + 10; ++i)
        CHECK (gains[static_cast<std::size_t> (i)] == 0.0f);

    modeFade.reset (ProcessingMode::ZeroLatency);
    CHECK (gains.size() == static_cast<std::size_t> (fade + 10));

    // The next block passes bit for bit.
    REQUIRE (modeFade.startPiece() == ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);
    const std::vector<float> mixed { 0.3f, -1.7f, 1e-30f, 1e-40f, 2.5f, -0.0f, 1e30f, 1.0f };
    auto in0 = mixed;
    auto in1 = mixed;
    std::vector<float*> channels { in0.data(), in1.data() };
    AudioBlock block { channels.data(), 2, static_cast<int> (mixed.size()) };
    modeFade.process (block);
    CHECK (in0 == mixed);
    CHECK (in1 == mixed);
}

TEST_CASE ("Mode Fade re-prepare after a completed switch keeps High Quality, settled")
{
    const int fade = fadeSamplesAt (sampleRate);
    const int wait = latencySamples (ProcessingMode::HighQuality, sampleRate);
    ModeFade modeFade;
    modeFade.prepare (sampleRate);
    modeFade.setTarget (ProcessingMode::HighQuality);
    std::vector<float> gains;
    const int total = fade + wait + fade;
    driveSamples (modeFade, 1000, total, gains);
    REQUIRE (gains.size() == static_cast<std::size_t> (total));
    CHECK (gains.back() == 1.0f);

    modeFade.prepare (44100.0);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);
    REQUIRE (modeFade.pieceLimit() == INT_MAX);

    modeFade.setTarget (ProcessingMode::ZeroLatency);
    REQUIRE (modeFade.pieceLimit() == 441); // a later switch's fade-out is 441 samples at this rate
}

TEST_CASE ("Mode Fade at a tiny rate gives a 1-sample fade")
{
    ModeFade modeFade;
    modeFade.prepare (40.0);
    modeFade.setTarget (ProcessingMode::HighQuality);
    REQUIRE (modeFade.pieceLimit() == 1);

    std::vector<float> gains;
    pieceSamples (modeFade, 1000, 1, gains);
    CHECK (gains == std::vector<float> { 0.0f });

    REQUIRE (modeFade.pieceLimit() == 0);
    REQUIRE (modeFade.startPiece() == ProcessingMode::HighQuality);
}

TEST_CASE ("Mode Fade's output is identical whatever the piece size")
{
    const std::vector<int> cuts { 1, 7, 64, 1000 };
    std::vector<std::vector<float>> fullSwitch;
    std::vector<std::vector<float>> switchBack;
    for (const int cut : cuts)
    {
        fullSwitch.push_back (runFullSwitch (cut, 8));
        switchBack.push_back (runSwitchBackAt (cut, 100, 8));
    }
    for (std::size_t i = 1; i < cuts.size(); ++i)
    {
        CHECK (fullSwitch[i] == fullSwitch[0]);
        CHECK (switchBack[i] == switchBack[0]);
    }
}
