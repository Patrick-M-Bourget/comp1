#include "comp1/Engine.h"
#include <plugkit/InputStage.h>
#include <plugkit/Units.h>

#include "Audition.h"
#include "Colour.h"
#include "Compressor.h"
#include "Detection.h"
#include <limits>
#include "DryWet.h"
#include "Glide.h"
#include "GlidingGain.h"
#include "GlobalBypass.h"
#include "LevelTaps.h"
#include "Lookahead.h"
#include "ModeFade.h"
#include "StereoPlacement.h"
#include "OversampledSection.h"
#include "comp1/Latency.h"

#include <plugkit/LatestValue.h>
#include <plugkit/NoSubnormals.h>
#include <plugkit/OutputLevelTap.h>
#include <plugkit/RunGrid.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <vector>

namespace comp1
{

struct Engine::Impl
{
    int numChannels = 0;
    double sampleRate = 44100.0;

    plugkit::LatestValue<Settings> handoff;
    Settings settings;          // the newest settings the audio thread has taken
    bool snapToSettings = true; // after prepare, settings apply at once instead of gliding

    // Where the next sample falls in the grid of runs of plugkit::runSamples samples that starts at prepare() and
    // carries across process() calls.
    int gridPosition = 0;
    std::vector<float*> subBlock; // per channel

    DetectionStage detection;
    Compressor compressor;
    static constexpr double inactive = std::numeric_limits<double>::quiet_NaN();
    std::atomic<double> thresholdDb { inactive };
    ColourControls colourControls; // the compressor's, for the After section
    ColourStage colour;
    GlidingGain autoGain;
    plugkit::InputStage input;
    plugkit::OutputStage output;
    OversampledSection afterSection;
    // Zero Latency's After section at the host rate: its input, then its residual, per channel.
    std::vector<std::vector<double>> hostRate;
    std::vector<double*> hostRatePointers;
    LookaheadStage lookahead;
    ModeFade modeFade;
    Audition audition;
    DryWet dryWet;
    GlobalBypass globalBypass;

    // The Output Level, per channel. Fixed in size, so a reader never meets a tap a prepare() has moved.
    static constexpr int maxOutputLevelChannels = 2;
    std::array<plugkit::OutputLevelTap, maxOutputLevelChannels> outputLevels;
    std::atomic<int> outputLevelChannels { 0 };
    RunLevels runLevels;
    LevelHistory levelHistory;
    MeanTap inputTap, outputTap, keyTap;

    MeanTap& tap (Tap which) { return which == Tap::key ? keyTap : which == Tap::input ? inputTap : outputTap; }
    const MeanTap& tap (Tap which) const { return which == Tap::key ? keyTap : which == Tap::input ? inputTap : outputTap; }

    void applySettings()
    {
        const auto* latest = handoff.takeLatest();
        if (latest == nullptr && ! snapToSettings)
            return;
        if (latest != nullptr)
            settings = *latest;
        detection.setSource (settings.detectionSource);
        detection.setDetectionEq (settings.detectionEq, snapToSettings);
        if (numChannels == 1)
        {
            auto mono = settings;
            mono.stereoPlacement = StereoPlacement::Stereo;
            compressor.setSettings (mono, snapToSettings);
        }
        else
            compressor.setSettings (settings, snapToSettings);
        autoGain.setTargetDb (compressor.autoGainDb(), snapToSettings);
        input.setSettings ({ settings.inputGainDb, settings.inputPan }, snapToSettings);
        // Fold the blend into the existing time-aligned, smoothed parallel paths.
        const double mix = std::clamp (settings.mix, 0.0, 1.0);
        const auto levelDb = [] (double gain) { return gain > 0.0 ? plugkit::gainToDecibels (gain) : -parameterRanges::inf; };
        dryWet.setLevels (levelDb (1.0 - mix), levelDb (mix), snapToSettings);
        output.setSettings ({ settings.outputGainDb, settings.outputPan, settings.panMode, settings.phaseInvert }, 0.0, snapToSettings);
        audition.setHeld (settings.detectionAudition, snapToSettings);
        audition.setPlacement (settings.stereoPlacement, snapToSettings);
        lookahead.setLookahead (settings.lookaheadMs, snapToSettings);
        const auto oversampling = oversamplingInForce (settings.oversampling, sampleRate);
        afterSection.setOversampling (oversampling, snapToSettings);
        glideTo (modeFade, settings.processingMode, snapToSettings);
        globalBypass.setOn (settings.globalBypass, snapToSettings);
        snapToSettings = false;
    }

    // The piece of main's first channels from start, for count samples, in place: a non-finite input sample (nan,
    // inf) never reaches the output, nor the detector, whose Gain Reduction it would hold forever, so it plays as
    // silence. Its Input Level is noted.
    AudioBlock sanitisedInput (AudioBlock main, int channels, int start, int count)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            float* samples = main.channels[ch] + start;
            subBlock[static_cast<std::size_t> (ch)] = samples;
            for (int i = 0; i < count; ++i)
                samples[i] = std::isfinite (samples[i]) ? samples[i] : 0.0f;
            runLevels.noteInput (samples, count);
        }
        return { subBlock.data(), channels, count };
    }

    void wetPath (AudioBlock wet, const ConstAudioBlock* sidechainPiece, ProcessingMode path)
    {
        if (gridPosition == 0)
            afterSection.startRun();
        const bool highQuality = path == ProcessingMode::HighQuality;
        const auto detected = detection.process ({ wet.channels, wet.numChannels, wet.numSamples }, sidechainPiece);
        // Tap the same filtered detector used by Key Listen, before audition gain and delay.
        // A mono sum of the *rendered* Side signal would cancel the inverted right channel.
        const auto part = wet.numChannels == 2 ? routed (settings.stereoPlacement) : plugkit::StereoPlacement::Stereo;
        if (part == plugkit::StereoPlacement::Stereo)
            keyTap.push ({ detected.channels, detected.numChannels, detected.numSamples });
        else
        {
            const auto* signal = detected.partFollowedBy (part);
            keyTap.push ({ &signal, 1, detected.numSamples });
        }
        if (gridPosition == 0)
        {
            compressor.startRun();
            lookahead.startRun();
        }
        compressor.process (lookahead.process (detected, wet, highQuality), wet, runLevels, colourControls);
        outputTap.push ({ wet.channels, wet.numChannels, wet.numSamples });
        after (wet, highQuality);
        autoGain.process (wet);
        dryWet.sum (wet);
        audition.process (detected, wet, highQuality);
        output.process (wet);
        globalBypass.process (wet);
        modeFade.process (wet);
    }

    void after (AudioBlock wet, bool highQuality)
    {
        colour.startPiece (colourControls);
        const bool colourHeard = colourControls.heard();
        const auto residual = [this, colourHeard] (ConstAudioBlock host, double* const* oversampled, int factor) {
            return afterResidual (host, oversampled, factor, colourHeard);
        };
        if (highQuality)
        {
            afterSection.process (wet, colourHeard, residual);
            return;
        }
        const ConstAudioBlock host { wet.channels, wet.numChannels, wet.numSamples };
        afterSection.write (host);
        if (colourHeard)
            for (int ch = 0; ch < wet.numChannels; ++ch)
                std::copy_n (wet.channels[ch], wet.numSamples, hostRatePointers[static_cast<std::size_t> (ch)]);
        if (! residual (host, hostRatePointers.data(), 1))
            return;
        // As High Quality's section adds the residual at 1x.
        for (int ch = 0; ch < wet.numChannels; ++ch)
            for (int i = 0; i < wet.numSamples; ++i)
                wet.channels[ch][i] = static_cast<float> (wet.channels[ch][i] + hostRatePointers[static_cast<std::size_t> (ch)][i]);
    }

    bool afterResidual (ConstAudioBlock host, double* const* oversampled, int factor, bool colourHeard)
    {
        if (! colourHeard)
        {
            colour.follow (colourControls, host.channels, host.numChannels, host.numSamples);
            return false;
        }
        colour.residual (colourControls, oversampled, host.numChannels, host.numSamples, factor);
        const double* const* coloured = colour.residuals();
        const int count = host.numSamples * factor;
        for (int ch = 0; ch < host.numChannels; ++ch)
            std::copy_n (coloured[ch], count, oversampled[ch]);
        return true;
    }

    // The Output Level of what the piece sends on, after everything.
    void noteOutputLevels (AudioBlock out)
    {
        for (int ch = 0; ch < std::min (out.numChannels, maxOutputLevelChannels); ++ch)
            outputLevels[static_cast<std::size_t> (ch)].process (out.channels[ch], out.numSamples);
        for (int ch = 0; ch < out.numChannels; ++ch)
            runLevels.noteOutput (out.channels[ch], out.numSamples);
    }
};

Engine::Engine() : impl (std::make_unique<Impl>()) {}
Engine::~Engine() = default;

void Engine::prepare (double sampleRate, int, int numChannels)
{
    impl->numChannels = numChannels;
    impl->thresholdDb.store (Impl::inactive, std::memory_order_relaxed);
    impl->gridPosition = 0;
    impl->subBlock.assign (static_cast<std::size_t> (std::max (numChannels, 0)), nullptr);
    impl->detection.prepare (sampleRate, numChannels, plugkit::runSamples);
    impl->compressor.prepare (sampleRate, numChannels);
    impl->colourControls.prepare (numChannels, plugkit::runSamples);
    impl->colour.prepare (numChannels, plugkit::runSamples * factorOf (maxOversampling (sampleRate)));
    impl->hostRate.assign (static_cast<std::size_t> (std::max (numChannels, 0)), std::vector<double> (static_cast<std::size_t> (plugkit::runSamples)));
    impl->hostRatePointers.clear();
    for (auto& channel : impl->hostRate)
        impl->hostRatePointers.push_back (channel.data());
    impl->autoGain.prepare (sampleRate);
    impl->input.prepare (sampleRate, numChannels);
    impl->output.prepare (sampleRate, numChannels);
    impl->lookahead.prepare (sampleRate, numChannels, plugkit::runSamples);
    impl->sampleRate = sampleRate;
    impl->afterSection.prepare (sampleRate, numChannels, plugkit::runSamples);
    impl->modeFade.prepare (sampleRate);
    impl->audition.prepare (sampleRate, numChannels);
    impl->dryWet.prepare (sampleRate, numChannels, plugkit::runSamples);
    impl->globalBypass.prepare (sampleRate, numChannels);
    const int outputLevelChannels = std::clamp (numChannels, 0, Impl::maxOutputLevelChannels);
    for (int ch = 0; ch < outputLevelChannels; ++ch)
        impl->outputLevels[static_cast<std::size_t> (ch)].prepare (sampleRate);
    impl->outputLevelChannels.store (outputLevelChannels, std::memory_order_release);
    impl->runLevels = {};
    impl->levelHistory.prepare (sampleRate);
    impl->inputTap.prepare (sampleRate);
    impl->outputTap.prepare (sampleRate);
    impl->keyTap.prepare (sampleRate);
    impl->snapToSettings = true;
}

void Engine::clearAuditionFade() noexcept { impl->audition.setHeld (false, true); }

void Engine::setSettings (const Settings& settings)
{
    impl->handoff.publish (settings);
}

void Engine::process (AudioBlock main, const ConstAudioBlock* sidechain)
{
    const plugkit::NoSubnormals noSubnormals;
    impl->applySettings();

    const int channels = std::min (main.numChannels, impl->numChannels);
    // The Sidechain counts as connected only with a channel and a whole block of samples, and it contributes its first
    // two channels.
    const bool sidechainConnected = sidechain != nullptr && sidechain->numChannels > 0 && sidechain->numSamples >= main.numSamples;
    std::array<const float*, 2> sidechainPiece {};
    const int sidechainChannels = sidechainConnected ? std::min (sidechain->numChannels, 2) : 0;
    for (int start = 0, count = 0; start < main.numSamples; start += count)
    {
        // The rest of the grid's run, or of the block where it ends first, leaving the run open; or less, so that a
        // Processing Mode switch swaps paths between pieces.
        const auto path = impl->modeFade.startPiece();
        count = std::min ({ plugkit::runSamples - impl->gridPosition, main.numSamples - start, impl->modeFade.pieceLimit() });
        const auto wet = impl->sanitisedInput (main, channels, start, count);
        for (int ch = 0; ch < sidechainChannels; ++ch)
            sidechainPiece[static_cast<std::size_t> (ch)] = sidechain->channels[ch] + start;
        const ConstAudioBlock sidechainBlock { sidechainPiece.data(), sidechainChannels, count };
        const auto* sidechainPieceOrNone = sidechainConnected ? &sidechainBlock : nullptr;
        // Global Bypass's reference is the input scrubbed of non-finite samples, before anything processes it.
        impl->globalBypass.takeInput ({ wet.channels, wet.numChannels, wet.numSamples }, path);
        impl->input.process (wet);
        impl->inputTap.push ({ wet.channels, wet.numChannels, wet.numSamples });
        impl->dryWet.split ({ wet.channels, wet.numChannels, wet.numSamples }, path);
        impl->wetPath (wet, sidechainPieceOrNone, path);
        impl->noteOutputLevels (wet);

        impl->gridPosition += count;
        if (impl->gridPosition == plugkit::runSamples)
        {
            impl->gridPosition = 0;
            const auto record = impl->runLevels.take();
            if (impl->settings.autoThreshold)
                impl->compressor.observeLevel (record.detectionLevelDb);
            impl->levelHistory.push (record);
        }
    }
    impl->thresholdDb.store (impl->settings.autoThreshold
                             ? impl->compressor.effectiveThresholdDb() : Impl::inactive, std::memory_order_relaxed);
}

double Engine::effectiveThresholdDb() const
{
    return impl->thresholdDb.load (std::memory_order_relaxed);
}

int Engine::outputLevelChannels() const
{
    return impl->outputLevelChannels.load (std::memory_order_acquire);
}

plugkit::OutputLevel Engine::readOutputLevel (int channel)
{
    return channel >= 0 && channel < outputLevelChannels() ? impl->outputLevels[static_cast<std::size_t> (channel)].read() : plugkit::OutputLevel {};
}

int Engine::readLevels (LevelRecord* destination, int maxRecords)
{
    return impl->levelHistory.pop (destination, maxRecords);
}

void Engine::skipLevels()
{
    impl->levelHistory.skip();
}

int Engine::levelHistoryCapacity() const
{
    return impl->levelHistory.capacity();
}

int Engine::read (Tap tap, float* destination, int maxSamples)
{
    return impl->tap (tap).pop (destination, maxSamples);
}

void Engine::skip (Tap tap)
{
    impl->tap (tap).skip();
}

int Engine::capacity (Tap tap) const
{
    return impl->tap (tap).capacity();
}

} // namespace comp1
