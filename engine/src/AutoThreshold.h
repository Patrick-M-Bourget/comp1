#pragma once

#include "comp1/TransferCurve.h"
#include <plugkit/RunGrid.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace comp1
{
// One reading per completed detector run. Unlike the one-shot learner, keep a
// rolling history and require sustained activity before moving the threshold.
// Storage and work are bounded independently of the host block size.
class AutoThreshold
{
public:
    void configure (const Settings& s, double rate, bool snap)
    {
        const bool on = s.autoThreshold && ! s.compFollow;
        const bool restart = snap || enabled != on;
        if (restart)
            threshold = s.thresholdDb;
        if (restart || source != s.detectionSource || eq != s.detectionEq || character != s.character
            || placement != s.stereoPlacement || paused != s.globalBypass)
        {
            count = cursor = samples = 0;
            peak = floor;
            source = s.detectionSource;
            eq = s.detectionEq;
            character = s.character;
            placement = s.stereoPlacement;
        }
        window = std::max (1, static_cast<int> (std::round (rate * 0.05)));
        paused = s.globalBypass;
        enabled = on;
    }

    bool active() const { return enabled; }
    double value() const { return threshold; }

    bool observe (double db, clean::Curve curve)
    {
        if (! enabled || paused || ! std::isfinite (db) || db <= floor)
            return false;
        peak = std::max (peak, db);
        samples += plugkit::runSamples;
        if (samples < window)
            return false;
        samples -= window;
        peaks[cursor] = peak;
        peak = floor;
        cursor = (cursor + 1) % peaks.size();
        count = std::min (count + 1, peaks.size());
        if (count < 20 || curve.inverseRatio >= 1 || curve.rangeDb <= 0)
            return false;

        // Upper quintile of 1–3 active seconds. A single peak cannot establish
        // a louder operating point. Only move on active windows.
        auto ordered = peaks;
        std::sort (ordered.begin(), ordered.begin() + static_cast<std::ptrdiff_t> (count));
        const double reference = ordered[(4 * count - 1) / 5];
        const auto target = clean::thresholdForReduction (reference, curve);
        if (! target)
            return false;
        // Open up more readily than we lower the threshold into a quiet
        // passage. The compressor's existing click-free glides follow this.
        threshold += std::clamp ((*target - threshold) * 0.12, -0.25, 0.5);
        return true;
    }

private:
    static constexpr double floor = -60.0;
    std::array<double, 60> peaks {};
    std::size_t count = 0, cursor = 0;
    int samples = 0, window = 1;
    double threshold = -18.0, peak = floor;
    bool enabled = false, paused = false;
    DetectionSource source {};
    DetectionEq eq {};
    Character character {};
    StereoPlacement placement {};
};
} // namespace comp1
