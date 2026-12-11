#include "AutoRelease.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <utility>

using namespace comp1;
using Catch::Matchers::WithinRel;

// RunCharge reads its state after a run of samples heard: 0 after prepare and after an empty run, 1 - 1/e after
// one second of full asking, and the table's last entry (32) against the first std::pow (33) on a long run.

TEST_CASE ("RunCharge reads exactly 0 after prepare, and also after a startRun() with nothing heard")
{
    RunCharge charge;
    charge.prepare (48000.0, 1000.0, 2000.0);
    CHECK (charge.value() == 0.0);
    charge.startRun();
    CHECK (charge.value() == 0.0);
}

TEST_CASE ("RunCharge charges toward 1 in one second of asking and discharges toward 0 in two more")
{
    RunCharge charge;
    charge.prepare (48000.0, 1000.0, 2000.0);
    for (int run = 0; run < 3000; ++run)
    {
        for (int i = 0; i < 16; ++i)
            charge.hear (true);
        charge.startRun();
    }
    // 3000 runs of 16 samples = 48000 samples = 1 s at 48000 Hz: 1 - 1/e of the way toward 1.
    CHECK_THAT (charge.value(), WithinRel (1.0 - std::exp (-1.0), 1.0e-9));
    const double charged = charge.value();
    for (int run = 0; run < 6000; ++run)
    {
        for (int i = 0; i < 16; ++i)
            charge.hear (false);
        charge.startRun();
    }
    // 6000 runs more = 96000 samples = 2 s: the state is multiplied by 1/e of the way toward 0.
    CHECK_THAT (charge.value(), WithinRel (charged * std::exp (-1.0), 1.0e-9));
}

TEST_CASE ("RunCharge charges before it discharges within a run")
{
    RunCharge charge;
    charge.prepare (48000.0, 1000.0, 2000.0);
    for (int i = 0; i < 8; ++i)
        charge.hear (true);
    for (int i = 0; i < 8; ++i)
        charge.hear (false);
    charge.startRun();
    CHECK_THAT (charge.value(), WithinRel (0.00016663889139641907, 1.0e-12));
    // Only the counts matter, not the order: 8 false then 8 true reads the same.
    RunCharge reversed;
    reversed.prepare (48000.0, 1000.0, 2000.0);
    for (int i = 0; i < 8; ++i)
        reversed.hear (false);
    for (int i = 0; i < 8; ++i)
        reversed.hear (true);
    reversed.startRun();
    CHECK_THAT (reversed.value(), WithinRel (0.00016663889139641907, 1.0e-12));
}

TEST_CASE ("RunCharge reads the table's last entry at 32 samples and std::pow past it")
{
    // 32 is the table's last entry, 33 is the first std::pow, and 40 is past the table.
    for (const auto [n, expected] : { std::pair (32, 0.0006664444938189185),
                                      std::pair (33, 0.0006872637260242342),
                                      std::pair (40, 0.000832986207541575) })
    {
        RunCharge charge;
        charge.prepare (48000.0, 1000.0, 2000.0);
        for (int i = 0; i < n; ++i)
            charge.hear (true);
        charge.startRun();
        CHECK_THAT (charge.value(), WithinRel (expected, 1.0e-12));
    }
}

TEST_CASE ("RunCharge reset() also forgets what was heard")
{
    RunCharge charge;
    charge.prepare (48000.0, 1000.0, 2000.0);
    for (int i = 0; i < 10; ++i)
        charge.hear (true);
    charge.reset();
    charge.startRun();
    CHECK (charge.value() == 0.0);
}

// Auto Release's release pole, off and on, over the sustain RunCharge's own state.

TEST_CASE ("Auto Release pole is the Release pole while Auto Release is off")
{
    AutoRelease ar;
    ar.prepare (48000.0);
    ar.startRun (100.0, false);
    CHECK (ar.release (0.5) == 0.5);
}

TEST_CASE ("Auto Release pole is Release's on its own at a zero sustain")
{
    AutoRelease ar;
    ar.prepare (48000.0);
    ar.startRun (100.0, true);
    CHECK_THAT (ar.release (0.5), WithinRel (0.9997916883665486, 1.0e-12));
}

TEST_CASE ("Auto Release pole moves with the sustain state while Auto Release is off")
{
    AutoRelease ar;
    ar.prepare (48000.0);
    for (int run = 0; run < 3000; ++run)
    {
        for (int i = 0; i < 16; ++i)
            ar.hear (true);
        ar.startRun (100.0, false);
    }
    // The last run is heard with Auto Release off, so the sustain state follows the material; turning Auto Release on
    // with nothing heard since then reads the pole the 100 ms Release would take with a sustain of 1 - 1/e.
    ar.startRun (100.0, true);
    CHECK_THAT (ar.release (0.5), WithinRel (0.9999409584152011, 1.0e-9));
}

TEST_CASE ("Auto Release pole moves per run while Auto Release is off, not only on the last run")
{
    // Interleaved true and false runs: only if the sustain state moves on every run, the state after 3000 runs is
    // the per-run composition, not the state a single startRun would charge after all 3000 were heard.
    AutoRelease ar;
    ar.prepare (48000.0);
    for (int run = 0; run < 3000; ++run)
    {
        for (int i = 0; i < 8; ++i)
            ar.hear (true);
        for (int i = 0; i < 8; ++i)
            ar.hear (false);
        ar.startRun (100.0, false);
    }
    ar.startRun (100.0, true);
    CHECK_THAT (ar.release (0.5), WithinRel (0.9999134493385744, 1.0e-12));
}
