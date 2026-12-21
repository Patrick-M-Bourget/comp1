// The Detection EQ's handles on the Spectrum display (DetectionHandles): drag a band where you see it.

#include "EditorHost.h"
#include "Host.h"
#include "SpectrumDisplay.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

namespace parameters = comp1::parameters;
using Band = comp1::DetectionHandles::Band;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{

// The editor on the Spectrum tab, its Detection EQ's three bands on: the high-pass at 80 Hz, the low-pass at 12 kHz, the
// Free band a Bell at 1 kHz, 0 dB, Q 1.
struct HandlesHost : host::EditorHost
{
    HandlesHost()
    {
        edit (parameters::detectionHighPassOnId, 1.0f);
        edit (parameters::detectionHighPassFrequencyId, 80.0f);
        edit (parameters::detectionLowPassOnId, 1.0f);
        edit (parameters::detectionLowPassFrequencyId, 12000.0f);
        edit (parameters::detectionBandOnId, 1.0f);
        edit (parameters::detectionBandShapeId, 0.0f);
        edit (parameters::detectionBandFrequencyId, 1000.0f);
        edit (parameters::detectionBandGainId, 0.0f);
        edit (parameters::detectionBandQId, 1.0f);
        processor.setDisplayTab (comp1::DisplayTab::spectrum);
        REQUIRE (settleUntil ([this] { return handles().isShowing(); }));
        settle();
    }

    comp1::DetectionHandles& handles() { return expandedView().display().spectrumDisplay().detectionHandles(); }
    juce::Point<float> centreOf (Band band) { return handles().centreOf (band) - handles().handle (band).getPosition().toFloat(); }

    // A press on band's handle, a drag by offset (halfway, then all of it) and the release, through its own handlers,
    // with mods held.
    void dragHandle (Band band, juce::Point<float> offset, juce::ModifierKeys mods = {})
    {
        auto& handle = handles().handle (band);
        const auto from = centreOf (band);
        const auto held = mods.withFlags (juce::ModifierKeys::leftButtonModifier);
        handle.mouseDown (harness::mouseEvent (handle, from, held));
        handle.mouseDrag (harness::mouseEvent (handle, from + offset * 0.5f, held, from));
        handle.mouseDrag (harness::mouseEvent (handle, from + offset, held, from));
        handle.mouseUp (harness::mouseEvent (handle, from + offset, mods, from));
    }
};

} // namespace

TEST_CASE ("The Detection EQ's handles sit on the Spectrum display at their bands: the high-pass and low-pass on the 0 dB line at their Frequencies, the Free band at its Frequency and Gain")
{
    HandlesHost host;
    const auto shape = host.handles().geometry();
    CHECK (host.handles().getBounds() == host.handles().getParentComponent()->getLocalBounds());
    CHECK_THAT (host.handles().centreOf (Band::highPass).x, WithinAbs (shape.xOf (80.0), 0.01));
    CHECK_THAT (host.handles().centreOf (Band::lowPass).x, WithinAbs (shape.xOf (12000.0), 0.01));
    CHECK_THAT (host.handles().centreOf (Band::freeBand).x, WithinAbs (shape.xOf (1000.0), 0.01));
    for (const auto band : { Band::highPass, Band::lowPass, Band::freeBand })
        CHECK_THAT (host.handles().centreOf (band).y, WithinAbs (host.handles().getHeight() / 2.0f, 0.01));

    // The Free band's Gain runs over its whole range, +30 dB near the top and -30 dB near the bottom.
    CHECK (shape.rangeDb == 30);
    host.edit (parameters::detectionBandGainId, 30.0f);
    REQUIRE (host.settleUntil ([&] { return host.handles().centreOf (Band::freeBand).y < 20.0f; }));
    // A knob, the host or undo moves them, on the editor's tick.
    host.edit (parameters::detectionHighPassFrequencyId, 200.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (host.handles().centreOf (Band::highPass).x - shape.xOf (200.0)) < 0.01f; }));
}

TEST_CASE ("Dragging the Free band's handle sets its Frequency across and its Gain up and down, inside gestures, as one undo step")
{
    HandlesHost host;
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    const auto shape = host.handles().geometry();
    host::GestureRecorder recorder;
    host.processor.addListener (&recorder);
    const juce::Point<float> by { 40.0f, -30.0f };
    const auto to = host.handles().centreOf (Band::freeBand) + by;
    host.dragHandle (Band::freeBand, by);
    host.processor.removeListener (&recorder);

    CHECK_THAT (host.value (parameters::detectionBandFrequencyId), WithinRel (static_cast<float> (shape.frequencyAt (to.x)), 0.01f));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (shape.dbAt (to.y), 0.05));
    CHECK (host.value (parameters::detectionBandGainId) > 0.0f);
    CHECK_THAT (host.value (parameters::detectionBandQId), WithinRel (1.0f, 1.0e-4f));
    // Nothing else moved.
    CHECK_THAT (host.value (parameters::detectionHighPassFrequencyId), WithinRel (80.0f, 1.0e-4f));
    REQUIRE_FALSE (recorder.changes.empty());
    for (const auto& [index, inGesture] : recorder.changes)
        CHECK (inGesture);
    CHECK (history.undoSteps() == steps + 1);

    history.undo();
    CHECK_THAT (host.value (parameters::detectionBandFrequencyId), WithinRel (1000.0f, 1.0e-3f));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (0.0f, 1.0e-3));
}

TEST_CASE ("Dragging the high-pass's or low-pass's handle moves only its Frequency, across: an up and down drag sets nothing")
{
    HandlesHost host;
    const auto shape = host.handles().geometry();
    const auto band = GENERATE (Band::highPass, Band::lowPass);
    const auto& id = band == Band::highPass ? parameters::detectionHighPassFrequencyId : parameters::detectionLowPassFrequencyId;
    const float before = host.value (id);
    const auto to = host.handles().centreOf (band) + juce::Point<float> (-25.0f, 0.0f);

    host.dragHandle (band, { 0.0f, -40.0f });
    CHECK_THAT (host.value (id), WithinRel (before, 1.0e-4f));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (0.0f, 1.0e-4));

    host.dragHandle (band, { -25.0f, 0.0f });
    CHECK_THAT (host.value (id), WithinRel (static_cast<float> (shape.frequencyAt (to.x)), 0.01f));
    CHECK (host.handles().centreOf (band).y == host.handles().getHeight() / 2.0f);
}

TEST_CASE ("With Alt the Free band's handle sets its Q, up narrowing it, as does the mouse wheel over it, each move one undo step; Shift drags finely")
{
    HandlesHost host;
    auto& history = host.processor.session().editHistory();
    const auto qNow = [&] { return host.value (parameters::detectionBandQId); };

    host.dragHandle (Band::freeBand, { 0.0f, -30.0f }, juce::ModifierKeys::altModifier);
    const float raised = qNow();
    CHECK (raised > 1.0f);
    // The Alt-drag left Frequency and Gain alone.
    CHECK_THAT (host.value (parameters::detectionBandFrequencyId), WithinRel (1000.0f, 1.0e-4f));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (0.0f, 1.0e-4));

    // Shift: the same drag moves it less.
    host.dragHandle (Band::freeBand, { 0.0f, 30.0f }, juce::ModifierKeys (juce::ModifierKeys::altModifier | juce::ModifierKeys::shiftModifier));
    CHECK (qNow() < raised);
    CHECK (qNow() > 1.0f);

    const int steps = history.undoSteps();
    const float before = qNow();
    auto& handle = host.handles().handle (Band::freeBand);
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 0.25f;
    handle.mouseWheelMove (harness::mouseEvent (handle, host.centreOf (Band::freeBand)), wheel);
    CHECK (qNow() > before);
    CHECK (history.undoSteps() == steps + 1);
    wheel.deltaY = -0.25f;
    handle.mouseWheelMove (harness::mouseEvent (handle, host.centreOf (Band::freeBand)), wheel);
    CHECK_THAT (qNow(), WithinRel (before, 1.0e-3f));
}

TEST_CASE ("A dim Detection handle selects its band without changing the filter or opening an undo step")
{
    HandlesHost host;
    const auto band = GENERATE (Band::highPass, Band::freeBand, Band::lowPass);
    const auto& id = band == Band::highPass ? parameters::detectionHighPassOnId
                   : band == Band::freeBand ? parameters::detectionBandOnId : parameters::detectionLowPassOnId;
    auto& spectrum = host.expandedView().display().spectrumDisplay();
    spectrum.selectBand (band == Band::highPass ? Band::lowPass : Band::highPass);
    host.edit (id, 0.0f);
    host.settle();
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    host::GestureRecorder recorder;
    host.processor.addListener (&recorder);
    host.dragHandle (band, { 25.0f, -30.0f });
    host.dragHandle (band, { 0.0f, -30.0f }, juce::ModifierKeys::altModifier);
    auto& handle = host.handles().handle (band);
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 0.25f;
    handle.mouseWheelMove (harness::mouseEvent (handle, host.centreOf (band)), wheel);
    host.processor.removeListener (&recorder);
    CHECK (recorder.changes.empty());
    CHECK (history.undoSteps() == steps);
    auto& power = host.showing<staple::IconButton> (parameters::parameterOf (host.processor.parameterState(), id).getName (100));
    REQUIRE (power.isEnabled());
    CHECK_FALSE (power.getToggleState());
    host::EditorHost::click (power);
    const auto before = host.handles().centreOf (band);
    host.dragHandle (band, { 25.0f, -30.0f });
    CHECK (host.handles().centreOf (band).x > before.x);
}

TEST_CASE ("Only the handles take a press on the Spectrum display: beside one it passes through, and a hovered or dragged handle shows its band's readout")
{
    HandlesHost host;
    auto& spectrum = host.expandedView().display().spectrumDisplay();
    const auto centre = host.handles().centreOf (Band::freeBand);
    CHECK (spectrum.getComponentAt (centre.roundToInt()) == &host.handles().handle (Band::freeBand));
    CHECK (spectrum.getComponentAt ((centre + juce::Point<float> (0.0f, comp1::DetectionHandles::hitRadius + 4.0f)).roundToInt()) == nullptr);
    CHECK (spectrum.getComponentAt (juce::Point<int> (spectrum.getWidth() - 4, 4)) == nullptr);

    CHECK_FALSE (host.handles().readout().has_value());
    auto& handle = host.handles().handle (Band::freeBand);
    handle.mouseEnter (harness::mouseEvent (handle, host.centreOf (Band::freeBand)));
    auto card = host.handles().readout();
    REQUIRE (card.has_value());
    CHECK (card->title == "Detection Free Band");
    CHECK (card->value.contains ("kHz"));
    CHECK (card->value.contains ("dB"));
    // Alt over it: its Q.
    handle.mouseMove (harness::mouseEvent (handle, host.centreOf (Band::freeBand), juce::ModifierKeys::altModifier));
    card = host.handles().readout();
    REQUIRE (card.has_value());
    CHECK (card->value.startsWith ("Q "));
    handle.mouseExit (harness::mouseEvent (handle, host.centreOf (Band::freeBand)));
    CHECK_FALSE (host.handles().readout().has_value());

    // An off band remains inspectable.
    host.edit (parameters::detectionLowPassOnId, 0.0f);
    auto& lowPass = host.handles().handle (Band::lowPass);
    lowPass.mouseEnter (harness::mouseEvent (lowPass, host.centreOf (Band::lowPass)));
    card = host.handles().readout();
    REQUIRE (card.has_value());
    CHECK (card->title == "Detection Low-Pass");
    CHECK (card->value.endsWith ("(off)"));
    lowPass.mouseExit (harness::mouseEvent (lowPass, host.centreOf (Band::lowPass)));
}

TEST_CASE ("Expanded View snapshot: the Spectrum tab with the Detection EQ's handles, the Free band's readout showing", "[.screens]")
{
    HandlesHost host;
    host.edit (parameters::detectionBandGainId, 9.0f);
    host.edit (parameters::detectionBandFrequencyId, 2500.0f);
    host.edit (parameters::detectionLowPassOnId, 0.0f);
    host.settle();
    auto& handle = host.handles().handle (Band::freeBand);
    handle.mouseEnter (harness::mouseEvent (handle, host.centreOf (Band::freeBand)));
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "expanded-spectrum-detection-handles", {}, 1.0f);
    handle.mouseExit (harness::mouseEvent (handle, host.centreOf (Band::freeBand)));
}
