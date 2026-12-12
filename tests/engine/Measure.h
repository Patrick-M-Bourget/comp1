#pragma once

#include "comp1/Engine.h"
#include "comp1/Style.h"

#include <plugkit/RunGrid.h>
#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>
#include <plugkit/test/Spectrum.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
#include <vector>

#if ! defined(_WIN32)
    #include <time.h>
#endif

namespace comp1::test
{

// Audio as the tests hold it: one vector of samples per channel.
using Channels = std::vector<std::vector<float>>;

// The signals and measurements every plugin's tests share: plugkit's (plugkit/test/Signals.h, Measure.h and
// Spectrum.h), the code comp1 lifted there.
using plugkit::test::amplitudes;
using plugkit::test::binCentredTone;
using plugkit::test::blockCuts;
using plugkit::test::bursts;
using plugkit::test::clickLimit;
using plugkit::test::constantLevel;
using plugkit::test::Crossings;
using plugkit::test::crossings;
using plugkit::test::delayed;
using plugkit::test::discontinuity;
using plugkit::test::fft;
using plugkit::test::gainOf;
using plugkit::test::heldWithin;
using plugkit::test::ninetyPercent;
using plugkit::test::noise;
using plugkit::test::oneTimeConstant;
using plugkit::test::PinkFilter;
using plugkit::test::pinkNoise;
using plugkit::test::rmsDb;
using plugkit::test::samplePeak;
using plugkit::test::spectrumLength;
using plugkit::test::steadyLevel;
using plugkit::test::steadyLevels;
using plugkit::test::stereo;
using plugkit::test::toneBin;
using plugkit::test::truePeak;
using plugkit::test::worstAliasDb;
using plugkit::test::worstRelativeError;

// Runs audio through engine in place, cut into blocks of the sizes given, in turn and repeating, with the samples of
// sidechainSamples, as long as audio, on the Sidechain when it isn't null.
inline void processInBlocks (Engine& engine, Channels& audio, const std::vector<int>& blockSizes, const Channels* sidechainSamples = nullptr)
{
    const int numSamples = static_cast<int> (audio.front().size());
    std::vector<float*> main (audio.size());
    std::vector<const float*> sidechain (sidechainSamples != nullptr ? sidechainSamples->size() : 0);
    for (int start = 0, block = 0; start < numSamples; ++block)
    {
        const int count = std::min (blockSizes[static_cast<std::size_t> (block) % blockSizes.size()], numSamples - start);
        for (std::size_t ch = 0; ch < audio.size(); ++ch)
            main[ch] = audio[ch].data() + start;
        for (std::size_t ch = 0; ch < sidechain.size(); ++ch)
            sidechain[ch] = (*sidechainSamples)[ch].data() + start;
        const ConstAudioBlock sidechainBlock { sidechain.data(), static_cast<int> (sidechain.size()), count };
        engine.process ({ main.data(), static_cast<int> (main.size()), count }, sidechainSamples != nullptr ? &sidechainBlock : nullptr);
        start += count;
    }
}

// A change of settings part-way through what an Engine plays: from sample at on, it plays with settings. at is the
// start of a host block, so the change lands on that sample.
struct SettingsChange
{
    int at = 0;
    Settings settings;
};

// audio through a fresh Engine at sampleRate, with settings from the start (so they apply at once, with no glide), cut
// into blocks as given and with the samples of sidechainSamples, as long as audio, on the Sidechain when it isn't
// null; and from change's sample on, with its settings, when there is one. Each side of the change is cut afresh.
inline Channels played (const Settings& settings,
                        double sampleRate,
                        Channels audio,
                        const std::vector<int>& cut = { 512 },
                        const Channels* sidechainSamples = nullptr,
                        const std::optional<SettingsChange>& change = std::nullopt)
{
    const auto split = [] (const Channels& whole, std::size_t from, std::size_t to) {
        Channels piece;
        for (const auto& channel : whole)
            piece.emplace_back (channel.begin() + static_cast<std::ptrdiff_t> (from), channel.begin() + static_cast<std::ptrdiff_t> (to));
        return piece;
    };
    const std::size_t length = audio.front().size();
    const std::size_t at = change ? std::min (static_cast<std::size_t> (change->at), length) : length;
    Engine engine;
    engine.prepare (sampleRate, *std::max_element (cut.begin(), cut.end()), static_cast<int> (audio.size()));
    engine.setSettings (settings);
    const auto play = [&] (std::size_t from, std::size_t to) {
        auto piece = split (audio, from, to);
        const auto sidechainPiece = sidechainSamples != nullptr ? std::optional { split (*sidechainSamples, from, to) } : std::nullopt;
        if (from < to)
            processInBlocks (engine, piece, cut, sidechainPiece ? &*sidechainPiece : nullptr);
        return piece;
    };
    auto out = play (0, at);
    if (change)
    {
        engine.setSettings (change->settings);
        const auto rest = play (at, length);
        for (std::size_t ch = 0; ch < out.size(); ++ch)
            out[ch].insert (out[ch].end(), rest[ch].begin(), rest[ch].end());
    }
    return out;
}

// Runs audio through engine, already prepared and set up, in place, cut into blocks of the sizes given, in turn and
// repeating; from change's sample on with its settings when there is one, the block before it cut short there. Reads
// the level history after each block, as the editor reads it while the host plays, and returns every record read.
// The block cut short at the change takes one turn of the sizes given, as a whole block would.
inline std::vector<LevelRecord> playAndReadLevels (Engine& engine,
                                                   Channels& audio,
                                                   const std::vector<int>& blockSizes,
                                                   const std::optional<SettingsChange>& change = std::nullopt)
{
    std::vector<LevelRecord> all, records (static_cast<std::size_t> (engine.levelHistoryCapacity()));
    const int numSamples = static_cast<int> (audio.front().size());
    std::vector<float*> main (audio.size());
    for (int start = 0, block = 0; start < numSamples; ++block)
    {
        if (change && start == change->at)
            engine.setSettings (change->settings);
        int count = std::min (blockSizes[static_cast<std::size_t> (block) % blockSizes.size()], numSamples - start);
        if (change && start < change->at)
            count = std::min (count, change->at - start);
        for (std::size_t ch = 0; ch < audio.size(); ++ch)
            main[ch] = audio[ch].data() + start;
        engine.process ({ main.data(), static_cast<int> (main.size()), count });
        start += count;
        const int read = engine.readLevels (records.data(), static_cast<int> (records.size()));
        all.insert (all.end(), records.begin(), records.begin() + read);
    }
    return all;
}

// Runs audio through engine, already prepared and set up, in place, cut into blocks of the sizes given, in turn and
// repeating, with the samples of sidechainSamples on the Sidechain when it isn't null, reading tap after each block, as
// the editor reads it while the host plays; from change's sample on, with its settings, when there is one, the block
// before it cut short there. Returns every sample read.
inline std::vector<float> playAndReadTap (Engine& engine,
                                          Tap tap,
                                          Channels audio,
                                          const std::vector<int>& blockSizes,
                                          const Channels* sidechainSamples = nullptr,
                                          const std::optional<SettingsChange>& change = std::nullopt)
{
    std::vector<float> all, samples (static_cast<std::size_t> (engine.capacity (tap)));
    const int numSamples = static_cast<int> (audio.front().size());
    std::vector<float*> main (audio.size());
    std::vector<const float*> sidechain (sidechainSamples != nullptr ? sidechainSamples->size() : 0);
    for (int start = 0, block = 0; start < numSamples; ++block)
    {
        if (change && start == change->at)
            engine.setSettings (change->settings);
        int count = std::min (blockSizes[static_cast<std::size_t> (block) % blockSizes.size()], numSamples - start);
        if (change && start < change->at)
            count = std::min (count, change->at - start);
        for (std::size_t ch = 0; ch < audio.size(); ++ch)
            main[ch] = audio[ch].data() + start;
        for (std::size_t ch = 0; ch < sidechain.size(); ++ch)
            sidechain[ch] = (*sidechainSamples)[ch].data() + start;
        const ConstAudioBlock sidechainBlock { sidechain.data(), static_cast<int> (sidechain.size()), count };
        engine.process ({ main.data(), static_cast<int> (main.size()), count }, sidechainSamples != nullptr ? &sidechainBlock : nullptr);
        start += count;
        const int read = engine.read (tap, samples.data(), static_cast<int> (samples.size()));
        all.insert (all.end(), samples.begin(), samples.begin() + read);
    }
    return all;
}

// What tap carries for audio through a fresh Engine at sampleRate with settings, read as playAndReadTap() reads it.
inline std::vector<float> tapOf (Tap tap,
                                 const Settings& settings,
                                 const Channels& audio,
                                 const Channels* sidechainSamples = nullptr,
                                 const std::vector<int>& blockSizes = { 512 },
                                 double sampleRate = 48000.0)
{
    Engine engine;
    engine.prepare (sampleRate, 4096, static_cast<int> (audio.size()));
    engine.setSettings (settings);
    return playAndReadTap (engine, tap, audio, blockSizes, sidechainSamples);
}

// The mean of audio's channels, sample for sample, worked out here: the mono signal a sample tap carries.
inline std::vector<float> meanOf (const Channels& audio)
{
    std::vector<float> mean (audio.front().size());
    for (std::size_t i = 0; i < mean.size(); ++i)
    {
        double sum = 0.0;
        for (const auto& channel : audio)
            sum += static_cast<double> (channel[i]);
        mean[i] = static_cast<float> (sum / static_cast<double> (audio.size()));
    }
    return mean;
}

// The level history of audio through a fresh Engine at sampleRate, with settings from the start, and from change's
// sample on with its settings when there is one: every record, read after each host block of up to 512 samples, as
// the editor reads it while the host plays.
inline std::vector<LevelRecord> levelHistory (const Settings& settings, double sampleRate, Channels audio, const std::optional<SettingsChange>& change = std::nullopt)
{
    constexpr int blockSize = 512;
    Engine engine;
    engine.prepare (sampleRate, blockSize, static_cast<int> (audio.size()));
    engine.setSettings (settings);
    return playAndReadLevels (engine, audio, { blockSize }, change);
}

// How far a sine's peak is over its RMS level, 10·log10(2) dB (dyn-lab's SINE_CALIBRATION_DB). VCA reads a
// sine-calibrated RMS level, so its steady test signal is a steady level (steadyLevel) this far under the level it
// stands for, and a level read off its output is this far over the square wave's.
inline constexpr double sineCalibrationDb = 3.0102999566398120;

// Every Character, as the tests know it from dyn-lab's model (its LEVELS): how far its steady test signal sits from the
// level it stands for, in dB. VCA reads an RMS level, so its signal is a square wave sineCalibrationDb under the level;
// the others read the peak, so theirs is at it. Written here apart from the Engine's description of each Character.
struct CharacterUnderTest
{
    Character character;
    double steadyLevelOffsetDb;
};

inline const std::vector<CharacterUnderTest>& characters()
{
    static const std::vector<CharacterUnderTest> all {
        { Character::Clean, 0.0 },
        { Character::VCA, -sineCalibrationDb },
        { Character::FET, 0.0 },
        { Character::Opto, 0.0 },
    };
    return all;
}

// How far character's steady test signal sits from the level it stands for, in dB (characters()).
inline double steadyLevelOffsetDb (Character character)
{
    const auto& all = characters();
    return std::find_if (all.begin(), all.end(), [character] (const CharacterUnderTest& c) { return c.character == character; })->steadyLevelOffsetDb;
}

// The Gain Reduction in dB the Engine gave each sample: how far the output is under the input.
inline std::vector<double> gainReductionDb (const std::vector<float>& input, const std::vector<float>& output)
{
    std::vector<double> reduction;
    for (std::size_t i = 0; i < input.size(); ++i)
        reduction.push_back (-20.0 * std::log10 (static_cast<double> (output[i]) / static_cast<double> (input[i])));
    return reduction;
}

// The Gain Reduction a level history record holds for each whole run of plugkit::runSamples in reduction (per sample,
// gainReductionDb), from the first: the run's most, and 0 where it is less, as a record's Gain Reductions are 0 or more.
// A part-run at the end is left out, as the Engine records only completed runs.
inline std::vector<double> gainReductionPerRun (const std::vector<double>& reduction)
{
    constexpr auto runLength = static_cast<std::size_t> (plugkit::runSamples);
    std::vector<double> perRun;
    for (std::size_t start = 0; start + runLength <= reduction.size(); start += runLength)
    {
        const auto run = reduction.begin() + static_cast<std::ptrdiff_t> (start);
        perRun.push_back (std::max (*std::max_element (run, run + static_cast<std::ptrdiff_t> (runLength)), 0.0));
    }
    return perRun;
}

// The output level in dB, on every channel, after seconds of a steady level through an Engine with settings: the
// input level plus the gain the last sample got. NaN when the channels differ.
// level makes the steady level: steadyLevel, or constantLevel.
inline double steadyOutputDb (const Settings& settings,
                              double levelDb,
                              double sampleRate,
                              int numChannels = 1,
                              double seconds = 0.5,
                              Channels (*level) (int, int, double) = steadyLevel)
{
    const auto input = level (numChannels, static_cast<int> (seconds * sampleRate), levelDb);
    const auto output = played (settings, sampleRate, input);
    const double gain = static_cast<double> (output.front().back()) / static_cast<double> (input.front().back());
    for (const auto& channel : output)
        if (channel.back() != output.front().back())
            return std::nan ("");
    return levelDb + 20.0 * std::log10 (gain);
}

// Each channel's output level in dB after seconds of steady levels, levelsDb[ch] on channel ch, through an Engine with
// settings: its input level plus the gain its last sample got.
inline std::vector<double> steadyOutputsDb (const Settings& settings, const std::vector<double>& levelsDb, double sampleRate, double seconds = 0.5)
{
    const auto input = steadyLevels (levelsDb, static_cast<int> (seconds * sampleRate));
    const auto output = played (settings, sampleRate, input);
    std::vector<double> outputDb;
    for (std::size_t ch = 0; ch < input.size(); ++ch)
        outputDb.push_back (levelsDb[ch] + 20.0 * std::log10 (static_cast<double> (output[ch].back()) / static_cast<double> (input[ch].back())));
    return outputDb;
}

// Every Stereo Placement comp1 offers.
inline const std::vector<StereoPlacement>& stereoPlacements()
{
    static const std::vector<StereoPlacement> all { StereoPlacement::Stereo, StereoPlacement::Mid, StereoPlacement::Side };
    return all;
}

// Every sample rate comp1 supports: plugkit.conf's SAMPLE_RATES, which pluginval runs at, as tests/CMakeLists.txt
// reads it.
inline const std::vector<double>& sampleRates()
{
    static const std::vector<double> rates { COMP1_SAMPLE_RATES };
    return rates;
}

// The gain of -6 dB, 10^(-6/20), worked out independently of the Engine.
inline constexpr double minus6DbGain = 0.501187233627272;

// A host: a sample rate, and the block sizes it cuts the audio into, in turn.
struct Host
{
    double sampleRate;
    std::vector<int> cut;
};

// Each sample rate comp1 supports, with a block cut in turn, for a sweep that needs every rate but not every rate at
// every cut.
inline const std::vector<Host>& hosts()
{
    static const std::vector<Host> all = [] {
        std::vector<Host> h;
        for (std::size_t r = 0; r < sampleRates().size(); ++r)
            h.push_back ({ sampleRates()[r], blockCuts()[r % blockCuts().size()] });
        return h;
    }();
    return all;
}

// --- Step response -----------------------------------------------------------------------------------------------

// The Gain Reduction in dB the listener hears on each sample, as an Engine with settings at sampleRate plays a steady
// level held for seconds, then another for toSeconds (as long by default): each output sample against the input sample latency samples
// earlier, the one it carries. Index 0 is the first output sample after the first level's seconds, so the step itself
// is heard at index latency.
inline std::vector<double> heardGainReduction (const Settings& settings, double sampleRate, double fromDb, double toDb, double seconds, int latency, double toSeconds = 0.0)
{
    const int length = static_cast<int> (seconds * sampleRate);
    auto audio = steadyLevel (1, length, fromDb);
    const auto after = steadyLevel (1, static_cast<int> ((toSeconds > 0.0 ? toSeconds : seconds) * sampleRate), toDb);
    audio.front().insert (audio.front().end(), after.front().begin(), after.front().end());
    const auto input = audio.front();
    audio = played (settings, sampleRate, audio);
    const auto from = static_cast<std::ptrdiff_t> (length);
    const std::vector<float> carried (input.begin() + from - latency, input.end() - latency);
    return gainReductionDb (carried, { audio.front().begin() + from, audio.front().end() });
}

// --- Delay -------------------------------------------------------------------------------------------------------

// How many samples an Engine with settings at sampleRate delays an impulse by, played in blocks of blockSize: where
// the output's largest sample falls, on every channel, or -1 when the channels disagree. The settings should apply
// no Gain Reduction (Ratio 1:1, say), so the impulse comes out whole.
inline int impulseDelaySamples (const Settings& settings, double sampleRate, int blockSize = 512, int numChannels = 2)
{
    const int length = static_cast<int> (0.05 * sampleRate);
    Channels audio (static_cast<std::size_t> (numChannels), std::vector<float> (static_cast<std::size_t> (length)));
    for (auto& channel : audio)
        channel[100] = 0.5f;
    audio = played (settings, sampleRate, audio, { blockSize });
    int delay = -1;
    for (const auto& channel : audio)
    {
        const auto peak = static_cast<int> (std::max_element (channel.begin(), channel.end(), [] (float a, float b) {
                                                return std::abs (a) < std::abs (b);
                                            }) - channel.begin());
        if (delay >= 0 && peak - 100 != delay)
            return -1;
        delay = peak - 100;
    }
    return delay;
}

// --- The Dry/Wet null -------------------------------------------------------------------------------------------

// A setting the Dry/Wet null must hold under: a row of the null's table, such as a Character at a Colour.
// Oversampling adds one. Each row leaves the Wet path linear and aligned with no Gain Reduction.
struct NullRow
{
    const char* name;
    void (*apply) (Settings&);
};

// The settings that leave the Wet path unchanged (Ratio 1:1, Auto Gain off, Saturation off, Output Gain 0 dB) in mode
// at lookaheadMs, with row applied and Dry and Wet at dryDb and wetDb.
inline Settings nullSettings (const NullRow& row, ProcessingMode mode, double lookaheadMs, double dryDb, double wetDb)
{
    Settings settings { .ratio = 1.0, .autoGain = false, .saturation = false, .outputGainDb = 0.0, .processingMode = mode, .lookaheadMs = lookaheadMs };
    settings.dryDb = dryDb;
    settings.wetDb = wetDb;
    row.apply (settings);
    return settings;
}

// --- Clicks ------------------------------------------------------------------------------------------------------

// --- Spectra: aliasing and harmonics, as dyn-lab's `aliasing` measures them ------------------------

// --- Colour, as dyn-lab's `colour` measures it -------------------------------------------------------------------

// dyn-lab's colour_level at Settings' defaults but Threshold: the input level whose Gain Reduction on the Transfer
// Curve is reductionDb, above the Knee from 3 dB of Gain Reduction at the defaults (4 dB over Threshold, past the
// Knee's 3 dB half-width); or for none, 12 dB under the Knee (COLOUR_BELOW_KNEE_DB).
inline double levelForReductionDb (double reductionDb, double thresholdDb = Settings {}.thresholdDb)
{
    const Settings defaults;
    const double slope = 1.0 - 1.0 / defaults.ratio;
    return reductionDb > 0.0 ? thresholdDb + reductionDb / slope : thresholdDb - defaults.kneeDb / 2.0 - 12.0;
}

// The bin-centred tone in bin at levelDb, times scale, for lengths spectrumLengths, through an Engine with settings at
// sampleRate, compressed by a steady Gain Reduction, as dyn-lab's colour holds it: an External Detection Source on a
// Sidechain that is the Character's steady test signal for levelDb (steadyLevelOffsetDb), which it reads at levelDb with
// no ripple at all. The Gain Reduction settles over the first length (Attack 10 ms, VCA's RMS level 5 ms), so the last
// is periodic.
inline std::vector<float> steadilyCompressedTone (Settings settings, double sampleRate, int bin, double levelDb, int lengths, double scale = 1.0)
{
    auto tone = binCentredTone (bin, levelDb, lengths);
    for (auto& sample : tone)
        sample = static_cast<float> (scale * sample);
    const auto sidechain = steadyLevel (1, static_cast<int> (tone.size()), levelDb + steadyLevelOffsetDb (settings.character));
    settings.detectionSource = DetectionSource::External;
    return played (settings, sampleRate, { tone }, { 512 }, &sidechain).front();
}

// --- The Limiter: true peak, and dyn-lab's reference signals (python3 tools/dyn-lab/dynlab.py limiter) ------------

// How many samples each of dyn-lab's Limiter reference signals runs, before the Engine's latency is added.
inline constexpr int limiterSignalSamples = 2048;

// dyn-lab's fade-in: a raised cosine over 1 ms (LIMITER_FADE_MS), so a signal is band-limited from its first sample.
inline double fadeIn (double sampleRate, int n)
{
    const double samples = 1.0e-3 * sampleRate;
    return n >= samples ? 1.0 : 0.5 - 0.5 * std::cos (std::numbers::pi * n / samples);
}

// dyn-lab's limiter_tone: a sine at frequency, its peak at levelDb, faded in, from a phase of 0.3 radians.
inline std::vector<float> limiterTone (double frequency, double levelDb, double sampleRate, int length)
{
    std::vector<float> tone (static_cast<std::size_t> (length));
    for (int n = 0; n < length; ++n)
        tone[static_cast<std::size_t> (n)] = static_cast<float> (gainOf (levelDb) * fadeIn (sampleRate, n)
                                                                 * std::sin (2.0 * std::numbers::pi * frequency * n / sampleRate + 0.3));
    return tone;
}

// dyn-lab's band_limited_noise: 64 sines evenly spaced in log frequency from 20 Hz to 20 kHz, phases from dyn-lab's
// seeded generator (_white), faded in, its sample peak at levelDb.
inline std::vector<float> bandLimitedNoise (double levelDb, double sampleRate, int length, std::uint32_t seed = 1)
{
    constexpr int tones = 64;
    std::uint32_t state = seed;
    std::vector<double> frequencies, phases;
    for (int k = 0; k < tones; ++k)
    {
        state = 1664525u * state + 1013904223u;
        frequencies.push_back (20.0 * std::pow (1000.0, static_cast<double> (k) / (tones - 1)));
        phases.push_back (std::numbers::pi * (state / 2147483648.0 - 1.0));
    }
    std::vector<double> noise (static_cast<std::size_t> (length));
    double peak = 0.0;
    for (int n = 0; n < length; ++n)
    {
        double sum = 0.0;
        for (std::size_t k = 0; k < frequencies.size(); ++k)
            sum += std::sin (2.0 * std::numbers::pi * frequencies[k] * n / sampleRate + phases[k]);
        noise[static_cast<std::size_t> (n)] = sum * fadeIn (sampleRate, n);
        peak = std::max (peak, std::abs (noise[static_cast<std::size_t> (n)]));
    }
    std::vector<float> out;
    for (const double x : noise)
        out.push_back (static_cast<float> (x * gainOf (levelDb) / peak));
    return out;
}

// dyn-lab's full_scale_burst: 256 samples of silence (BURST_START), then 1 kHz at full scale from its peak.
inline constexpr int burstStart = 256;
inline std::vector<float> fullScaleBurst (double sampleRate, int length)
{
    std::vector<float> burst (static_cast<std::size_t> (length));
    for (int n = burstStart; n < length; ++n)
        burst[static_cast<std::size_t> (n)] = static_cast<float> (std::cos (2.0 * std::numbers::pi * 1000.0 * (n - burstStart) / sampleRate));
    return burst;
}

// One of dyn-lab's Limiter reference signals at a Ceiling, the tones and noise 12 dB over it (LIMITER_PUSH_DB),
// length samples long.
struct LimiterSignal
{
    const char* name;
    std::vector<float> (*make) (double ceilingDb, double sampleRate, int length);
};

inline const std::vector<LimiterSignal>& limiterSignals()
{
    static const std::vector<LimiterSignal> all {
        { "full-scale burst", [] (double, double sampleRate, int length) { return fullScaleBurst (sampleRate, length); } },
        { "10 kHz tone", [] (double ceilingDb, double sampleRate, int length) { return limiterTone (10000.0, ceilingDb + 12.0, sampleRate, length); } },
        { "19 kHz tone", [] (double ceilingDb, double sampleRate, int length) { return limiterTone (19000.0, ceilingDb + 12.0, sampleRate, length); } },
        { "noise", [] (double ceilingDb, double sampleRate, int length) { return bandLimitedNoise (ceilingDb + 12.0, sampleRate, length); } },
    };
    return all;
}


// --- The performance scenes: seeded noise bursts, and the settings the CPU budget and the render scenes share -----

// Noise bursts, the CPU budget's input and the render scenes': loud for the first burstLoudSeconds of every
// burstPeriodSeconds and burstQuietDb under that for the rest, so the compressor, the Gate and the Limiter keep moving.
inline constexpr double burstPeriodSeconds = 0.2;
inline constexpr double burstLoudSeconds = 0.1;
inline constexpr double burstQuietDb = -34.0;

// The processing time this thread has used, in seconds: CPU time where the system gives it per thread, so time the
// thread spends waiting for a core on a busy machine, or sleeping, isn't counted; wall-clock time otherwise (Windows,
// whose thread times tick too coarsely to time a tenth of a second). What the CPU budget and the editor's CPU benchmark
// time with.
inline double threadSeconds()
{
#if defined(_WIN32)
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
#else
    timespec now {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &now);
    return static_cast<double> (now.tv_sec) + 1.0e-9 * static_cast<double> (now.tv_nsec);
#endif
}

// --- Auto Gain's reference signal ----------------------------------------------------------------------------

// dyn-lab's reference signal (tools/dyn-lab/USAGE.md, "autogain"), written again from its description: pink-like noise
// from a 32-bit linear congruential generator (seed 1) through Paul Kellet's three-pole filter (PinkFilter), 0.5 s at
// 48 kHz at each Detection Level from -40 to 0 dB in 2 dB steps, lowest first, each segment at the power of a sine whose
// peak reads its level.
inline constexpr double referenceRate = 48000.0;

inline std::vector<std::vector<float>> referenceSegments()
{
    std::uint32_t state = 1;
    PinkFilter pink;
    std::vector<std::vector<float>> segments;
    for (int levelDb = -40; levelDb <= 0; levelDb += 2)
    {
        std::vector<double> noise (static_cast<std::size_t> (0.5 * referenceRate));
        double power = 0.0;
        for (auto& x : noise)
        {
            state = 1664525u * state + 1013904223u;
            x = pink (state / 2147483648.0 - 1.0);
            power += x * x;
        }
        const double scale = std::sqrt (std::pow (10.0, levelDb / 10.0) / 2.0 / (power / static_cast<double> (noise.size())));
        auto& segment = segments.emplace_back();
        for (const double x : noise)
            segment.push_back (static_cast<float> (x * scale));
    }
    return segments;
}

// The reference signal's long-term level difference through a fresh mono Engine with settings, output minus input, in
// dB, as dyn-lab measures it: each segment's level difference (its power ratio), averaged in dB over the segments. The
// segments play one after another, in blocks of 512.
inline double referenceLevelDifferenceDb (const Settings& settings)
{
    const auto segments = referenceSegments();
    Engine engine;
    engine.prepare (referenceRate, 512, 1);
    engine.setSettings (settings);
    double sumDb = 0.0;
    for (const auto& segment : segments)
    {
        Channels audio { segment };
        processInBlocks (engine, audio, { 512 });
        double powerIn = 0.0, powerOut = 0.0;
        for (std::size_t i = 0; i < segment.size(); ++i)
        {
            powerIn += static_cast<double> (segment[i]) * segment[i];
            powerOut += static_cast<double> (audio.front()[i]) * audio.front()[i];
        }
        sumDb += 10.0 * std::log10 (powerOut / powerIn);
    }
    return sumDb / static_cast<double> (segments.size());
}

// How far Auto Gain may let the reference signal's level move, in dB: dyn-lab's AUTO_GAIN_TOLERANCE, over its Auto Gain
// grid and along every Style's Comp Curve (tools/dyn-lab/USAGE.md, "autogain" and "Comp").
inline constexpr double autoGainToleranceDb = 1.0;

// Every Style, in the frozen order, as the tests know it from dyn-lab's STYLE_DEFAULTS, written here apart from the
// Style table.
inline const std::vector<Style>& everyStyle()
{
    static const std::vector<Style> all { Style::Clean, Style::VCA,        Style::FET, Style::Opto,
                                          Style::Vocal, Style::Instrument, Style::Bus, Style::Drums };
    return all;
}

// The worst case: every stage on, at its most costly. FET with its full Colour, High Quality at 8x Oversampling (the
// cap at each rate: 4x at 96 kHz) with the most Lookahead, Saturation on, the Gate on and closing on the bursts' quiet
// part (its Threshold over burstQuietDb), Dry and Wet both at 0 dB, and the Limiter on and limiting, Output Gain driving
// the bursts' loud part well over its Ceiling, so its true-peak estimator and gain both work on every run.
inline Settings worstCaseSettings()
{
    Settings settings;
    settings.gate.on = true;
    settings.gate.thresholdDb = -20.0;
    settings.character = Character::FET;
    settings.colour = parameterRanges::colour.high;
    settings.saturation = true;
    settings.dryDb = 0.0;
    settings.wetDb = 0.0;
    settings.outputGainDb = 12.0;
    settings.limiter = true;
    settings.processingMode = ProcessingMode::HighQuality;
    settings.lookaheadMs = parameterRanges::lookahead.high;
    settings.oversampling = Oversampling::x8;
    return settings;
}

} // namespace comp1::test
