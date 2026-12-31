#pragma once

#include "comp1/learn/Capture.h"
#include <plugkit/LearnLevels.h>
#include <cmath>
#include <algorithm>

namespace comp1::learn
{
// One producer and one serialized editor reader. Stop the generation on
// overrun rather than dropping a window or allowing a stale recommendation.
class PostCapture
{
    unsigned width = windowSamples(48000); // producer only
    struct Frame { Token tag; double meanSquare; };
    std::array<Frame, 512> fifo {};
    std::atomic<unsigned> written { 0 }, consumed { 0 };
    std::atomic<float> peak { 0 };
    static_assert (std::atomic<unsigned>::is_always_lock_free && std::atomic<float>::is_always_lock_free);
    unsigned used = 0;
    double sum = 0, second = 0;
public:
    // Producer only. Never reset shared indices. Old entries carry their tag.
    void restart(int hz=48000) noexcept { width = windowSamples(hz); used = 0; sum = second = 0; peak.store (0); }

    bool push (Token tag, std::span<const float> block, const float* right = nullptr) noexcept
    {
        float high = peak.load();
        unsigned w = written.load (std::memory_order_relaxed);
        for (const float sample : block)
        {
            if (! std::isfinite (sample) || std::abs (sample) >= 1.0f) return false;
            high = std::max (high, std::abs (sample));
            sum += static_cast<double> (sample) * sample;
            if (right)
            {
                const float other = *right++;
                if (! std::isfinite (other) || std::abs (other) >= 1.0f) return false;
                high = std::max (high, std::abs (other));
                second += static_cast<double> (other) * other;
            }
            if (++used == width)
            {
                if (w - consumed.load (std::memory_order_acquire) >= fifo.size()) return false;
                fifo[w++ % fifo.size()] = { tag, std::max (sum, second) / width };
                used = 0;
                sum = second = 0;
            }
        }
        peak.store (high);
        written.store (w, std::memory_order_release);
        return true;
    }

    // Serialized owner only. Drop a previous generation's backlog before arm.
    void discard() noexcept { consumed.store (written.load()); }

    template<class Accept>
    float drain (Token tag, Accept accept)
    {
        const unsigned end = written.load (std::memory_order_acquire);
        unsigned r = consumed.load (std::memory_order_relaxed);
        while (r != end)
        {
            const auto frame = fifo[r++ % fifo.size()];
            if (frame.tag == tag) accept (std::sqrt (frame.meanSquare));
        }
        consumed.store (r, std::memory_order_release);
        return peak.load();
    }
};

// Message thread. The first complete 8 s matches the frozen continuation.
// Then slide by one frame and retain the highest P95 until a new capture.
// Never infer a percentile from partial observations. Peak needs no warmup.
struct ObservedRange
{
    static constexpr unsigned window = 400;
    std::array<double, window> frames {};
    unsigned next = 0, count = 0;
    double high = -150;
    double highestP95 = -150;

    void read (PostCapture& post, Token tag)
    {
        const auto db = [] (double x) { return 20 * std::log10 (std::max (3.162277660168379e-8, x)); };
        const auto peak = post.drain (tag, [&] (double rms)
        {
            frames[next] = db (rms);
            next = (next + 1) % window;
            count = std::min (count + 1, window);
            if (count == window)
                highestP95 = std::max (highestP95, plugkit::learn::quantile ({ frames.begin(), frames.end() }, .95));
        });
        high = std::max (high, db (peak));
    }

    bool outside (double capturedPeak, double anchor) const noexcept
    {
        return high > capturedPeak + 1 || (count == window && highestP95 > anchor + 1);
    }
};
}
