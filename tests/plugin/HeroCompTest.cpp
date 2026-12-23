#include "Playing.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/controls/KnobTooltip.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <utility>

using Catch::Matchers::WithinAbs;
namespace parameters = comp1::parameters;

namespace
{

void showCompactView (host::EditorHost& host)
{
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().compactView().isShowing());
}

void showExpandedView (host::EditorHost& host)
{
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE_FALSE (host.expandedView().compactView().isShowing());
}

staple::Knob& heroKnob (host::EditorHost& host)
{
    auto& knob = host.showing<staple::Knob> ("Threshold");
    REQUIRE (host.expandedView().compactView().isParentOf (&knob));
    return knob;
}
} // namespace

TEST_CASE ("Learn Threshold is reachable at the Comp corner in both views and shares cancellation")
{
    host::Playing host;
    const auto before = host.processor.heldSettings();
    const auto steps = host.processor.session().editHistory().undoSteps();
    auto corner = [&]() -> staple::IconButton& {
        auto& button = host.showing<staple::IconButton> ("Learn Threshold");
        auto& knob = host.knob ("Threshold");
        auto& editor = host.expandedView();
        const auto centre = editor.getLocalPoint (&button, button.getLocalBounds().getCentre());
        const auto face = editor.getLocalPoint (&knob, knob.getFaceCentre().roundToInt());
        CHECK (centre.x > face.x);
        CHECK (centre.y < face.y);
        CHECK (editor.getComponentAt (centre) == &button);
        return button;
    };
    CHECK_FALSE (corner().getToggleState());
    host::EditorHost::click (corner());
    CHECK (corner().getIcon() == staple::Icon::close);
    showCompactView (host);
    auto& compact = corner();
    REQUIRE (host.settleUntil ([&] { return compact.getToggleState(); }));
    host::EditorHost::click (compact);
    CHECK_FALSE (compact.getToggleState());
    showExpandedView (host);
    auto& expanded = corner();
    REQUIRE (host.settleUntil ([&] { return ! expanded.getToggleState(); }));
    CHECK (expanded.getIcon() == staple::Icon::learn);
    CHECK (host.processor.heldSettings() == before);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
}

TEST_CASE ("Learn measures real detector runs at different recording levels and keeps a fixed threshold")
{
    host::Playing host;
    auto& levels = host.expandedView().levelHistory();
    auto& undo = host.processor.session().editHistory();
    const auto play = [&] (auto signal) {
        for (int i = 0; i < 32; ++i)
        {
            host.play (10, 512, signal);
            levels.tick (5120.0 / 48000.0);
        }
    };
    for (const double input : { -36.0, -20.0, -8.0 })
    {
        const int steps = undo.undoSteps();
        levels.toggleLearn();
        REQUIRE (levels.learning());
        play (host::steady (input));
        REQUIRE_FALSE (levels.learning());
        CHECK (undo.undoSteps() == steps + 1);
        const auto threshold = host.processor.heldSettings().thresholdDb;
        CHECK_THAT (threshold, WithinAbs (input - 4.0, 0.15));
        play (host::silence());
        CHECK (host.processor.heldSettings().thresholdDb == threshold);
    }
}

TEST_CASE ("Learn discards silence and abandons a capture after an edit or timeout")
{
    host::Playing host;
    auto& levels = host.expandedView().levelHistory();
    const auto before = host.processor.heldSettings();
    levels.toggleLearn();
    host.play (12, 512, host::silence());
    levels.tick (0.15);
    REQUIRE (levels.learning());
    CHECK (levels.learnProgress() == 0);
    levels.tick (16);
    CHECK_FALSE (levels.learning());
    CHECK (host.processor.heldSettings() == before);
    levels.toggleLearn();
    host.edit (parameters::thresholdId, -25.0f);
    levels.tick (0.1);
    CHECK_FALSE (levels.learning());
    CHECK_THAT (host.processor.heldSettings().thresholdDb, WithinAbs (-25, 0.01));
}

TEST_CASE ("Learn waits for a connected External Key and abandons the capture when the bus disappears")
{
    host::Playing host;
    auto& levels = host.expandedView().levelHistory();
    auto learn = [&]() -> staple::IconButton& { return host.showing<staple::IconButton> ("Learn Threshold"); };
    host.edit (parameters::detectionSourceId, 1.0f);
    const auto before = host.processor.heldSettings();
    const auto steps = host.processor.session().editHistory().undoSteps();
    levels.toggleLearn();
    CHECK_FALSE (levels.learning());
    CHECK (host.settleUntil ([&] { return ! learn().isEnabled(); }));
    CHECK (learn().getDescription().contains ("Internal"));
    showCompactView (host);
    CHECK (host.settleUntil ([&] { return ! learn().isEnabled(); }));

    harness::useLayout (host.processor, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    REQUIRE (host.settleUntil ([&] { return learn().isEnabled(); }));
    REQUIRE_FALSE (levels.learning());
    CHECK (learn().getDescription().contains ("Play the sidechain"));
    host::EditorHost::click (learn());
    host.play (12, 512, host::steady (-6), host::silence());
    levels.tick (0.15);
    REQUIRE (levels.learning());
    CHECK (levels.learnProgress() == 0);
    levels.tick (0.5);
    CHECK (host.settleUntil ([&] { return learn().getDescription().contains ("Waiting for sidechain audio"); }));

    harness::useLayout (host.processor, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    levels.tick (0.05);
    CHECK_FALSE (levels.learning());
    CHECK (host.settleUntil ([&] { return ! learn().isEnabled() && ! learn().getToggleState(); }));
    CHECK (host.processor.heldSettings() == before);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    host.edit (parameters::detectionSourceId, 0.0f);
    REQUIRE (host.settleUntil ([&] { return learn().isEnabled(); }));
    CHECK_FALSE (learn().getDescription().contains ("sidechain"));
    CHECK_FALSE (levels.learning());
}

TEST_CASE ("Learn guides setup, waits for playback in both layouts and resumes the partial measurement")
{
    host::Playing host;
    auto& levels = host.expandedView().levelHistory();
    const auto learn = [&]() -> staple::IconButton& { return host.showing<staple::IconButton> ("Learn Threshold"); };
    const auto shows = [&] (const char* text) {
        return host.settleUntil ([&] { return learn().getDescription().contains (text); });
    };
    REQUIRE (shows ("this track"));
    CHECK (learn().getDescription().contains ("fixed threshold"));
    host.edit (parameters::ratioId, 1.0f);
    REQUIRE (shows ("above 1:1"));
    host::EditorHost::click (learn());
    CHECK_FALSE (levels.learning());
    host.edit (parameters::ratioId, 4.0f);
    host.processor.setAutoThreshold (true);
    REQUIRE (shows ("turn off Auto"));
    const auto before = host.processor.heldSettings();
    const auto steps = host.processor.session().editHistory().undoSteps();
    host::EditorHost::click (learn());
    host.play (12, 512, host::steady (-16));
    levels.tick (0.15);
    const double partial = levels.learnProgress();
    REQUIRE (partial > 0.0);
    levels.tick (0.2);
    CHECK_FALSE (levels.waitingForSignal());
    // A stopped transport produces no records.
    levels.tick (0.6);
    REQUIRE (shows ("Waiting for audio"));
    CHECK (learn().getDescription().contains ("cancel"));
    CHECK (levels.learnProgress() == partial);
    showCompactView (host);
    REQUIRE (shows ("Waiting for audio"));
    host.play (12, 512, host::steady (-16));
    levels.tick (0.15);
    REQUIRE (shows ("Measuring"));
    CHECK (levels.learnProgress() > partial);
    host::EditorHost::click (learn());
    CHECK_FALSE (levels.learning());
    CHECK_FALSE (levels.waitingForSignal());
    CHECK (host.processor.heldSettings() == before);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
}

TEST_CASE ("Learn follows an external key instead of the loud main input")
{
    host::Playing host (48000.0, juce::AudioChannelSet::stereo());
    host.edit (parameters::detectionSourceId, 1.0f);
    auto& levels = host.expandedView().levelHistory();
    levels.toggleLearn();
    for (int i = 0; i < 32; ++i)
    {
        host.play (10, 512, host::steady (-6), host::steady (-30));
        levels.tick (5120.0 / 48000.0);
    }
    CHECK_FALSE (levels.learning());
    CHECK_THAT (host.processor.heldSettings().thresholdDb, WithinAbs (-34, 0.15));
}

TEST_CASE ("Auto Threshold shares its live reading across the Threshold wheel and graph")
{
    host::Playing host;
    auto corner = [&]() -> staple::IconButton& {
        auto& button = host.showing<staple::IconButton> ("Auto Threshold");
        auto& knob = host.knob ("Threshold");
        auto& editor = host.expandedView();
        const auto centre = editor.getLocalPoint (&button, button.getLocalBounds().getCentre());
        const auto face = editor.getLocalPoint (&knob, knob.getFaceCentre().roundToInt());
        CHECK (centre.x < face.x);
        CHECK (centre.y < face.y);
        CHECK (editor.getComponentAt (centre) == &button);
        return button;
    };
    auto& fader = host.knob ("Threshold");
    auto& line = host.expandedView().display().thresholdLine();
    REQUIRE_FALSE (corner().getToggleState());
    host::EditorHost::click (host.showing<staple::IconButton> ("Learn Threshold"));
    REQUIRE (host.expandedView().levelHistory().learning());
    host::EditorHost::click (corner());
    REQUIRE_FALSE (host.expandedView().levelHistory().learning());
    REQUIRE (host.processor.autoThresholdOn());
    host.play (20, 512, host::steady (-25));
    host.settle();
    const auto db = host.processor.effectiveThresholdDb();
    const auto text = "Auto " + plugkit::ui::valueText::signedDb (db);
    CHECK (host.knob ("Threshold").tooltipValue() == text);
    CHECK_THAT (fader.getValue(), WithinAbs (db, 0.01));
    CHECK_THAT (line.getValue(), WithinAbs (db, 0.01));
    showCompactView (host);
    REQUIRE (host.settleUntil ([&] { return corner().getToggleState(); }));
    CHECK (heroKnob (host).tooltipValue() == text);
    host::EditorHost::click (corner());
    CHECK_FALSE (host.processor.autoThresholdOn());
    CHECK_THAT (host.processor.heldSettings().thresholdDb, WithinAbs (db, 0.01));
}
