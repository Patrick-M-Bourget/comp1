#pragma once

// The Limiter: the Ceiling held on the sample peak with no latency in Zero Latency, or on an 8x true-peak estimate
// over the Limiter reserve in High Quality (comp1/Latency.h). plugkit's Limiter (plugkit/Limiter.h), the code comp1
// lifted there, played by Processing Mode, noting its gain in the run's levels.

#include "LevelTaps.h"
#include "comp1/Engine.h"

#include <plugkit/Limiter.h>

namespace comp1
{

class Limiter : public plugkit::dynamics::Limiter
{
public:
    // Limits block in place on path's Limiter, noting the gain it applies at each sample in levels.
    void process (AudioBlock block, ProcessingMode path, RunLevels& levels)
    {
        plugkit::dynamics::Limiter::process (block, path == ProcessingMode::HighQuality ? Path::highQuality : Path::zeroLatency,
                                             [&levels] (double gain) { levels.noteLimiterGain (gain); });
    }
};

} // namespace comp1
