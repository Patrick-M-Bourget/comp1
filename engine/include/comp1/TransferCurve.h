#pragma once

// The Transfer Curve: the Gain Reduction every Character's gain computer asks for at a Detection Level, from Threshold,
// Ratio, Knee and Range. Public, so the editor draws the curve the Engine plays from the same function.

#include "comp1/Settings.h"

#include <plugkit/TransferCurve.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace comp1::clean
{

// The settings the gain computer reads (Curve) and the Gain Reduction they ask for at a Detection Level
// (gainReduction) are plugkit's (plugkit/TransferCurve.h), the code comp1 lifted there; comp1 adds how its settings
// make one.
using plugkit::dynamics::Curve;
using plugkit::dynamics::gainReduction;

// Both Learn and Auto invert the exact soft-knee curve. Prefer the highest
// threshold reaching the target (even with a Range plateau), clamped to
// the parameter limits. No setting can help a silent key or a unity ratio.
inline std::optional<double> thresholdForReduction (double levelDb, Curve curve, double targetDb = 3.0)
{
    auto low = parameterRanges::threshold.low;
    auto high = parameterRanges::threshold.high;
    curve.thresholdDb = low;
    if (! std::isfinite (levelDb) || gainReduction (levelDb, curve) <= 0.0)
        return std::nullopt;
    const double target = std::min (targetDb, curve.rangeDb);
    for (int i = 0; i < 32; ++i)
    {
        curve.thresholdDb = (low + high) / 2.0;
        if (gainReduction (levelDb, curve) >= target)
            low = curve.thresholdDb;
        else
            high = curve.thresholdDb;
    }
    return high;
}

inline Curve curveOf (const Settings& settings)
{
    return { .thresholdDb = settings.thresholdDb,
             .inverseRatio = 1.0 / settings.ratio,
             .kneeDb = settings.kneeDb,
             .rangeDb = settings.rangeDb };
}

// The gain computer's settings the compressor plays, settled: curveOf's, with Threshold and 1/Ratio from the Comp
// Curve at Comp while Comp Follow is on (ADR 0004).
inline Curve playedCurveOf (const Settings& settings)
{
    auto curve = curveOf (settings);
    if (settings.compFollow)
    {
        curve.thresholdDb = compThresholdDb (settings.compCurve, settings.comp);
        curve.inverseRatio = compInverseRatio (settings.compCurve, settings.comp);
    }
    return curve;
}

} // namespace comp1::clean
