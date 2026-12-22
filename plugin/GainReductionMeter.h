#pragma once

#include "LevelHistory.h"
#include "plugkit/ui/GainReductionMeter.h"

namespace comp1
{

using GainReductionMeter = plugkit::ui::GainReductionMeter;

inline GainReductionMeter makeGainReductionMeter (LevelHistory& history)
{
    return { history, &LevelRecord::gainReductionDb, "Gain Reduction" };
}

} // namespace comp1
