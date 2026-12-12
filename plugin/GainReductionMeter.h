#pragma once

// A Gain Reduction meter, the gate's, the compressor's or the limiter's: plugkit's (plugkit/ui/GainReductionMeter.h),
// the code comp1 lifted there, made from comp1's level history with makeGainReductionMeter().

#include "LevelHistory.h"
#include "plugkit/ui/GainReductionMeter.h"

namespace comp1
{

using GainReductionMeter = plugkit::ui::GainReductionMeter;

// The stage whose Gain Reduction a meter shows.
enum class GainReductionStage
{
    gate,
    compressor,
    limiter
};

// The meter for stage's Gain Reduction, named as a screen reader and a test find it.
inline GainReductionMeter makeGainReductionMeter (LevelHistory& history, GainReductionStage stage = GainReductionStage::compressor)
{
    switch (stage)
    {
        case GainReductionStage::gate: return { history, &LevelRecord::gateGainReductionDb, "Gate Gain Reduction" };
        case GainReductionStage::limiter: return { history, &LevelRecord::limiterGainReductionDb, "Limiter Gain Reduction" };
        case GainReductionStage::compressor: break;
    }
    return { history, &LevelRecord::gainReductionDb, "Gain Reduction" };
}

} // namespace comp1
