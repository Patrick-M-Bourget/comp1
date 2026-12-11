#include "Bessel.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace comp1;
using Catch::Matchers::WithinRel;

// comp1::besselI0, the modified Bessel function I0 by its power series: known values, the betas the Engine uses,
// and even-in-x (the series only sees x^2).

TEST_CASE ("Bessel I0 is exactly 1.0 at x = 0.0")
{
    CHECK (besselI0 (0.0) == 1.0);
}

TEST_CASE ("Bessel I0 matches known values")
{
    CHECK_THAT (besselI0 (0.5), WithinRel (1.0634833707413235193, 1.0e-14));
    CHECK_THAT (besselI0 (1.0), WithinRel (1.2660658777520083356, 1.0e-14));
    CHECK_THAT (besselI0 (5.0), WithinRel (27.239871823604446895, 1.0e-14));
    CHECK_THAT (besselI0 (10.0), WithinRel (2815.7166284662544715, 1.0e-14));
    CHECK_THAT (besselI0 (20.0), WithinRel (43558282.559553533272, 1.0e-14));
    CHECK_THAT (besselI0 (50.0), WithinRel (2.9325537838493363267e20, 1.0e-14));
}

TEST_CASE ("Bessel I0 matches the betas the Engine uses")
{
    // The Limiter's true-peak estimator.
    CHECK_THAT (besselI0 (6.0), WithinRel (67.234406976477975326, 1.0e-14));
    // The Oversampler's Kaiser windows.
    CHECK_THAT (besselI0 (0.1102 * (100.0 - 8.7)), WithinRel (2984.2185776558968250, 1.0e-14));
}

TEST_CASE ("Bessel I0 is even in x, exactly")
{
    CHECK (besselI0 (-1.0) == besselI0 (1.0));
    CHECK (besselI0 (-5.0) == besselI0 (5.0));
    CHECK (besselI0 (-20.0) == besselI0 (20.0));
}
