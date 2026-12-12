#pragma once

// High Quality's Lookahead: the audio the compressor applies gain to is delayed by the whole Lookahead budget
// (comp1/Latency.h), and the detection signal by the budget less Lookahead, so the detector meets the audio Lookahead
// early. Moving Lookahead moves only the detection signal's delay, never the audio's, so the audio is never resampled.
//
// plugkit's Lookahead stage (plugkit/Lookahead.h), the code comp1 lifted there, prepared with comp1's budget; it
// delays while in High Quality.

#include "comp1/Latency.h"

#include <plugkit/Lookahead.h>

namespace comp1
{

class LookaheadStage : public plugkit::dynamics::LookaheadStage
{
public:
    // Allocates for up to numChannels channels of up to maxSamples a piece, and comp1's Lookahead budget at newSampleRate.
    void prepare (double newSampleRate, int numChannels, int maxSamples)
    {
        plugkit::dynamics::LookaheadStage::prepare (newSampleRate, numChannels, maxSamples, lookaheadBudgetSamples (newSampleRate));
    }
};

} // namespace comp1
