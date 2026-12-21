// The Compact View's Comp beyond the Expanded View's (HeroComp, ADR 0011): its Detection Level ring, placed around the
// Threshold the compressor plays, and its Comp Follow-off cue, a dimmed arc and the effective threshold.

#include "Playing.h"
#include "comp1/Style.h"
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

comp1::HeroComp& hero (host::EditorHost& host) { return host.expandedView().compactView().heroComp(); }

// The Compact View's Comp knob.
staple::Knob& heroKnob (host::EditorHost& host)
{
    auto& knob = host.showing<staple::Knob> ("Comp");
    REQUIRE (host.expandedView().compactView().isParentOf (&knob));
    return knob;
}

// Where the knob's pointer is on its sweep, 0 to 1.
double pointerOf (staple::Knob& knob) { return knob.valueToProportionOfLength (knob.getValue()); }

// The arc at its full alpha, or dimmed to the Global Bypass scale.
bool arcDimmed (staple::Knob& knob)
{
    const float alpha = knob.getArcColour().getFloatAlpha();
    if (std::abs (alpha - 1.0f) <= 1.0e-6f)
        return false;
    CHECK_THAT (alpha, WithinAbs (staple::tokens::motion::globalBypassScale, 1.0 / 255.0));
    return true;
}

} // namespace

TEST_CASE ("The Compact View's Comp has a Detection Level ring in Staple's lane round the hero's face, display only, and the Expanded View has an editable Max GR ring")
{
    host::EditorHost host;
    CHECK (host.knob ("Comp").isOnRing (host.knob ("Comp").getFaceCentre().translated (0.0f, -(host.knob ("Comp").getFaceRadius() + staple::tokens::knob::ringOffset))));
    showCompactView (host);
    auto& knob = heroKnob (host);
    const auto at = [&knob] (float out) { return knob.getFaceCentre().translated (0.0f, -(knob.getFaceRadius() + out)); };
    const auto onLane = at (staple::tokens::knob::ringOffset);
    CHECK (knob.isInRingLane (onLane));
    CHECK_FALSE (knob.isOnRing (onLane));
    CHECK_FALSE (knob.hitTest (juce::roundToInt (onLane.x), juce::roundToInt (onLane.y)));
    // The kit's 12 px lane at 10 px out, unscaled: on it just inside its outer edge, off it just past.
    const float outer = staple::tokens::knob::ringOffset + staple::tokens::knob::ringLane / 2.0f;
    CHECK (knob.isInRingLane (at (outer - 1.0f)));
    CHECK_FALSE (knob.isInRingLane (at (outer + 1.0f)));
    // Its label under the lane.
    auto* label = knob.getLabel();
    REQUIRE (label != nullptr);
    CHECK (label->getY() >= knob.getY() + juce::roundToInt (knob.getFaceCentre().y + knob.getFaceRadius() + outer) - 1);

    // Display only: a press on the lane leaves Comp where it was, and its tooltip lines are empty.
    const float comp = host.value (parameters::compId);
    const auto mods = juce::ModifierKeys::leftButtonModifier;
    knob.mouseDown (harness::mouseEvent (knob, onLane, mods));
    knob.mouseDrag (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), mods, onLane));
    knob.mouseUp (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), {}, onLane));
    CHECK (host.value (parameters::compId) == comp);
    CHECK (hero (host).detectionLevelRing().ringTitle().isEmpty());
    CHECK (hero (host).detectionLevelRing().ringValue().isEmpty());
}

TEST_CASE ("The Compact View's Detection Level ring settles under Global Bypass and follows Detection Level again when enabled")
{
    host::Playing host;
    showCompactView (host);
    auto& ring = hero (host).detectionLevelRing();
    CHECK (ring.shownDb() == -60.0);

    const auto how = GENERATE (as<std::string> {}, "plain", "Global Bypass", "Detection Audition");
    CAPTURE (how);
    if (how == "Global Bypass")
        host.edit (parameters::globalBypassId, 1.0f);
    else if (how == "Detection Audition")
        host.processor.setDetectionAudition (true);

    const auto tone = host::sine (std::pow (10.0, -12.0 / 20.0));
    host.playFor (0.3, tone);
    if (how == "Global Bypass")
    {
        CHECK (ring.shownDb() == -60.0);
        host.edit (parameters::globalBypassId, 0.0f);
    }
    CHECK (host.keepPlayingUntil (tone, [&] { return std::abs (ring.shownDb() + 12.0) <= 0.5; }));
    host::checkFallsAt20DbPerSecond (host, [&] { return ring.shownDb(); }, -60.0);
    host.processor.setDetectionAudition (false);
}

TEST_CASE ("The Compact View's Detection Level ring reaches Comp's pointer as the Detection Level reaches the Threshold played, with Comp Follow off or on")
{
    host::Playing host;
    host.edit (parameters::kneeId, 0.0f);
    showCompactView (host);
    auto& knob = heroKnob (host);
    auto& ring = hero (host).detectionLevelRing();
    const bool following = GENERATE (false, true);
    CAPTURE (following);
    if (following)
        host.edit (parameters::compFollowId, 1.0f);
    else
        host.edit (parameters::thresholdId, -30.0f);
    const double threshold = host.processor.playedCurve().thresholdDb;
    REQUIRE (threshold > -60.0);
    REQUIRE (threshold < 0.0);
    host.settle (4);
    const double pointer = pointerOf (knob);
    REQUIRE (pointer > 0.0);
    REQUIRE (pointer < 1.0);

    const auto reach = [&] (double levelDb) {
        const auto level = host::steady (levelDb);
        host.playFor (0.2, level);
        REQUIRE (host.keepPlayingUntil (level, [&] { return std::abs (ring.shownDb() - levelDb) <= 0.05; }));
        return ring.filledTo();
    };
    // At the Threshold, on Comp's pointer; under it, short of it in proportion; over it, past it toward the top.
    CHECK_THAT (reach (threshold), WithinAbs (pointer, 0.01));
    CHECK_THAT (reach ((threshold - 60.0) / 2.0), WithinAbs (pointer / 2.0, 0.01));
    CHECK_THAT (reach (threshold / 2.0), WithinAbs ((pointer + 1.0) / 2.0, 0.01));
    CHECK (ring.filledFrom() == 0.0);
}

TEST_CASE ("On a steady level the Compact View's Detection Level ring moves with a Threshold set elsewhere; silent, only the Manual readout needs repainting")
{
    host::Playing host;
    host.edit (parameters::thresholdId, -30.0f);
    showCompactView (host);
    auto& knob = heroKnob (host);
    auto& ring = hero (host).detectionLevelRing();

    // At silence the level stays at the floor. The Manual threshold text still changes.
    host.playFor (0.2, host::silence());
    auto& repaints = harness::countRepaintsOf (knob);
    host.edit (parameters::thresholdId, -18.0f);
    host.playFor (0.2, host::silence());
    CHECK (ring.shownDb() == -60.0);
    const auto afterEdit = repaints.count;
    CHECK (afterEdit > 0);
    CHECK (knob.tooltipValue() == "Threshold " + plugkit::ui::valueText::signedDb (-18.0));
    host.playFor (0.2, host::silence());
    CHECK (repaints.count == afterEdit);
    knob.setCachedComponentImage (nullptr);

    // A steady -24 dB, over a -30 dB Threshold: past Comp's pointer.
    host.edit (parameters::thresholdId, -30.0f);
    const auto level = host::steady (-24.0);
    host.playFor (0.3, level);
    REQUIRE (host.keepPlayingUntil (level, [&] { return std::abs (ring.shownDb() + 24.0) <= 0.05; }));
    CHECK (ring.filledTo() > pointerOf (knob));

    // Threshold over the level, as Host Automation sets it: short of the new threshold pointer.
    host.edit (parameters::thresholdId, -18.0f);
    REQUIRE (host.keepPlayingUntil (level, [&] { return std::abs (ring.shownDb() + 24.0) <= 0.05; }));
    CHECK (ring.filledTo() < pointerOf (knob));
    CHECK_THAT (knob.getValue(), WithinAbs (-18.0, 0.001));
}

TEST_CASE ("The Compact View's Comp arc dims to the Global Bypass scale, exactly while Comp Follow is off, through every path that changes it")
{
    host::EditorHost host;
    REQUIRE (host.processor.chooseStyle (comp1::Style::Opto));
    showCompactView (host);
    auto& knob = heroKnob (host);
    const auto bounds = knob.getBounds();
    const auto shows = [&] (bool off) {
        REQUIRE (host.settleUntil ([&] { return arcDimmed (knob) == off; }));
        CHECK (knob.getTooltip().isEmpty());
        CHECK (knob.tooltipValue().startsWith ("Threshold") == off);
        CHECK (knob.tooltipValue().endsWith ("%") != off);
        CHECK (knob.getBounds() == bounds);
        CHECK (knob.getTitle() == "Comp");
    };
    shows (false);
    auto& history = host.processor.session().editHistory();

    // Host Automation, both ways.
    host.edit (parameters::compFollowId, 0.0f);
    shows (true);
    host.edit (parameters::compFollowId, 1.0f);
    shows (false);

    // A Threshold edit in the Expanded View turns it off; the Expanded View's Comp arc stays full.
    showExpandedView (host);
    host::EditorHost::drag (host.threshold(), 10.0f);
    REQUIRE (host.value (parameters::compFollowId) == 0.0f);
    REQUIRE (host.settleUntil ([&] { return arcDimmed (knob); }));
    CHECK_FALSE (arcDimmed (host.knob ("Comp")));
    CHECK (host.knob ("Comp").getTooltip().isEmpty());
    showCompactView (host);
    shows (true);

    // Select Follow explicitly, then undo and redo.
    host.mode().pick (1);
    REQUIRE (host.value (parameters::compFollowId) == 1.0f);
    shows (false);
    history.undo();
    REQUIRE (host.value (parameters::compFollowId) == 0.0f);
    shows (true);
    history.redo();
    shows (false);

    // A Style's defaults turn it on.
    host.edit (parameters::compFollowId, 0.0f);
    shows (true);
    REQUIRE (host.processor.chooseStyle (comp1::Style::Bus));
    shows (false);
}

TEST_CASE ("Full and Compact show the same Manual threshold through automation, then show Comp as a percentage")
{
    host::EditorHost host;
    host.edit (parameters::compFollowId, 0.0f);
    host.edit (parameters::thresholdId, -27.0f);
    host.settle();
    auto& full = host.knob ("Comp");
    CHECK (full.tooltipValue() == "Threshold " + plugkit::ui::valueText::signedDb (-27.0));
    showCompactView (host);
    auto& knob = heroKnob (host);
    CHECK (knob.tooltipValue() == full.tooltipValue());
    REQUIRE (knob.paintFaceContent != nullptr);
    host.edit (parameters::thresholdId, -13.0f);
    host.settle();
    CHECK (knob.tooltipValue() == "Threshold " + plugkit::ui::valueText::signedDb (-13.0));
    CHECK (knob.tooltipValue() == full.tooltipValue());
    host.edit (parameters::compFollowId, 1.0f);
    host.settle();
    CHECK (knob.tooltipValue().endsWith ("%"));
    CHECK (knob.tooltipValue() == full.tooltipValue());
}

TEST_CASE ("Compact View snapshot: the hero Comp hovered with Comp Follow off and just its value readout", "[.screens]")
{
    host::EditorHost host;
    showCompactView (host);
    auto& knob = heroKnob (host);
    knob.mouseEnter (harness::mouseEvent (knob, knob.getFaceCentre(), {}));
    REQUIRE (knob.getKnobTooltip() != nullptr);
    knob.getKnobTooltip()->setAlpha (1.0f);
    harness::writeSnapshot (*host.editor, "compact-comp-follow-off-hover", {}, 1.0f);
}

TEST_CASE ("Learn Threshold is reachable at the Comp corner in both views and shares cancellation")
{
    host::Playing host;
    const auto before = host.processor.heldSettings();
    const auto steps = host.processor.session().editHistory().undoSteps();
    auto corner = [&]() -> staple::IconButton& {
        auto& button = host.showing<staple::IconButton> ("Learn Threshold");
        auto& knob = host.knob ("Comp");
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

TEST_CASE ("Auto Threshold shares its live reading across the Comp wheel and graph")
{
    host::Playing host;
    auto corner = [&]() -> staple::IconButton& {
        auto& button = host.showing<staple::IconButton> ("Auto Threshold");
        auto& knob = host.knob ("Comp");
        auto& editor = host.expandedView();
        const auto centre = editor.getLocalPoint (&button, button.getLocalBounds().getCentre());
        const auto face = editor.getLocalPoint (&knob, knob.getFaceCentre().roundToInt());
        CHECK (centre.x < face.x);
        CHECK (centre.y < face.y);
        CHECK (editor.getComponentAt (centre) == &button);
        return button;
    };
    auto& fader = host.knob ("Comp");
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
    CHECK (host.knob ("Comp").tooltipValue() == text);
    CHECK_THAT (fader.getValue(), WithinAbs (db, 0.01));
    CHECK_THAT (line.getValue(), WithinAbs (db, 0.01));
    showCompactView (host);
    REQUIRE (host.settleUntil ([&] { return corner().getToggleState(); }));
    CHECK (heroKnob (host).tooltipValue() == text);
    host::EditorHost::click (corner());
    CHECK_FALSE (host.processor.autoThresholdOn());
    CHECK_THAT (host.processor.heldSettings().thresholdDb, WithinAbs (db, 0.01));
}
