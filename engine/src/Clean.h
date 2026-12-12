#pragma once

// The Clean Character: feedforward, after Giannoulis, Massberg & Reiss (2012), "Digital Dynamic Range Compressor
// Design — A Tutorial and Analysis", as dyn-lab models it (tools/dyn-lab/USAGE.md). Its gain computer (the Transfer
// Curve, comp1/TransferCurve.h) and detector are kept apart from the rest of the Engine, so another Character can
// bring its own. The detector and its timing are plugkit's (plugkit/Detector.h), the code comp1 lifted there.

#include "AutoRelease.h"
#include "comp1/TransferCurve.h"

#include <plugkit/Detector.h>

namespace comp1::clean
{

using plugkit::dynamics::Detector;
using plugkit::dynamics::pole;
using plugkit::dynamics::Timing;
using plugkit::dynamics::timing;

} // namespace comp1::clean
