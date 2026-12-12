#pragma once

// The delay-matched Dry/Wet sum: the Dry path delayed by the Wet path's latency in High Quality (comp1/Latency.h), by
// nothing in Zero Latency. plugkit's DryWet (plugkit/DryWet.h), the code comp1 lifted there, prepared with comp1's Wet
// path latency and split by Processing Mode.

#include "comp1/Engine.h"
#include "comp1/Latency.h"

#include <plugkit/DryWet.h>

namespace comp1
{

class DryWet : public plugkit::DryWet
{
public:
    // Allocates for up to numChannels channels of up to maxSamples a piece, and High Quality's Wet path latency.
    void prepare (double sampleRate, int numChannels, int maxSamples)
    {
        plugkit::DryWet::prepare (sampleRate, numChannels, maxSamples, wetPathLatencySamples (ProcessingMode::HighQuality, sampleRate));
    }

    // Takes the Dry path's piece of input, delayed in High Quality.
    void split (ConstAudioBlock input, ProcessingMode path) { plugkit::DryWet::split (input, path == ProcessingMode::HighQuality); }
};

} // namespace comp1
