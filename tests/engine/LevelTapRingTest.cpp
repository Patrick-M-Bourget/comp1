#include "LevelTaps.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace comp1;

// The tests feed plain ints: the items of each phase are chosen so their values (0..C-3, 1000s, 2000s) cannot be
// confused with each other. Whole vectors are compared with one CHECK each.

TEST_CASE ("TapRing holds the smallest power of two of items covering 150 ms, and prepare keeps a ring that is big enough, items and all")
{
    TapRing<int, 16> ring;
    CHECK (ring.capacity() == 0);

    int dest[8];
    ring.push (5);
    CHECK (ring.pop (dest, 8) == 0);

    CHECK (TapRing<int, 16>::capacityFor (44100.0) == 512);
    CHECK (TapRing<int, 16>::capacityFor (48000.0) == 512);
    CHECK (TapRing<int, 16>::capacityFor (96000.0) == 1024);
    CHECK (TapRing<int, 16>::capacityFor (192000.0) == 2048);
    CHECK (TapRing<int, 16>::capacityFor (1.0) == 1);
    CHECK (TapRing<int, 1>::capacityFor (48000.0) == 8192);

    ring.prepare (48000.0);
    CHECK (ring.capacity() == 512);

    ring.push (1);
    ring.push (2);
    ring.push (3);

    ring.prepare (44100.0);
    CHECK (ring.capacity() == 512);

    auto kept = std::vector<int> (8);
    CHECK (ring.pop (kept.data(), 8) == 3);
    CHECK (std::vector<int> (kept.begin(), kept.begin() + 3) == std::vector<int> ({ 1, 2, 3 }));

    ring.push (4);
    ring.prepare (96000.0);
    CHECK (ring.capacity() == 1024);
    CHECK (ring.pop (dest, 8) == 0);

    ring.prepare (48000.0);
    CHECK (ring.capacity() == 1024);
}

TEST_CASE ("TapRing keeps the oldest items that fit when full, reads them in order across the wrap, and skip drops what it holds")
{
    TapRing<int, 16> ring;
    ring.prepare (48000.0);
    const int C = ring.capacity();

    for (int i = 0; i < C - 2; ++i)
        ring.push (i);

    const std::vector<int> overflow = { 1000, 1001, 1002, 1003, 1004 };
    ring.push (overflow.data(), 5);

    auto dest = std::vector<int> (static_cast<std::size_t> (C + 10));
    CHECK (ring.pop (dest.data(), C + 10) == C);

    auto expected = std::vector<int> (static_cast<std::size_t> (C));
    for (int i = 0; i < C - 2; ++i)
        expected[static_cast<std::size_t> (i)] = i;
    expected[static_cast<std::size_t> (C - 2)] = 1000;
    expected[static_cast<std::size_t> (C - 1)] = 1001;
    CHECK (std::vector<int> (dest.begin(), dest.begin() + C) == expected);

    ring.push (overflow.data(), -3);
    CHECK (ring.pop (dest.data(), C) == 0);

    ring.push (1);
    ring.push (2);
    ring.push (3);
    CHECK (ring.pop (dest.data(), -1) == 0);
    CHECK (ring.pop (dest.data(), C) == 3);
    CHECK (std::vector<int> (dest.begin(), dest.begin() + 3) == std::vector<int> ({ 1, 2, 3 }));

    auto wrapped = std::vector<int> (static_cast<std::size_t> (C));
    for (int i = 0; i < C; ++i)
        wrapped[static_cast<std::size_t> (i)] = 2000 + i;
    ring.push (wrapped.data(), C);

    CHECK (ring.pop (dest.data(), C + 10) == C);
    CHECK (std::vector<int> (dest.begin(), dest.begin() + C) == wrapped);

    ring.push (1);
    ring.push (2);
    ring.push (3);
    ring.skip ();
    CHECK (ring.pop (dest.data(), C) == 0);

    ring.push (7);
    CHECK (ring.pop (dest.data(), C) == 1);
    CHECK (dest[0] == 7);
}
