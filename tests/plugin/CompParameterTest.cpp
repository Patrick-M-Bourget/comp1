// Comp and Comp Follow through the Plugin Shell (ADR 0004): the host parameters, the entry points the editor turns Comp
// Follow on and off through, and how sessions, Presets, A/B and undo keep them.

#include "Host.h"
#include "Measure.h"
#include "ParametersOnly.h"
#include "SessionHost.h"
#include "comp1/Style.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <utility>
#include <vector>

using comp1::Style;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using plugkit::ui::CompareSide;

namespace
{

float styleValue (Style style) { return static_cast<float> (style); }

// What a host's set of plain leaves in the parameter: its value after the trip through the normalised range.
float asStored (juce::AudioProcessor& processor, const juce::String& id, double plain)
{
    auto& p = host::parameter (processor, id);
    return p.convertFrom0to1 (p.convertTo0to1 (static_cast<float> (plain)));
}

// Every host parameter's plain value.
std::map<juce::String, float> values (juce::AudioProcessor& processor)
{
    std::map<juce::String, float> all;
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            all[ranged->getParameterID()] = ranged->convertFrom0to1 (ranged->getValue());
    return all;
}

// Opto chosen (Comp Follow on, Comp 50%), then Comp moved to 80%, the stored Threshold and Ratio moved well off the
// Comp Curve by Host Automation, which the Engine ignores while following, and Auto Gain turned off.
void followingOffTheCurve (const host::SessionHost& host)
{
    REQUIRE (host.processor->chooseStyle (Style::Opto));
    host.edit ("comp", 80.0f);
    host::set (*host.processor, "threshold", -6.0f);
    host::set (*host.processor, "ratio", 1.5f);
    host::set (*host.processor, "auto_gain", 0.0f);
}

// Seeded noise through processor, mono at 48 kHz, in blocks of 512: before() before each block, given its index.
std::vector<float> play (comp1::PluginProcessor& processor, int blocks, const std::function<void (int)>& before = [] (int) {})
{
    REQUIRE (processor.setBusesLayout (host::layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::disabled())));
    constexpr int blockSize = 512;
    processor.prepareToPlay (48000.0, blockSize);
    const auto noise = comp1::test::noise (1, blocks * blockSize, 5);
    std::vector<float> output;
    juce::AudioBuffer<float> buffer (1, blockSize);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        before (b);
        buffer.copyFrom (0, 0, noise[0].data() + b * blockSize, blockSize);
        processor.processBlock (buffer, midi);
        output.insert (output.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
    }
    return output;
}

// Takes the parameter id out of a saved state, wherever it is held: the settings, and each A/B side's.
void removeParameter (juce::XmlElement& xml, const juce::String& id)
{
    while (auto* element = xml.getChildByAttribute ("id", id))
        xml.removeChildElement (element, true);
    for (auto* child : xml.getChildIterator())
        removeParameter (*child, id);
}

// The largest difference between two outputs, sample for sample.
double mostApart (const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE (a.size() == b.size());
    double most = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        most = std::max (most, std::abs (static_cast<double> (a[i]) - b[i]));
    return most;
}

} // namespace

TEST_CASE ("Comp and Comp Follow are automatable host parameters, first among the compressor's, before Threshold")
{
    juce::ScopedJuceInitialiser_GUI juce;
    comp1::PluginProcessor processor;
    auto& comp = host::parameter (processor, "comp");
    auto& compFollow = host::parameter (processor, "comp_follow");
    CHECK (comp.getParameterIndex() == host::parameter (processor, "gate_position").getParameterIndex() + 1);
    CHECK (compFollow.getParameterIndex() == comp.getParameterIndex() + 1);
    CHECK (host::parameter (processor, "threshold").getParameterIndex() == comp.getParameterIndex() + 2);

    CHECK (comp.getName (100) == "Comp");
    CHECK (comp.getLabel() == "%");
    CHECK (comp.getNormalisableRange().start == 0.0f);
    CHECK (comp.getNormalisableRange().end == 100.0f);
    // Linear: half way is 50%, Clean's default Comp, which is the default.
    CHECK (comp.convertFrom0to1 (0.5f) == 50.0f);
    CHECK (comp.convertFrom0to1 (comp.getDefaultValue()) == 50.0f);
    CHECK (comp.isAutomatable());
    CHECK (comp.getText (comp.convertTo0to1 (37.5f), 100) == "37.5");

    CHECK (compFollow.getName (100) == "Comp Follow");
    CHECK (compFollow.getNumSteps() == 2);
    CHECK (compFollow.getDefaultValue() == 0.0f);
    CHECK (compFollow.isAutomatable());
}

TEST_CASE ("The Settings read hold Comp, Comp Follow and the Style's Comp Curve")
{
    juce::ScopedJuceInitialiser_GUI juce;
    host::ParametersOnly processor;
    const comp1::parameters::SettingsReader reader (processor.parameters);
    CHECK (reader.read().comp == 50.0);
    CHECK_FALSE (reader.read().compFollow);
    CHECK (reader.read().compCurve == comp1::compCurveOf (Style::Clean));
    host::set (processor, "comp", 72.5f);
    host::set (processor, "comp_follow", 1.0f);
    for (int s = 0; s < comp1::styleCount; ++s)
    {
        const auto style = static_cast<Style> (s);
        CAPTURE (s);
        host::set (processor, "style", styleValue (style));
        const auto settings = reader.read();
        CHECK (settings.comp == 72.5);
        CHECK (settings.compFollow);
        CHECK (settings.compCurve == comp1::compCurveOf (style));
    }
}

TEST_CASE ("The followed Threshold and Ratio are the Style's Comp Curve at the current Comp")
{
    host::SessionHost host;
    host.edit ("style", styleValue (Style::FET));
    host.edit ("comp", 100.0f);
    CHECK (host.processor->followedThresholdDb() == -28.0);
    CHECK_THAT (host.processor->followedRatio(), WithinRel (20.0, 1.0e-12));
    host.edit ("comp", 50.0f);
    CHECK (host.processor->followedThresholdDb() == -18.0);
    CHECK (host.processor->followedRatio() == 4.0);
}

TEST_CASE ("Stopping following writes Comp Follow off and the Comp Curve's Threshold and Ratio, leaving Auto Gain as it is, as one undo step inside gestures, and the output doesn't change")
{
    const float autoGain = GENERATE (0.0f, 1.0f);
    CAPTURE (autoGain);
    host::SessionHost host;
    followingOffTheCurve (host);
    host::set (*host.processor, "auto_gain", autoGain);
    const auto before = values (*host.processor);
    const int steps = host.history.undoSteps();
    // Opto's Comp Curve at 80%: -32.4 dB, 4.29:1 (python3 tools/dyn-lab/dynlab.py compcurve --style opto).
    const double threshold = host.processor->followedThresholdDb(), ratio = host.processor->followedRatio();
    CHECK_THAT (threshold, WithinAbs (-32.4, 1.0e-9));
    CHECK_THAT (ratio, WithinAbs (4.29, 0.005));

    host::GestureRecorder recorder;
    host.processor->addListener (&recorder);
    REQUIRE (host.processor->stopFollowingComp());
    host.processor->removeListener (&recorder);

    const auto after = values (*host.processor);
    for (const auto& [id, value] : after)
    {
        CAPTURE (id);
        if (id == "comp_follow")
            CHECK (value == 0.0f);
        else if (id == "threshold")
            CHECK (value == asStored (*host.processor, id, threshold));
        else if (id == "ratio")
            CHECK (value == asStored (*host.processor, id, ratio));
        else
            CHECK (value == before.at (id)); // Auto Gain among them
    }
    CHECK (host.history.undoSteps() == steps + 1);
    REQUIRE (recorder.changes.size() == 3);
    for (const auto& [index, inGesture] : recorder.changes)
    {
        CAPTURE (index);
        CHECK (inGesture);
    }

    host.history.undo();
    CHECK (values (*host.processor) == before);
    host.history.redo();
    CHECK (values (*host.processor) == after);
}

TEST_CASE ("After stopping following, the output is what following would have played, within the float rounding of the written parameters")
{
    // Following throughout, against stopping following 0.3 s in.
    const auto playStopping = [] (bool stop) {
        host::SessionHost host;
        followingOffTheCurve (host);
        return play (*host.processor, 94, [&host, stop] (int block) {
            if (stop && block == 28)
                REQUIRE (host.processor->stopFollowingComp());
        });
    };
    const auto following = playStopping (false);
    const auto stopped = playStopping (true);
    // The noise peaks at -6 dBFS; the stored Threshold and Ratio, as floats, move the Gain Reduction by far less than
    // 0.001 dB.
    CHECK (mostApart (following, stopped) < 1.0e-4);
    // Without stopFollowingComp()'s writes, switching Comp Follow off plays the stored settings: far from it.
    const auto switchedOff = [] {
        host::SessionHost host;
        followingOffTheCurve (host);
        return play (*host.processor, 94, [&host] (int block) {
            if (block == 28)
                host::set (*host.processor, "comp_follow", 0.0f);
        });
    }();
    CHECK (mostApart (following, switchedOff) > 0.01);
}

TEST_CASE ("Following writes Comp at the position nearest the stored Threshold, clamped to the Comp Curve, and Comp Follow on, as one undo step inside gestures")
{
    // Clean's Comp Curve: 0 dB at 0%, -18 dB at 50%, -36 dB at 100%.
    const auto [threshold, comp] = GENERATE (table<float, float> ({ { -9.0f, 25.0f }, { -27.0f, 75.0f }, { -50.0f, 100.0f }, { 0.0f, 0.0f } }));
    CAPTURE (threshold);
    host::SessionHost host;
    host.edit ("threshold", threshold);
    host.edit ("ratio", 2.0f);
    const auto before = values (*host.processor);
    const int steps = host.history.undoSteps();

    host::GestureRecorder recorder;
    host.processor->addListener (&recorder);
    REQUIRE (host.processor->followComp());
    host.processor->removeListener (&recorder);

    const auto after = values (*host.processor);
    for (const auto& [id, value] : after)
    {
        CAPTURE (id);
        if (id == "comp")
            CHECK_THAT (value, WithinAbs (comp, 1.0e-4));
        else if (id == "comp_follow")
            CHECK (value == 1.0f);
        else
            CHECK (value == before.at (id)); // the stored Threshold and Ratio stay, for stopping following to replace
    }
    CHECK (host.history.undoSteps() == steps + 1);
    REQUIRE_FALSE (recorder.changes.empty());
    for (const auto& [index, inGesture] : recorder.changes)
        CHECK (inGesture);

    host.history.undo();
    CHECK (values (*host.processor) == before);
    host.history.redo();
    CHECK (values (*host.processor) == after);
}

TEST_CASE ("Each Comp Follow entry point changes nothing and returns false where it doesn't apply")
{
    host::SessionHost host;
    host.edit ("threshold", -30.0f);
    auto before = values (*host.processor);
    int steps = host.history.undoSteps();
    CHECK_FALSE (host.processor->stopFollowingComp());
    CHECK (values (*host.processor) == before);
    CHECK (host.history.undoSteps() == steps);

    REQUIRE (host.processor->followComp());
    before = values (*host.processor);
    steps = host.history.undoSteps();
    CHECK_FALSE (host.processor->followComp());
    CHECK (values (*host.processor) == before);
    CHECK (host.history.undoSteps() == steps);
}

TEST_CASE ("Inside the editor's own transaction, stopping following and the Threshold drag that follows are one undo step")
{
    host::SessionHost host;
    REQUIRE (host.processor->chooseStyle (Style::VCA));
    const auto before = values (*host.processor);
    const int steps = host.history.undoSteps();
    host.history.beginTransaction();
    REQUIRE (host.processor->stopFollowingComp());
    host.edit ("threshold", -25.0f);
    host.edit ("threshold", -30.0f);
    host.history.endTransaction();
    CHECK (host.value ("comp_follow") == 0.0f);
    CHECK (host.value ("threshold") == -30.0f);
    CHECK (host.history.undoSteps() == steps + 1);
    host.history.undo();
    CHECK (values (*host.processor) == before);
}

TEST_CASE ("Inside the editor's own transaction, following and the Comp drag that follows are one undo step")
{
    host::SessionHost host;
    host.edit ("threshold", -30.0f);
    const auto before = values (*host.processor);
    const int steps = host.history.undoSteps();
    host.history.beginTransaction();
    REQUIRE (host.processor->followComp());
    host.edit ("comp", 60.0f);
    host.edit ("comp", 70.0f);
    host.history.endTransaction();
    CHECK (host.value ("comp_follow") == 1.0f);
    CHECK (host.value ("comp") == 70.0f);
    CHECK (host.history.undoSteps() == steps + 1);
    host.history.undo();
    CHECK (values (*host.processor) == before);
}

TEST_CASE ("Host Automation of Comp Follow, on and off mid-glide with Comp moving, plays the same twice")
{
    const auto automated = [] {
        host::SessionHost host;
        REQUIRE (host.processor->chooseStyle (Style::FET));
        host::set (*host.processor, "comp_follow", 0.0f);
        host::set (*host.processor, "threshold", -40.0f);
        return play (*host.processor, 64, [&host] (int block) {
            host::set (*host.processor, "comp_follow", (block / 12) % 2 == 1 ? 1.0f : 0.0f);
            host::set (*host.processor, "comp", static_cast<float> (40 + block % 50));
        });
    };
    const auto first = automated();
    CHECK (automated() == first);
}

TEST_CASE ("While following, Host Automation of Threshold and Ratio has no effect, and of Auto Gain has")
{
    // FET chosen, following from the start, Comp moving; from block 20 on, a glide's worth after any start, the stored
    // settings move every block too.
    const auto automated = [] (bool moveStored, bool moveAutoGain) {
        host::SessionHost host;
        REQUIRE (host.processor->chooseStyle (Style::FET));
        return play (*host.processor, 64, [&host, moveStored, moveAutoGain] (int block) {
            host::set (*host.processor, "comp", static_cast<float> (30 + block));
            if (moveStored && block >= 20)
            {
                host::set (*host.processor, "threshold", static_cast<float> (-(block % 60)));
                host::set (*host.processor, "ratio", 1.0f + static_cast<float> (block % 7));
            }
            if (moveAutoGain && block >= 20)
                host::set (*host.processor, "auto_gain", static_cast<float> (block % 2));
        });
    };
    const auto following = automated (false, false);
    CHECK (automated (true, false) == following);
    CHECK (automated (false, true) != following);
}

TEST_CASE ("Comp and Comp Follow round-trip through sessions, Presets and A/B, and save, load and save again gives the same bytes")
{
    host::SessionHost maker;
    REQUIRE (maker.processor->chooseStyle (Style::Opto));
    maker.edit ("comp", 63.5f);
    const auto first = host::saved (*maker.processor);

    host::SessionHost restored;
    host::restore (*restored.processor, first);
    CHECK (restored.value ("comp") == 63.5f);
    CHECK (restored.value ("comp_follow") == 1.0f);
    CHECK (host::saved (*restored.processor) == first);

    host::SessionHost loaded;
    REQUIRE (loaded.session.loadPreset (maker.session.presetState(), "Following"));
    CHECK (loaded.value ("comp") == 63.5f);
    CHECK (loaded.value ("comp_follow") == 1.0f);

    // B stops following at another Comp; A keeps following.
    maker.session.selectCompareSide (CompareSide::B);
    maker.edit ("comp", 20.0f);
    REQUIRE (maker.processor->stopFollowingComp());
    maker.session.selectCompareSide (CompareSide::A);
    CHECK (maker.value ("comp") == 63.5f);
    CHECK (maker.value ("comp_follow") == 1.0f);
    maker.session.selectCompareSide (CompareSide::B);
    CHECK (maker.value ("comp") == 20.0f);
    CHECK (maker.value ("comp_follow") == 0.0f);
}

TEST_CASE ("A session or Preset without Comp and Comp Follow restores Comp Follow off and Comp at its default, and plays as saved")
{
    const int version = GENERATE (1, 2);
    CAPTURE (version);
    host::SessionHost maker;
    host::set (*maker.processor, "threshold", -40.0f);
    host::set (*maker.processor, "ratio", 8.0f);
    const auto played = play (*maker.processor, 16);
    // Following Comp somewhere else, removed below, as a state from before them lacks both.
    maker.edit ("comp", 90.0f);
    maker.edit ("comp_follow", 1.0f);
    auto xml = host::savedXml (*maker.processor);
    REQUIRE (xml != nullptr);
    for (const auto* id : { "comp", "comp_follow" })
        removeParameter (*xml, id);
    if (version == 1)
    {
        xml->deleteAllChildElementsWithTagName (plugkit::ui::ABCompare::stateType.toString());
        for (const auto* property : { "editorWidth", "editorHeight", "uiScalePercent" })
            xml->removeAttribute (property);
    }
    xml->setAttribute ("version", version);

    host::SessionHost host;
    host::restore (*host.processor, *xml);
    CHECK (host.value ("comp_follow") == 0.0f);
    CHECK (host.value ("comp") == 50.0f);
    CHECK (host.value ("threshold") == -40.0f);
    CHECK (play (*host.processor, 16) == played);

    auto preset = maker.session.presetState().createCopy();
    for (const auto* id : { "comp", "comp_follow" })
        preset.removeChild (preset.getChildWithProperty ("id", id), nullptr);
    host::SessionHost loaded;
    REQUIRE (loaded.session.loadPreset (preset, "Before Comp"));
    CHECK (loaded.value ("comp_follow") == 0.0f);
    CHECK (loaded.value ("comp") == 50.0f);
    CHECK (loaded.value ("threshold") == -40.0f);
}

TEST_CASE ("Learn calibrates the playing curve and leaves Follow in one reversible edit")
{
    host::SessionHost host;
    followingOffTheCurve (host);
    const auto before = values (*host.processor);
    const auto ratio = host.processor->followedRatio();
    const int steps = host.history.undoSteps();
    REQUIRE (host.processor->learnThreshold (-21.0));
    const auto after = values (*host.processor);
    CHECK (after.at ("comp_follow") == 0.0f);
    CHECK (after.at ("ratio") == asStored (*host.processor, "ratio", ratio));
    for (const auto& [id, value] : after)
        if (id != "threshold" && id != "ratio" && id != "comp_follow")
            CHECK (value == before.at (id));
    CHECK_THAT (comp1::clean::gainReduction (-21.0, host.processor->playedCurve()), WithinAbs (3.0, 0.001));
    CHECK (host.history.undoSteps() == steps + 1);
    host.history.undo();
    CHECK (values (*host.processor) == before);
    host.history.redo();
    CHECK (values (*host.processor) == after);
}

TEST_CASE ("Learn accounts for recording level and Knee with manual Ratio unchanged")
{
    const double level = GENERATE (-36.0, -18.0, -9.0);
    const float knee = GENERATE (0.0f, 24.0f);
    host::SessionHost host;
    host::set (*host.processor, "knee", knee);
    auto expected = values (*host.processor);
    REQUIRE (host.processor->learnThreshold (level));
    const auto curve = host.processor->playedCurve();
    CHECK_THAT (comp1::clean::gainReduction (level, curve), WithinAbs (3.0, 0.001));
    expected.at ("threshold") = static_cast<float> (curve.thresholdDb);
    CHECK (values (*host.processor) == expected);
}

TEST_CASE ("Learn respects Range and threshold limits")
{
    host::SessionHost host;
    host::set (*host.processor, "knee", 0.0f);
    host::set (*host.processor, "range", 1.5f);
    REQUIRE (host.processor->learnThreshold (-20.0));
    CHECK_THAT (host.processor->playedCurve().thresholdDb, WithinAbs (-22.0, 0.001));
    REQUIRE (host.processor->learnThreshold (-59.0));
    CHECK_THAT (host.processor->playedCurve().thresholdDb, WithinAbs (-60.0, 0.001));
    REQUIRE (host.processor->learnThreshold (6.0));
    CHECK_THAT (host.processor->playedCurve().thresholdDb, WithinAbs (0.0, 0.001));
}

TEST_CASE ("Learn rejects ineffective measurements without editing")
{
    host::SessionHost host;
    double level = -18.0;
    SECTION ("bypass") { host::set (*host.processor, "global_bypass", 1); }
    SECTION ("unity") { host::set (*host.processor, "ratio", 1); }
    SECTION ("no Range") { host::set (*host.processor, "range", 0); }
    SECTION ("below threshold span") { level = -75.0; }
    SECTION ("non-finite") { level = comp1::parameterRanges::inf; }
    const auto before = values (*host.processor);
    const int steps = host.history.undoSteps();
    CHECK_FALSE (host.processor->learnThreshold (level));
    CHECK (values (*host.processor) == before);
    CHECK (host.history.undoSteps() == steps);
}

TEST_CASE ("Auto Threshold is an opt-in host setting and survives A/B, session and preset recall")
{
    host::SessionHost maker;
    auto& parameter = host::parameter (*maker.processor, "auto_threshold");
    CHECK (parameter.isAutomatable());
    CHECK (parameter.getName (100) == "Auto Threshold");
    CHECK (parameter.getDefaultValue() == 0.0f);
    CHECK (parameter.getParameterIndex() == host::parameter (*maker.processor, "global_bypass").getParameterIndex() + 1);
    maker.processor->setAutoThreshold (true);
    CHECK (maker.processor->heldSettings().autoThreshold);
    CHECK (maker.processor->effectiveThresholdDb() == maker.value ("threshold"));

    host::SessionHost restored;
    host::restore (*restored.processor, host::saved (*maker.processor));
    REQUIRE (restored.processor->autoThresholdOn());
    auto legacy = host::savedXml (*maker.processor);
    REQUIRE (legacy != nullptr);
    removeParameter (*legacy, "auto_threshold");
    host::restore (*restored.processor, *legacy);
    CHECK_FALSE (restored.processor->autoThresholdOn());
    auto preset = maker.session.presetState().createCopy();
    REQUIRE (restored.session.loadPreset (preset, "Adaptive"));
    REQUIRE (restored.processor->autoThresholdOn());
    preset.removeChild (preset.getChildWithProperty ("id", "auto_threshold"), nullptr);
    REQUIRE (restored.session.loadPreset (preset, "Legacy"));
    CHECK_FALSE (restored.processor->autoThresholdOn());

    maker.session.selectCompareSide (CompareSide::B);
    maker.processor->setAutoThreshold (false);
    maker.session.selectCompareSide (CompareSide::A);
    CHECK (maker.processor->autoThresholdOn());
    maker.session.selectCompareSide (CompareSide::B);
    CHECK_FALSE (maker.processor->autoThresholdOn());
}

TEST_CASE ("Auto Threshold takes the Follow curve in one edit and gives way to deliberate choices")
{
    const int transition = GENERATE (0, 1, 2, 3);
    host::SessionHost host;
    followingOffTheCurve (host);
    const auto curve = host.processor->playedCurve();
    const auto initial = values (*host.processor);
    const int steps = host.history.undoSteps();
    host.processor->setAutoThreshold (true);
    REQUIRE (host.processor->autoThresholdOn());
    CHECK (host.value ("comp_follow") == 0.0f);
    CHECK_THAT (host.value ("threshold"), WithinAbs (curve.thresholdDb, 0.001));
    CHECK_THAT (host.value ("ratio"), WithinAbs (1.0 / curve.inverseRatio, 0.001));
    CHECK (host.history.undoSteps() == steps + 1);
    const auto adaptive = values (*host.processor);
    host.history.undo();
    CHECK (values (*host.processor) == initial);
    host.history.redo();
    CHECK (values (*host.processor) == adaptive);

    switch (transition)
    {
        case 0: REQUIRE (host.processor->followComp()); break;
        case 1: REQUIRE (host.processor->learnThreshold (-24.0)); break;
        case 2: REQUIRE (host.processor->stopFollowingComp()); break;
        case 3: REQUIRE (host.processor->chooseStyle (Style::Vocal)); break;
    }
    CHECK (host.value ("auto_threshold") == 0.0f);
    CHECK (host.history.undoSteps() == steps + 2);
    host.history.undo();
    CHECK (values (*host.processor) == adaptive);
}

TEST_CASE ("Auto Threshold never writes from playback, freezes the displayed level on exit and defers to Follow")
{
    host::SessionHost host;
    host.edit ("threshold", -44.0f);
    host.processor->setAutoThreshold (true);
    const auto before = values (*host.processor);
    const int steps = host.history.undoSteps();
    play (*host.processor, 640);
    const auto live = host.processor->effectiveThresholdDb();
    CHECK (live > -43.0);
    CHECK (host.processor->playedCurve().thresholdDb == live);
    CHECK (values (*host.processor) == before);
    CHECK (host.history.undoSteps() == steps);
    host.processor->setAutoThreshold (false);
    CHECK_THAT (host.value ("threshold"), WithinAbs (live, 0.001));
    CHECK (host.history.undoSteps() == steps + 1);
    host.history.undo();
    CHECK (values (*host.processor) == before);
    host.edit ("comp_follow", 1.0f);
    CHECK_FALSE (host.processor->autoThresholdOn());
    CHECK (host.processor->effectiveThresholdDb() == host.processor->followedThresholdDb());
}
