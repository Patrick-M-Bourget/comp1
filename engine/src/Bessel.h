#pragma once

// The Kaiser window's Bessel function, shared by the Oversampling filters' design and the Limiter's true-peak
// estimator: plugkit's (plugkit/Bessel.h), the code comp1 lifted there.

#include <plugkit/Bessel.h>

namespace comp1
{

using plugkit::besselI0;

} // namespace comp1
