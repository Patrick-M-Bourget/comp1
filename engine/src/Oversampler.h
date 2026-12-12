#pragma once

// The Oversampling filters: the 2x, 4x and 8x half-band stages. plugkit's (plugkit/Oversampler.h), the code comp1
// lifted there.

#include "comp1/Latency.h"
#include "comp1/Settings.h"

#include <plugkit/Oversampler.h>

namespace comp1
{

namespace oversampling = plugkit::oversampling;

} // namespace comp1
