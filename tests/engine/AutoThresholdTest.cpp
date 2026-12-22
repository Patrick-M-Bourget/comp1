#include "Measure.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

using namespace comp1;

TEST_CASE ("Auto Threshold uses the live detector, holds during gaps and resets with preparation")
{
    Engine engine;
    Settings settings;
    settings.autoThreshold = true;
    settings.detectionSource = DetectionSource::External;
    engine.prepare (48000, 512, 1);
    engine.setSettings (settings);
    CHECK (std::isnan (engine.effectiveThresholdDb()));
    const auto play = [&] (int samples, double keyDb) {
        auto main = test::steadyLevel (1, samples, -6);
        const auto key = test::steadyLevel (1, samples, keyDb);
        test::processInBlocks (engine, main, { 512, 13 }, &key);
        return engine.effectiveThresholdDb();
    };
    CHECK (play (24000, -24) == settings.thresholdDb);
    CHECK (std::abs (play (5 * 48000, -24) + 28.0) < 0.05);
    const auto held = play (48000, -90);
    CHECK (std::abs (play (48000, -90) - held) < 0.01);
    CHECK (std::abs (play (2400, -3) - held) < 0.05);
    CHECK (std::abs (play (6 * 48000, -12) + 16.0) < 0.05);
    engine.prepare (48000, 512, 1);
    CHECK (std::isnan (engine.effectiveThresholdDb()));
    CHECK (play (512, -12) == settings.thresholdDb);
    settings.autoThreshold = false;
    engine.setSettings (settings);
    CHECK (std::isnan (play (512, -12)));
}

TEST_CASE ("Auto Threshold is block independent and reaches about three dB of reduction across input levels")
{
    const auto render = [] (double input, const std::vector<int>& cuts) {
        Engine engine;
        Settings settings;
        settings.autoThreshold = true;
        engine.prepare (44100, 1024, 1);
        engine.setSettings (settings);
        auto audio = test::steadyLevel (1, 8 * 44100, input);
        test::processInBlocks (engine, audio, cuts);
        CHECK (std::abs (engine.effectiveThresholdDb() - (input - 4.0)) < 0.05);
        CHECK (std::abs (20.0 * std::log10 (std::abs (audio[0].back())) - (input - 3.0)) < 0.1);
        return audio;
    };
    for (const double input : { -36.0, -12.0 })
    {
        const auto reference = render (input, { 1024 });
        CHECK (render (input, { 31, 512, 1, 193 }) == reference);
    }
}

TEST_CASE ("Auto Threshold keeps Colour and Auto Gain stable across repeated host parameter deliveries")
{
    const auto render = [] (bool resend) {
        Settings settings;
        settings.autoThreshold = true;
        settings.character = Character::VCA;
        settings.colour = 100;
        settings.autoGain = true;
        Engine engine;
        engine.prepare (48000, 513, 1);
        engine.setSettings (settings);
        auto audio = test::steadyLevel (1, 513 * 550, -22);
        for (int i = 0; i < 550; ++i)
        {
            if (resend) engine.setSettings (settings);
            auto* samples = audio[0].data() + 513 * i;
            engine.process ({ &samples, 1, 513 });
        }
        CHECK (engine.effectiveThresholdDb() < -20);
        return audio;
    };
    const auto reference = render (false);
    CHECK (render (true) == reference);
}

TEST_CASE ("Changing Ratio while Auto tracks leaves it active and retargets the same reduction")
{
    Engine engine;
    engine.prepare (48000, 512, 1);
    Settings settings { .autoThreshold = true };
    for (const auto ratio : { 4.0, 2.0, 8.0 })
    {
        settings.ratio = ratio;
        engine.setSettings (settings);
        auto audio = test::steadyLevel (1, 48000 * 5, -18);
        test::processInBlocks (engine, audio, { 512, 17 });
        CHECK (std::abs (engine.effectiveThresholdDb() - (-18.0 - 3.0 / (1.0 - 1.0 / ratio))) < 0.05);
    }
}

TEST_CASE ("Changing a hidden placement on mono leaves Auto Threshold tracking uninterrupted")
{
    Engine engine;
    Settings settings;
    settings.autoThreshold = true;
    engine.prepare (48000, 512, 1);
    for (int n = 0; n < 50; ++n)
    {
        settings.stereoPlacement = n % 2 == 0 ? StereoPlacement::DualMono : StereoPlacement::Side;
        engine.setSettings (settings);
        auto input = test::steadyLevel (1, 4800, -24);
        test::processInBlocks (engine, input, { 512 });
    }
    CHECK (std::abs (engine.effectiveThresholdDb() + 28.0) < 0.05);
}
