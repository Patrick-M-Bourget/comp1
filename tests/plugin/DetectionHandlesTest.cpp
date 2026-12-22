// The shared EQ display edits the three fixed compressor detector filters.

#include "EditorHost.h"
#include "Host.h"
#include "SpectrumDisplay.h"
#include "plugkit/ui/eq/EqDisplay.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

namespace parameters = comp1::parameters;
enum class Band { highPass = 1, freeBand, lowPass };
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

    plugkit::ui::eq::EqDisplay& handles() { return expandedView().display().spectrumDisplay().detectorDisplay(); }

    plugkit::ui::display::DisplayGeometry geometry()
    {
        return { .width = handles().getWidth(), .height = handles().getHeight(), .rangeDb = 30 };
    }

    juce::Component& node (Band band)
    {
        return showing<juce::Component> ("Band " + juce::String (static_cast<int> (band)));
    }

    juce::Point<float> centreOf (Band band) { return node (band).getBounds().toFloat().getCentre(); }

    plugkit::ui::eq::HoverCard& hover (Band band)
    {
        auto& display = handles();
        display.mouseMove (harness::mouseEvent (display, centreOf (band)));
        plugkit::ui::eq::HoverCard* card = nullptr;
        REQUIRE (settleUntil ([&] {
            card = harness::findChild<plugkit::ui::eq::HoverCard> (*editor);
            return card && card->isShowing() && card->shownSlot() == static_cast<int> (band);
        }));
        return *card;
    }

    // A press on band's handle, a drag by offset (halfway, then all of it) and the release, through its own handlers,
    // with mods held.
    void dragHandle (Band band, juce::Point<float> offset, juce::ModifierKeys mods = {})
    {
        auto& handle = handles();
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
    const auto shape = host.geometry();
    REQUIRE (host.handles().getWidth() > 0);
    CHECK_THAT (host.centreOf (Band::highPass).x, WithinAbs (shape.xOf (80.0), 0.6));
    CHECK_THAT (host.centreOf (Band::lowPass).x, WithinAbs (shape.xOf (12000.0), 0.6));
    CHECK_THAT (host.centreOf (Band::freeBand).x, WithinAbs (shape.xOf (1000.0), 0.6));
    for (const auto band : { Band::highPass, Band::lowPass, Band::freeBand })
        CHECK_THAT (host.centreOf (band).y, WithinAbs (shape.yOf (0.0), 0.6));

    // The Free band's Gain runs over its whole range, +30 dB near the top and -30 dB near the bottom.
    host.edit (parameters::detectionBandGainId, 30.0f);
    REQUIRE (host.settleUntil ([&] { return host.centreOf (Band::freeBand).y < 20.0f; }));
    // A knob, the host or undo moves them, on the editor's tick.
    host.edit (parameters::detectionHighPassFrequencyId, 200.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (host.centreOf (Band::highPass).x - shape.xOf (200.0)) < 0.6f; }));
}

TEST_CASE ("Dragging the Free band's handle sets its Frequency across and its Gain up and down, inside gestures, as one undo step")
{
    HandlesHost host;
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    const auto shape = host.geometry();
    host::GestureRecorder recorder;
    host.processor.addListener (&recorder);
    const juce::Point<float> by { 40.0f, -30.0f };
    const auto to = juce::Point<float> (shape.xOf (1000.0), shape.yOf (0.0)) + by;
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
    const auto shape = host.geometry();
    const auto band = GENERATE (Band::highPass, Band::lowPass);
    const auto& id = band == Band::highPass ? parameters::detectionHighPassFrequencyId : parameters::detectionLowPassFrequencyId;
    const float before = host.value (id);
    const float target = shape.xOf (before) - 25.0f;

    host.dragHandle (band, { 0.0f, -40.0f });
    CHECK_THAT (host.value (id), WithinRel (before, 1.0e-4f));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (0.0f, 1.0e-4));

    host.dragHandle (band, { -25.0f, 0.0f });
    CHECK_THAT (host.value (id), WithinRel (static_cast<float> (shape.frequencyAt (target)), 0.01f));
    CHECK_THAT (host.centreOf (band).y, WithinAbs (shape.yOf (0.0), 0.6));
}

TEST_CASE ("The wheel adjusts Free Band Q without moving its frequency or gain")
{
    HandlesHost host;
    auto& history = host.processor.session().editHistory();
    const auto qNow = [&] { return host.value (parameters::detectionBandQId); };
    const int steps = history.undoSteps();
    const float before = qNow();
    auto& handle = host.handles();
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 0.25f;
    handle.mouseWheelMove (harness::mouseEvent (handle, host.centreOf (Band::freeBand)), wheel);
    CHECK (qNow() > before);
    CHECK_THAT (host.value (parameters::detectionBandFrequencyId), WithinRel (1000.0f, 1.0e-4f));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (0.0f, 1.0e-4));
    CHECK (history.undoSteps() == steps + 1);
    wheel.deltaY = -0.25f;
    handle.mouseWheelMove (harness::mouseEvent (handle, host.centreOf (Band::freeBand)), wheel);
    CHECK_THAT (qNow(), WithinRel (before, 1.0e-3f));
}

TEST_CASE ("A dim detector node selects silently and activates on the first real drag in one undo step")
{
    HandlesHost host;
    const auto band = GENERATE (Band::highPass, Band::freeBand, Band::lowPass);
    const auto& id = band == Band::highPass ? parameters::detectionHighPassOnId
                   : band == Band::freeBand ? parameters::detectionBandOnId : parameters::detectionLowPassOnId;
    host.edit (id, 0.0f);
    host.settle();
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    auto& display = host.handles();
    const auto before = host.centreOf (band);
    display.mouseDown (harness::mouseEvent (display, before, juce::ModifierKeys::leftButtonModifier, before));
    display.mouseUp (harness::mouseEvent (display, before, {}, before));
    CHECK (host.value (id) < 0.5f);
    CHECK (history.undoSteps() == steps);
    host.dragHandle (band, { 25.0f, -30.0f });
    CHECK (host.value (id) > 0.5f);
    CHECK (host.centreOf (band).x > before.x);
    REQUIRE (history.undoSteps() == steps + 1);
    history.undo();
    host.settle();
    CHECK (host.value (id) < 0.5f);
    CHECK (host.centreOf (band) == before);
}

TEST_CASE ("Detector node cards edit the two cut slopes and the Free Band fields, and cancel typing when powered off")
{
    HandlesHost host;
    const auto band = GENERATE (Band::highPass, Band::freeBand, Band::lowPass);
    const bool free = band == Band::freeBand;
    const auto& frequency = free ? parameters::detectionBandFrequencyId
                          : band == Band::highPass ? parameters::detectionHighPassFrequencyId : parameters::detectionLowPassFrequencyId;
    const auto& power = free ? parameters::detectionBandOnId
                      : band == Band::highPass ? parameters::detectionHighPassOnId : parameters::detectionLowPassOnId;
    auto& card = host.hover (band);
    const auto rows = host.findAll<juce::Slider> ([&] (juce::Slider& row) { return row.isShowing() && card.isParentOf (&row); });
    REQUIRE (rows.size() == (free ? 3u : 2u));
    auto type = [&] (const juce::String& id, const juce::String& text, float target, bool commit = true) {
        CAPTURE (id);
        auto& row = host.showing<juce::Slider> (host.parameter (id).getName (64));
        REQUIRE (card.isParentOf (&row));
        REQUIRE (row.isEnabled());
        row.mouseDoubleClick (harness::mouseEvent (row, row.getLocalBounds().toFloat().getCentre()));
        auto* field = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent());
        REQUIRE (field != nullptr);
        field->setText (text, false);
        if (commit)
            REQUIRE (host.press (juce::KeyPress (juce::KeyPress::returnKey)));
        else
        {
            host.edit (power, 0.0f);
            REQUIRE (host.value (power) < 0.5f);
            REQUIRE (host.settleUntil ([&] { return harness::findChild<juce::TextEditor> (row) == nullptr; }));
            CHECK (harness::findChild<juce::TextEditor> (row) == nullptr);
        }
        CHECK_THAT (host.value (id), WithinAbs (target, 0.01f));
    };
    if (free)
    {
        type (parameters::detectionBandGainId, "3", 3.0f);
        type (parameters::detectionBandQId, "2", 2.0f);
    }
    else
        type (band == Band::highPass ? parameters::detectionHighPassSlopeId : parameters::detectionLowPassSlopeId, "24", 24.0f);
    type (frequency, "1.25k", 1250.0f);
    type (frequency, "900", 1250.0f, false);
    for (auto* row : rows)
        CHECK (row->isEnabled());
}

TEST_CASE ("The focused Free Band responds to the arrow keys as one EQ node")
{
    HandlesHost host;
    auto& node = host.node (Band::freeBand);
    node.grabKeyboardFocus();
    REQUIRE (node.hasKeyboardFocus (false));
    CHECK (host.findAll<juce::Component> ([] (auto& c) {
        return c.isShowing() && c.getTitle().endsWith ("Dynamic Range Handle");
    }).empty());
    REQUIRE (host.press (juce::KeyPress (juce::KeyPress::rightKey)));
    CHECK (host.value (parameters::detectionBandFrequencyId) > 1000.0f);
    REQUIRE (host.press (juce::KeyPress (juce::KeyPress::upKey)));
    CHECK_THAT (host.value (parameters::detectionBandGainId), WithinAbs (0.5f, 0.01f));
}

TEST_CASE ("Expanded View snapshot: the Spectrum tab with the Detection EQ's handles, the Free band's readout showing", "[.screens]")
{
    HandlesHost host;
    host.edit (parameters::detectionBandGainId, 9.0f);
    host.edit (parameters::detectionBandFrequencyId, 2500.0f);
    host.edit (parameters::detectionLowPassOnId, 0.0f);
    host.settle();
    host.hover (Band::freeBand);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "expanded-spectrum-detection-handles", {}, 1.0f);
}
