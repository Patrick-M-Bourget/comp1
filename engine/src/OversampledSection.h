#pragma once

// One Oversampling section: a nonlinear stage's residual run oversampled at a fixed delay whatever the factor (ADR
// 0009). plugkit's OversampledSection (plugkit/OversampledSection.h), the code comp1 lifted there, prepared with
// comp1's section delay and its mode fade.

#include "ModeFade.h"
#include "comp1/Latency.h"

#include <plugkit/OversampledSection.h>

namespace comp1
{

class OversampledSection : public plugkit::OversampledSection
{
public:
    // Allocates for up to numChannels channels of up to maxSamples a piece, at oversamplingSectionSamples of delay.
    void prepare (double sampleRate, int numChannels, int maxSamples)
    {
        plugkit::OversampledSection::prepare (sampleRate, numChannels, maxSamples, oversamplingSectionSamples, ModeFade::fadeMs);
    }
};

} // namespace comp1
