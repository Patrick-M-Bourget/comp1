#pragma once

// How every gliding setting takes a new value, and when a glide counts as arrived: plugkit's (plugkit/Glide.h),
// the code comp1 lifted there.

#include <plugkit/Glide.h>

namespace comp1
{

using plugkit::dynamics::arrivalTolerance;
using plugkit::dynamics::glideTo;

} // namespace comp1
