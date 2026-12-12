#pragma once

// The detection stage: Internal or External detection, with the Detection EQ, and the Mid and Side for Stereo
// Placement. plugkit's (plugkit/Detection.h), the code comp1 lifted there.

#include "DetectionEq.h"
#include "comp1/Engine.h"

#include <plugkit/Detection.h>

namespace comp1
{

using plugkit::dynamics::DetectionSignal;
using plugkit::dynamics::DetectionStage;

} // namespace comp1
