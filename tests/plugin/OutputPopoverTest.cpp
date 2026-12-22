// The footer's Output readout, in both views: what it reads, manual trim even when Auto Gain is
// in effect, and how it is drawn under Global Bypass; the Auto Gain dot beside it; and the output popover it opens: opening and closing by mouse and
// keys, Tab and Escape, its layout, its controls' edits and undo steps, and what they follow while it is open.

#include "EditorHost.h"
#include "plugkit/ui/FooterPopoverFrame.h"
#include "plugkit/ui/ValueText.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <vector>

namespace parameters = comp1::parameters;

namespace
{

const juce::String minus = juce::String::charToString (0x2212);

// The compressor settings dyn-lab's Auto Gain check reads beyond Threshold at their defaults (tools/dyn-lab/USAGE.md,
// "autogain"), on Clean, with Auto Gain off.
void dynLabDefaults (host::EditorHost& host)
{
    host.edit (parameters::autoGainId, 0.0f);
    host.edit (parameters::ratioId, 4.0f);
    host.edit (parameters::kneeId, 6.0f);
    host.edit (parameters::attackId, 10.0f);
    host.edit (parameters::releaseId, 100.0f);
    host.edit (parameters::autoReleaseId, 0.0f);
    host.edit (parameters::holdId, 0.0f);
}

} // namespace

TEST_CASE ("The Output readout reads manual Output Gain with Auto Gain on or off, signed to one decimal, in both views")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    auto& readout = host.outputReadout();
    REQUIRE (readout.isShowing());
    CHECK (readout.getTitle() == "Output");
    const auto reads = [&] (const juce::String& text) { return host.settleUntil ([&] { return readout.getButtonText() == text; }); };

    // Output Gain alone, with Auto Gain off.
    dynLabDefaults (host);
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::outputGainId, 3.5f);
    CHECK (reads ("+3.5 dB"));
    host.edit (parameters::outputGainId, -1.8f);
    CHECK (reads (minus + "1.8 dB"));
    // Its bottom, -36 dB: comp1's Output Gain has no silent bottom, so it reads as a level, never -inf dB.
    host.edit (parameters::outputGainId, -36.0f);
    CHECK (reads (minus + "36.0 dB"));

    // Auto Gain on, at Threshold -30 dB on Clean: dyn-lab's estimate, 7.9161 dB (`python3 tools/dyn-lab/dynlab.py
    // autogain --threshold -30 --character clean`), plus Output Gain's +1 dB.
    host.edit (parameters::outputGainId, 1.0f);
    host.edit (parameters::autoGainId, 1.0f);
    CHECK (reads ("+1.0 dB"));

    host.edit (parameters::characterId, 1.0f);
    host.edit (parameters::outputGainId, -2.0f);
    REQUIRE (host.value (parameters::autoGainId) == 1.0f);
    CHECK (reads (minus + "2.0 dB"));
    host.edit (parameters::autoGainId, 0.0f);
    CHECK (reads (minus + "2.0 dB"));
}

TEST_CASE ("Under Global Bypass the Output readout is drawn not applied, in text4, and applied again once it is off, in both views")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == (compact ? comp1::View::compact : comp1::View::expanded));
    // Saturation on, on a stereo track: each applied but for Global Bypass.
    const std::vector<plugkit::ui::FooterReadout*> readouts { &host.outputReadout() };
    const auto allNotApplied = [&readouts] (bool notApplied) {
        return std::all_of (readouts.begin(), readouts.end(), [notApplied] (auto* readout) { return readout->isNotApplied() == notApplied; });
    };
    CHECK (host.settleUntil ([&] { return allNotApplied (false); }));
    host.edit (parameters::globalBypassId, 1.0f);
    CHECK (host.settleUntil ([&] { return allNotApplied (true); }));
    for (auto* readout : readouts)
    {
        CAPTURE (readout->getTitle());
        CHECK (readout->isNotApplied());
    }
    host.edit (parameters::globalBypassId, 0.0f);
    CHECK (host.settleUntil ([&] { return allNotApplied (false); }));
}

namespace
{

// The output popover's controls, in Tab's order: each titled with its host parameter's name.
const juce::StringArray popoverControls { "Output Gain", "Output Pan", "Mix", "Pan Mode", "Phase Invert", "Auto Gain" };

} // namespace

TEST_CASE ("The Output readout opens the output popover above it by a click, and by Space or Return, in both views; Tab reaches its controls, and Escape closes it, focus back on the readout")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    auto& readout = host.outputReadout();
    auto& popover = host.outputPopover();
    REQUIRE_FALSE (popover.isOpen());
    REQUIRE_FALSE (popover.isShowing());

    // By a click: above the readout, right-aligned to it, holding its six controls inside the window.
    host.openOutputPopover();
    CHECK (readout.isOpen());
    const auto card = host.editor->getLocalArea (&popover, popover.getCardBounds());
    const auto anchor = host.inEditor (readout);
    CHECK (card.getBottom() < anchor.getY());
    CHECK (card.getRight() == anchor.getRight());
    for (const auto& title : popoverControls)
    {
        CAPTURE (title);
        auto& control = host.showing<juce::Component> (title);
        CHECK (popover.isParentOf (&control));
        CHECK (host.editor->getLocalBounds().contains (host.inEditor (control)));
    }
    // A second click closes it.
    readout.onClick();
    CHECK_FALSE (popover.isOpen());
    CHECK_FALSE (readout.isOpen());

    // By the keys, from the readout: focus moves to Output Gain, and Tab walks its controls in order.
    const auto key = GENERATE (juce::KeyPress (juce::KeyPress::spaceKey), juce::KeyPress (juce::KeyPress::returnKey));
    readout.grabKeyboardFocus();
    REQUIRE (readout.hasKeyboardFocus (false));
    CHECK (host.press (key));
    REQUIRE (popover.isOpen());
    REQUIRE (host.focused() != nullptr);
    CHECK (host.focused()->getTitle() == "Output Gain");
    juce::StringArray walked { host.focused()->getTitle() };
    for (int i = 1; i < popoverControls.size(); ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
        REQUIRE (host.focused() != nullptr);
        CHECK (popover.isParentOf (host.focused()));
        CHECK (host.focused()->hasFocusOutline());
        walked.add (host.focused()->getTitle());
    }
    CHECK (walked == popoverControls);
    // Escape closes it, focus back on the readout.
    CHECK (host.press (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (popover.isOpen());
    CHECK_FALSE (readout.isOpen());
    CHECK (readout.hasKeyboardFocus (false));
}

namespace
{

// The A toggle's description, which its tooltip starts with.
const juce::String autoGainDescription = "Auto Gain: compensates the output level, estimated from the settings, so compression is heard without a loudness bias";

// The bounds of footer's children other than the Auto Gain dot, in order.
std::vector<juce::Rectangle<int>> layoutOf (comp1::Footer& footer)
{
    std::vector<juce::Rectangle<int>> bounds;
    for (auto* child : footer.getChildren())
        if (child != &footer.autoGainDot())
            bounds.push_back (child->getBounds());
    return bounds;
}

} // namespace

TEST_CASE ("The Auto Gain dot shows beside the Output readout exactly while the readout reports Auto Gain separately, and its tooltip gives the amount, following it on the editor's tick, in both views; the A toggle's tooltip is its description")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    auto& dot = host.footer().autoGainDot();
    auto& readout = host.outputReadout();

    // Auto Gain off: no dot, and the A toggle's tooltip is its description alone.
    dynLabDefaults (host);
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::outputGainId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return readout.getButtonText() == "+1.0 dB"; }));
    CHECK_FALSE (dot.isVisible());
    host.openOutputPopover();
    auto& autoGain = host.showing<plugkit::ui::OutputToggle> ("Auto Gain");
    CHECK (autoGain.getTooltip() == autoGainDescription);

    // On, at Threshold -30 dB on Clean: dyn-lab's estimate, 7.9161 dB, as the readout's test reads it.
    host.edit (parameters::autoGainId, 1.0f);
    CHECK (host.settleUntil ([&] { return dot.isVisible(); }));
    CHECK (dot.getTooltip() == "Auto Gain: +7.9 dB");
    CHECK (autoGain.getTooltip() == autoGainDescription);

    // Moving Threshold moves the amount, and the dot's tooltip follows what appliedAutoGainDb reports.
    host.edit (parameters::thresholdId, -12.0f);
    const auto amount = plugkit::ui::valueText::signedDb (host.processor.appliedAutoGainDb());
    REQUIRE (amount != "+7.9 dB");
    CHECK (host.settleUntil ([&] { return dot.getTooltip() == "Auto Gain: " + amount; }));

    // Global Bypass draws the readout not applied, and hides the dot until it is off again.
    host.edit (parameters::globalBypassId, 1.0f);
    CHECK (host.settleUntil ([&] { return readout.isNotApplied() && ! dot.isVisible(); }));
    host.edit (parameters::globalBypassId, 0.0f);
    CHECK (host.settleUntil ([&] { return ! readout.isNotApplied() && dot.isVisible(); }));

    // Off again: no dot, and the description alone.
    host.edit (parameters::autoGainId, 0.0f);
    CHECK (host.settleUntil ([&] { return ! dot.isVisible(); }));
    CHECK (host.settleUntil ([&] { return autoGain.getTooltip() == autoGainDescription; }));
}

TEST_CASE ("With Auto Gain on, an amount that rounds to 0.0 dB, or Global Bypass on, shows no Auto Gain dot, and the readout's description gives no amount, in both views")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    auto& dot = host.footer().autoGainDot();
    auto& readout = host.outputReadout();
    host.openOutputPopover();
    auto& autoGain = host.showing<plugkit::ui::OutputToggle> ("Auto Gain");

    // From an amount that reads +7.9 dB (Threshold -30 dB on Clean, as the dot's test reads it), so each wait below
    // waits for a change.
    dynLabDefaults (host);
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::autoGainId, 1.0f);
    const auto showsAmount = [&] { return dot.isVisible() && dot.getTooltip() == "Auto Gain: +7.9 dB"; };
    REQUIRE (host.settleUntil (showsAmount));

    // Threshold 0 dB on Clean: dyn-lab's estimate, +0.0089 dB (`python3 tools/dyn-lab/dynlab.py autogain --threshold
    // 0`), above zero but 0.0 dB at one decimal.
    host.edit (parameters::thresholdId, 0.0f);
    REQUIRE (host.processor.appliedAutoGainDb() > 0.0);
    REQUIRE (host.processor.appliedAutoGainDb() < 0.05);
    CHECK (host.settleUntil ([&] { return ! dot.isVisible() && autoGain.getTooltip() == autoGainDescription; }));
    CHECK_FALSE (readout.getDescription().contains ("Auto Gain"));

    // Global Bypass on, with an amount that reads +7.9 dB: no dot, and no amount either.
    host.edit (parameters::thresholdId, -30.0f);
    REQUIRE (host.settleUntil (showsAmount));
    host.edit (parameters::globalBypassId, 1.0f);
    CHECK (host.settleUntil ([&] { return readout.isNotApplied() && autoGain.getTooltip() == autoGainDescription; }));
    CHECK_FALSE (dot.isVisible());
    CHECK_FALSE (readout.getDescription().contains ("Auto Gain"));

    // Off again: the dot and the amount are back.
    host.edit (parameters::globalBypassId, 0.0f);
    CHECK (host.settleUntil (showsAmount));
    CHECK (readout.getDescription() == "Auto Gain: +7.9 dB");
}

TEST_CASE ("The Auto Gain dot sits just right of the Output readout, centred down it, and the footer's layout doesn't move as it shows and hides, in both views")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    auto& footer = host.footer();
    auto& dot = footer.autoGainDot();
    auto& readout = host.outputReadout();

    // The trim stays at +1 dB as the compensation indicator appears.
    dynLabDefaults (host);
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::outputGainId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return readout.getButtonText() == "+1.0 dB"; }));
    REQUIRE_FALSE (dot.isVisible());
    const auto hidden = layoutOf (footer);

    host.edit (parameters::autoGainId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return dot.isVisible() && readout.getButtonText() == "+1.0 dB"; }));
    CHECK (layoutOf (footer) == hidden);

    // In the gap between the readout and the UI Scale menu, centred down the readout.
    const auto bounds = dot.getBounds();
    const auto output = footer.outputReadout().getBounds();
    CHECK (bounds.getX() >= output.getRight());
    CHECK (bounds.getRight() <= footer.uiScaleMenu().getX());
    CHECK (bounds.getCentreY() == output.getCentreY());
    CHECK (bounds.getWidth() >= static_cast<int> (comp1::AutoGainDot::diameter));
    // An area for its tooltip, but no stop for the keys or a screen reader: the readout's description says it.
    CHECK_FALSE (dot.getWantsKeyboardFocus());
    CHECK_FALSE (dot.isAccessible());
}

TEST_CASE ("The output popover's controls set their host parameters, each edit one undo step")
{
    host::EditorHost host;
    host.openOutputPopover();
    auto& history = host.processor.session().editHistory();
    int steps = history.undoSteps();
    host::EditorHost::drag (host.knob ("Output Gain"), 20.0f);
    CHECK (host.value (parameters::outputGainId) > 0.0f);
    CHECK (history.undoSteps() == ++steps);
    host::EditorHost::drag (host.knob ("Mix"), -20.0f);
    CHECK (host.value (parameters::mixId) < 100.0f);
    CHECK (history.undoSteps() == ++steps);
    host::EditorHost::click (host.showing<plugkit::ui::OutputToggle> ("Auto Gain"));
    CHECK (host.value (parameters::autoGainId) == 1.0f);
    CHECK (history.undoSteps() == ++steps);
    for (int i = 0; i < 3; ++i)
        history.undo();
    CHECK (host.value (parameters::outputGainId) == 0.0f);
    CHECK (host.value (parameters::mixId) == 100.0f);
    CHECK (host.value (parameters::autoGainId) == 0.0f);
}


TEST_CASE ("The open Output tray follows automation, undo, A/B and preset changes in both layouts")
{
    host::EditorHost host;
    host.showView (GENERATE (false, true));
    auto& session = host.processor.session();
    host.openOutputPopover();
    auto& outputGain = host.knob ("Output Gain");
    auto& mix = host.knob ("Mix");
    auto& autoGain = host.showing<plugkit::ui::OutputToggle> ("Auto Gain");
    const auto shows = [&] (double gain, double blend, bool autoGainOn) {
        return host.settleUntil ([&] {
            return std::abs (outputGain.getValue() - gain) < 1.0e-3 && std::abs (mix.getValue() - blend) < 1.0e-3
                   && autoGain.getToggleState() == autoGainOn;
        });
    };
    host.set (parameters::outputGainId, 6.0f);
    host.set (parameters::mixId, 70.0f);
    host.set (parameters::autoGainId, 1.0f);
    CHECK (shows (6.0, 70.0, true));
    host.edit (parameters::outputGainId, -4.0f);
    CHECK (shows (-4.0, 70.0, true));
    session.editHistory().undo();
    CHECK (shows (6.0, 70.0, true));
    session.copyToOther();
    session.selectCompareSide (plugkit::ui::CompareSide::B);
    host.edit (parameters::outputGainId, 2.0f);
    host.edit (parameters::mixId, 35.0f);
    host.edit (parameters::autoGainId, 0.0f);
    CHECK (shows (2.0, 35.0, false));
    const auto preset = session.presetState();
    session.selectCompareSide (plugkit::ui::CompareSide::A);
    CHECK (shows (6.0, 70.0, true));
    REQUIRE (session.loadPreset (preset, "Parallel"));
    CHECK (shows (6.0, 35.0, false));
    CHECK (host.outputPopover().isOpen());
}
