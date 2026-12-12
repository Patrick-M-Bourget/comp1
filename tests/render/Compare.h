#pragma once

// How the null check compares two renders of a scene (docs/performance.md, "Null check"): bit-identical is "exact";
// otherwise the worst sample deviation, in dBFS, is held to the bar.

#include <plugkit/test/Render.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace comp1::test
{

// How a render compares with its reference: plugkit's (plugkit/test/Render.h), the code comp1 lifted there.
using plugkit::test::Comparison;
using plugkit::test::compare;

} // namespace comp1::test
