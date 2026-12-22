#include "LevelTaps.h"

#include <plugkit/Units.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace comp1;

// The tests feed RunLevels samples, Detection Levels and gains by hand. MeanTap is plugkit's, tested there
// (tests/TapRingTest.cpp).

TEST_CASE ("RunLevels' record holds the run's peaks, loudest Detection Level and most Gain Reductions, exactly none at unity, and take() starts afresh")
{
    RunLevels levels;

    const LevelRecord fresh = levels.take();
    CHECK (fresh.inputDb == plugkit::levelFloorDb);
    CHECK (fresh.outputDb == plugkit::levelFloorDb);
    CHECK (fresh.detectionLevelDb == plugkit::levelFloorDb);
    CHECK (fresh.gainReductionDb == 0.0);

    const float inputSamples[] = { 0.25f, -0.5f };
    const float otherSamples[] = { 0.1f };
    const float outputSamples[] = { -1.0f };
    levels.noteInput (inputSamples, 2);
    levels.noteInput (otherSamples, 1);
    levels.noteOutput (outputSamples, 1);
    levels.noteDetection (-20.0, 3.0);
    levels.noteDetection (-10.0, 1.0);

    const LevelRecord record = levels.take();
    CHECK (record.inputDb == plugkit::gainToDecibels (0.5));
    CHECK (record.outputDb == 0.0);
    CHECK (record.detectionLevelDb == -10.0);
    CHECK (record.gainReductionDb == 3.0);

    const LevelRecord second = levels.take();
    CHECK (second.inputDb == fresh.inputDb);
    CHECK (second.outputDb == fresh.outputDb);
    CHECK (second.detectionLevelDb == fresh.detectionLevelDb);
    CHECK (second.gainReductionDb == fresh.gainReductionDb);
}
