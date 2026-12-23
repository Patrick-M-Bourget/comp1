#include "Host.h"
#include "Playing.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <set>
#include <stdexcept>
#include <vector>

using Catch::Matchers::WithinAbs;
namespace parameters = comp1::parameters;

namespace
{

// The Compact View shown, by the footer's switch.
void showCompactView (host::EditorHost& host)
{
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    REQUIRE (host.expandedView().compactView().isShowing());
}

// The Compact View's control titled title, showing.
template <typename Control>
Control& compact (host::EditorHost& host, const juce::String& title)
{
    auto& control = host.showing<Control> (title);
    REQUIRE (host.expandedView().compactView().isParentOf (&control));
    return control;
}

staple::Knob& compactKnob (host::EditorHost& host, const juce::String& title) { return compact<staple::Knob> (host, title); }


} // namespace

TEST_CASE ("Compact has one stable, accessible three-knob layout across every character")
{
    host::EditorHost host;
    host.edit (parameters::attackId, 36.0f);
    host.edit (parameters::colourId, 70.0f);
    showCompactView (host);
    auto& view = host.expandedView().compactView();
    auto& panel = view.panel();
    const auto centre = host.inEditor (panel.compControl().knob());
    const auto left = host.inEditor (panel.ratioControl().knob());
    const auto right = host.inEditor (panel.releaseControl().knob());
    REQUIRE (left.getRight() < centre.getX());
    REQUIRE (centre.getRight() < right.getX());
    CHECK (std::abs (centre.getCentreX() - host.editor->getWidth() / 2) <= 1);
    for (int i = 0; i < 4; ++i)
    {
        host.edit (parameters::characterId, static_cast<float> (i));
        host.settle();
        CHECK (host.inEditor (compactKnob (host, "Threshold")) == centre);
        CHECK (host.inEditor (compactKnob (host, "Ratio")) == left);
        CHECK (host.inEditor (compactKnob (host, "Release")) == right);
        for (const auto* name : { "Threshold", "Ratio", "Release" })
        {
            auto* handler = compactKnob (host, name).getAccessibilityHandler();
            REQUIRE (handler != nullptr);
            CHECK (handler->getTitle() == name);
            CHECK (handler->getValueInterface() != nullptr);
        }
        CHECK (host.findAll<staple::Knob> ([&] (auto& k) { return k.isShowing() && view.isParentOf (&k); }).size() == 3);
        CHECK_THAT (host.value (parameters::attackId), WithinAbs (36.0f, 0.001));
        CHECK_THAT (host.value (parameters::colourId), WithinAbs (70.0f, 0.001));
    }
    host::EditorHost::drag (compactKnob (host, "Ratio"), 15.0f);
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.settleUntil ([&] { return std::abs (host.knob ("Ratio").getValue() - host.value (parameters::ratioId)) < 0.001; }));
}

TEST_CASE ("Invalid Threshold entry leaves Auto and undo history intact in both views")
{
    host::EditorHost host;
    const bool small = GENERATE (false, true);
    CAPTURE (small);
    if (small) showCompactView (host);
    host.processor.setAutoThreshold (true);
    host.settle();
    auto& threshold = host.knob ("Threshold");
    const auto before = host.value (parameters::thresholdId);
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    for (const auto* text : { "-12 ms", "2 kHz", "invalid" })
        CHECK_FALSE (threshold.commitTypedText (text));
    CHECK (host.processor.autoThresholdOn());
    CHECK (host.value (parameters::thresholdId) == before);
    CHECK (history.undoSteps() == steps);
    REQUIRE (threshold.commitTypedText ("-21.5 dB"));
    CHECK_FALSE (host.processor.autoThresholdOn());
    CHECK_THAT (host.value (parameters::thresholdId), WithinAbs (-21.5f, 0.001));
}

TEST_CASE ("The Compact wheel edits Threshold directly without relinking Ratio")
{
    host::EditorHost host;
    host.edit (parameters::thresholdId, -32.4f);
    const auto before = host.value (parameters::ratioId);
    showCompactView (host);
    auto& comp = compactKnob (host, "Threshold");
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();

    const juce::String how = GENERATE (as<juce::String> {}, "press", "drag", "typed", "key", "screen reader");
    CAPTURE (how);
    host::GestureRecorder recorder;
    host.processor.addListener (&recorder);
    if (how == "press")
        host::EditorHost::drag (comp, 0.0f);
    else if (how == "drag")
        host::EditorHost::drag (comp, 20.0f);
    else if (how == "typed")
        REQUIRE (comp.commitTypedText ("-20 dB"));
    else if (how == "screen reader")
    {
        auto* handler = comp.getAccessibilityHandler();
        REQUIRE (handler != nullptr);
        REQUIRE (handler->getValueInterface() != nullptr);
        handler->getValueInterface()->setValueAsString ("-20 dB");
    }
    else
    {
        comp.grabKeyboardFocus();
        REQUIRE (comp.hasKeyboardFocus (false));
        CHECK (host.press (juce::KeyPress (juce::KeyPress::upKey)));
    }
    host.processor.removeListener (&recorder);

    CHECK (host.value (parameters::ratioId) == before);
    if (how == "press")
    {
        CHECK (history.undoSteps() == steps);
        CHECK (recorder.changes.empty());
        return;
    }
    if (how == "typed" || how == "screen reader")
        CHECK_THAT (host.value (parameters::thresholdId), WithinAbs (-20.0f, 0.001));
    else
        CHECK (host.value (parameters::thresholdId) > -32.4f);
    CHECK (history.undoSteps() == steps + 1);
    REQUIRE_FALSE (recorder.changes.empty());
    for (const auto& [index, inGesture] : recorder.changes)
    {
        CAPTURE (index);
        CHECK (inGesture);
    }

    history.undo();
    CHECK_THAT (host.value (parameters::thresholdId), WithinAbs (-32.4f, 1.0e-4));
}

TEST_CASE ("Compact output trim is one undo step and has no hidden limiter")
{
    host::Playing host;
    host.edit (parameters::ratioId, 1.0f);
    showCompactView (host);
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();

    const auto tone = host::steady (-12.0);
    double most = 0.0;
    int n = 0;
    const auto playBlocks = [&] (int blocks) {
        const int from = n;
        auto last = host.play (blocks, host::Playing::blockSize, [&tone, from] (int i) { return tone (from + i); }, host::EditorHost::silent, [&most] (const auto& buffer) {
            for (int ch = 0; ch < 2; ++ch)
                most = std::max (most, static_cast<double> (buffer.getMagnitude (ch, 0, buffer.getNumSamples())));
        });
        n += blocks * host::Playing::blockSize;
        return last;
    };
    playBlocks (20);
    CHECK_THAT (most, WithinAbs (std::pow (10.0, -12.0 / 20.0), 1.0e-3));

    host.openOutputPopover();
    host::EditorHost::drag (host.knob ("Output Gain"), 72.0f);
    CHECK (history.undoSteps() == steps + 1);
    REQUIRE (host.value (parameters::outputGainId) > 20.0f);
    const auto buffer = playBlocks (100);
    CHECK (buffer.getMagnitude (0, 0, buffer.getNumSamples()) > 1.0f);
}

TEST_CASE ("On a steady level above Threshold the Compact View's Gain Reduction meter reads the Transfer Curve's Gain Reduction, repainting only while it moves")
{
    host::Playing host;
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::ratioId, 4.0f);
    host.edit (parameters::kneeId, 0.0f);
    host.edit (parameters::releaseId, 5.0f);
    showCompactView (host);
    auto& meter = host.expandedView().gainReductionMeter();
    REQUIRE (meter.isShowing());
    CHECK (meter.getName() == "Gain Reduction");

    // Under Threshold: nothing to show, and nothing repainted.
    host.playFor (0.2, host::silence());
    auto& repaints = harness::countRepaintsOf (meter);
    host.playFor (0.3, host::sine (0.01));
    CHECK (meter.shownDb() == 0.0);
    CHECK (repaints.count == 0);

    // A steady -6 dB, 24 dB over Threshold, of which 4:1 takes off 18.
    host.playFor (0.5, host::steady (-6.0));
    CHECK (host.keepPlayingUntil (host::steady (-6.0), [&] { return std::abs (meter.shownDb() - 18.0) <= 0.5; }));
    CHECK (repaints.count > 0);
    meter.setCachedComponentImage (nullptr);

    auto* handler = meter.getAccessibilityHandler();
    REQUIRE (handler != nullptr);
    CHECK (handler->getRole() == juce::AccessibilityRole::progressBar);
    CHECK (handler->getTitle() == "Gain Reduction");
    CHECK (handler->getValueInterface()->isReadOnly());
    CHECK_FALSE (meter.getWantsKeyboardFocus());
}

TEST_CASE ("In the Compact View Cmd-Z undoes, Shift-Cmd-Z redoes and Cmd-B toggles Global Bypass, with a knob of its own focused")
{
    host::EditorHost host;
    showCompactView (host);
    const auto command = juce::ModifierKeys::commandModifier;
    auto& release = compactKnob (host, "Release");
    const float before = host.value (parameters::releaseId);
    host::EditorHost::drag (release, 20.0f);
    const float edited = host.value (parameters::releaseId);
    REQUIRE (edited > before);
    release.grabKeyboardFocus();
    REQUIRE (release.hasKeyboardFocus (false));

    CHECK (host.press (juce::KeyPress ('z', command, 0)));
    CHECK (host.value (parameters::releaseId) == before);
    CHECK (host.press (juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0)));
    CHECK (host.value (parameters::releaseId) == edited);
    CHECK (host.press (juce::KeyPress ('b', command, 0)));
    CHECK (host.value (parameters::globalBypassId) == 1.0f);
    CHECK (host.press (juce::KeyPress ('b', command, 0)));
    CHECK (host.value (parameters::globalBypassId) == 0.0f);
}
