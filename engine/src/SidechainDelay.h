#pragma once

// The Sidechain delayed to match the audio. plugkit's (plugkit/SidechainDelay.h), the code comp1 lifted there; comp1
// delays it while in High Quality.

#include "DelayLine.h"
#include "comp1/Engine.h"

#include <plugkit/SidechainDelay.h>

namespace comp1
{

using plugkit::dynamics::SidechainDelay;

} // namespace comp1
