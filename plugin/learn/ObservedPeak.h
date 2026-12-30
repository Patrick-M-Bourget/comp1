#pragma once
#include <algorithm>
#include <limits>

namespace comp1::learn {
// Editor thread only. Reset on every finish, including rearm and cancel.
struct ObservedPeak {
    double high = -std::numeric_limits<double>::infinity();
    void include(double db) noexcept { high = std::max(high, db); }
    bool outside(double capturedDb) const noexcept { return high > capturedDb + 1.0; }
};
}
