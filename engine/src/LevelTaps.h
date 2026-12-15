#pragma once

// The taps comp1 adds to plugkit's Output Level: a run's levels (RunLevels), gathered on the audio thread; the level
// history (LevelHistory), which carries a record of each run to one reader thread; and the input and output taps
// (MeanTap), which carry the mean of a block's channels to one; all on plugkit's TapRing.

#include "comp1/Engine.h"

#include <plugkit/OutputLevel.h>
#include <plugkit/RunGrid.h>
#include <plugkit/TapRing.h>
#include <plugkit/Units.h>

#include <algorithm>
#include <cmath>

namespace comp1
{

// The levels of the run in progress, gathered on the audio thread as the run is played: the peak Input Level and
// Output Level over every channel, the compressor's, the Gate's and the Limiter's most Gain Reduction, and the loudest
// Detection Level. The Gate and the Limiter note their gain, and take() works out each one's Gain Reduction once, from
// the run's smallest gain. take() makes the run's record and starts the next run afresh.
class RunLevels
{
public:
    // A piece of one channel's input, as process() receives it, non-finite samples silenced.
    void noteInput (const float* samples, int count) { inputPeak = std::max (inputPeak, peakOf (samples, count)); }

    // A piece of one channel's output, after everything.
    void noteOutput (const float* samples, int count) { outputPeak = std::max (outputPeak, peakOf (samples, count)); }

    // One sample of one channel at the detector: the Detection Level it compared with Threshold, and the Gain
    // Reduction the compressor applied for it, 0 or more.
    void noteDetection (double detectionLevelDb, double gainReductionDb)
    {
        loudestDetectionDb = std::max (loudestDetectionDb, detectionLevelDb);
        mostGainReductionDb = std::max (mostGainReductionDb, gainReductionDb);
    }

    // One sample's gain from the Gate, which puts one gain on every channel: 1 for none.
    void noteGateGain (double gain) { smallestGateGain = std::min (smallestGateGain, gain); }

    // One sample's gain from the Limiter, which puts one gain on every channel, after its on/off crossfade and before
    // Zero Latency's safety clip: 1 for none.
    void noteLimiterGain (double gain) { smallestLimiterGain = std::min (smallestLimiterGain, gain); }

    LevelRecord take()
    {
        const LevelRecord record { .inputDb = levelDb (inputPeak),
                                   .outputDb = levelDb (outputPeak),
                                   .gainReductionDb = mostGainReductionDb,
                                   .detectionLevelDb = atLeastFloor (loudestDetectionDb),
                                   .gateGainReductionDb = reductionOf (smallestGateGain),
                                   .limiterGainReductionDb = reductionOf (smallestLimiterGain) };
        *this = {};
        return record;
    }

private:
    static float peakOf (const float* samples, int count)
    {
        float peak = 0.0f;
        for (int i = 0; i < count; ++i)
            peak = std::max (peak, std::abs (samples[i]));
        return peak;
    }

    // At least the floor; the floor too for NaN.
    static double atLeastFloor (double db) { return db > plugkit::levelFloorDb ? db : plugkit::levelFloorDb; }

    static double levelDb (float peak) { return atLeastFloor (plugkit::gainToDecibels (static_cast<double> (peak))); }

    // A run's smallest gain as its most Gain Reduction in dB: exactly 0 for a gain of 1.
    static double reductionOf (double gain) { return gain < 1.0 ? -plugkit::gainToDecibels (gain) : 0.0; }

    float inputPeak = 0.0f, outputPeak = 0.0f;
    double loudestDetectionDb = plugkit::levelFloorDb, mostGainReductionDb = 0.0;
    double smallestGateGain = 1.0, smallestLimiterGain = 1.0;
};

// The level history: a record per completed run, on plugkit's TapRing (plugkit/TapRing.h), the ring comp1 lifted there.
using LevelHistory = plugkit::TapRing<LevelRecord, plugkit::runSamples>;

// The input and output taps: plugkit's MeanTap (plugkit/TapRing.h), the mean of the channels at a point on the audio
// path, a sample per input sample.
using plugkit::MeanTap;

} // namespace comp1
