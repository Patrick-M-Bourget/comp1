#pragma once

// The latency each Processing Mode reports, in host samples: plain functions of the mode and the sample rate, so the
// Plugin Shell and the tests ask from any thread. Zero Latency reports 0. High Quality reports one fixed latency per
// sample rate. One Colour oversampling section follows compression.

#include "comp1/Settings.h"

#include <algorithm>
#include <cmath>

namespace comp1
{

inline constexpr int oversamplingSectionSamples = 64;
inline constexpr int oversamplingReserveSamples = oversamplingSectionSamples;

// The highest internal rate Oversampling runs at (ADR 0001, dyn-lab's MAX_INTERNAL_RATE_HZ), each Oversampling's
// factor, the largest allowed at a sample rate (the editor offers only the choices at or under it), and the one a
// setting plays at: plugkit's (plugkit/Oversampling.h).
using plugkit::factorOf;
using plugkit::maxInternalRateHz;
using plugkit::maxOversampling;
using plugkit::oversamplingInForce;

// The Lookahead budget: Lookahead's top, so every Lookahead fits within it.
inline constexpr double lookaheadBudgetMs = parameterRanges::lookahead.high;

// A time in host samples, rounded up so the time always fits.
inline int wholeSamples (double ms, double sampleRate)
{
    return static_cast<int> (std::ceil (ms * sampleRate / 1000.0));
}

inline int lookaheadBudgetSamples (double sampleRate) { return wholeSamples (lookaheadBudgetMs, sampleRate); }

// The Wet path's delay up to the Dry/Wet sum: the Oversampling reserve and the Lookahead budget in High Quality, 0 in
// Zero Latency. What the Dry path is delayed by.
inline int wetPathLatencySamples (ProcessingMode mode, double sampleRate)
{
    return mode == ProcessingMode::HighQuality ? oversamplingReserveSamples + lookaheadBudgetSamples (sampleRate) : 0;
}

inline int latencySamples (ProcessingMode mode, double sampleRate)
{
    return wetPathLatencySamples (mode, sampleRate);
}

} // namespace comp1
