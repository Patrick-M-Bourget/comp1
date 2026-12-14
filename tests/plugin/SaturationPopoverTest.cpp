// The footer's Saturation readout, in both views: what it reads, Drive, and its dimming while Saturation is off; its
// place in the footer; the Saturation popover it opens, whose controls drive Saturation's parameters; and the Expanded
// View's Character section, which no longer holds them.

#include "EditorHost.h"
#include "SaturationPopover.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace parameters = comp1::parameters;

namespace
{

// The Saturation popover's controls, in Tab's order: each titled with its host parameter's name.
const juce::StringArray popoverControls { "Saturation", "Saturation Position", "Drive" };

} // namespace

TEST_CASE ("The Saturation readout reads SAT and Drive in whole dB, signed, in the Compact View, dimmed while Saturation is off or Global Bypass on, as its tooltip says")
{
    host::EditorHost host;
    // The Expanded View has no Saturation readout: Saturation's controls are in its own sections.
    const bool compact = true;
    CAPTURE (compact);
    host.showView (compact);
    auto& readout = host.saturationReadout();
    REQUIRE (readout.isShowing());
    CHECK (readout.getTitle() == "Saturation");
    const auto reads = [&] (const juce::String& text) { return host.settleUntil ([&] { return readout.getButtonText() == text; }); };

    host.edit (parameters::saturationId, 1.0f);
    host.edit (parameters::driveId, 6.0f);
    CHECK (reads ("SAT +6 dB"));
    CHECK (host.settleUntil ([&] { return ! readout.isNotApplied(); }));
    host.edit (parameters::driveId, 13.6f);
    CHECK (reads ("SAT +14 dB"));
    host.edit (parameters::driveId, 0.0f);
    CHECK (reads ("SAT 0 dB"));

    // Off, it still reads Drive, dimmed; on again, it isn't.
    host.edit (parameters::driveId, 9.0f);
    host.edit (parameters::saturationId, 0.0f);
    CHECK (reads ("SAT +9 dB"));
    CHECK (host.settleUntil ([&] { return readout.isNotApplied(); }));
    host.edit (parameters::saturationId, 1.0f);
    CHECK (host.settleUntil ([&] { return ! readout.isNotApplied(); }));
    host.edit (parameters::globalBypassId, 1.0f);
    CHECK (host.settleUntil ([&] { return readout.isNotApplied(); }));
    host.edit (parameters::globalBypassId, 0.0f);
    CHECK (host.settleUntil ([&] { return ! readout.isNotApplied(); }));
    CHECK (readout.getTooltip() == "Saturation: its Drive, dimmed while Saturation is off or Global Bypass on. Click for Saturation's controls");
}

TEST_CASE ("The Saturation readout sits just left of the Output readout, and Tab reaches it after the Processing Mode readout and the Stereo readout and before Output, in the Compact View")
{
    host::EditorHost host;
    // The Expanded View has no Saturation readout: Saturation's controls are in its own sections.
    const bool compact = true;
    CAPTURE (compact);
    host.showView (compact);
    // Wider than the Compact View's 780 px, where plugkit's Full | Compact switch leaves the readout only "SAT" (#300).
    const auto& window = comp1::PluginProcessor::compactWindow;
    host.editor->setSize (window.maximum.x, window.minimum.y);
    host.settle();
    auto& saturation = host.saturationReadout();
    auto& output = host.outputReadout();
    const auto sat = host.inEditor (saturation), out = host.inEditor (output);
    CHECK (sat.getRight() + staple::tokens::footer::gap == out.getX());
    CHECK (sat.getCentreY() == out.getCentreY());
    // Wide enough to read its whole text.
    CHECK_FALSE (saturation.isShrunk());
    auto& highQuality = host.processingModeReadout();
    CHECK (sat.getX() > host.inEditor (highQuality).getRight());

    highQuality.grabKeyboardFocus();
    REQUIRE (highQuality.hasKeyboardFocus (false));
    REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
    CHECK (host.focused() == &host.stereoReadout());
    REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
    CHECK (host.focused() == &saturation);
    REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
    CHECK (host.focused() == &output);
}

TEST_CASE ("The Saturation readout opens the Saturation popover above it by a click, and by Space or Return, in the Compact View; Tab reaches its controls, and Escape closes it, focus back on the readout")
{
    host::EditorHost host;
    // The Expanded View has no Saturation readout: Saturation's controls are in its own sections.
    const bool compact = true;
    CAPTURE (compact);
    host.showView (compact);
    auto& readout = host.saturationReadout();
    auto& popover = host.saturationPopover();
    REQUIRE_FALSE (popover.isOpen());
    REQUIRE_FALSE (popover.isShowing());

    // By a click: above the readout, right-aligned to it, holding its three controls inside the window.
    host.openSaturationPopover();
    CHECK (readout.isOpen());
    const auto card = host.editor->getLocalArea (&popover, popover.getCardBounds());
    const auto anchor = host.inEditor (readout);
    CHECK (card.getBottom() < anchor.getY());
    CHECK (card.getRight() == anchor.getRight());
    for (const auto& title : popoverControls)
    {
        CAPTURE (title);
        const auto inPopover = host.findAll<juce::Component> ([&] (juce::Component& c) { return c.getTitle() == title && c.isShowing() && popover.isParentOf (&c); });
        REQUIRE (inPopover.size() == 1);
        CHECK (host.editor->getLocalBounds().contains (host.inEditor (*inPopover.front())));
    }
    // A second click closes it.
    readout.onClick();
    CHECK_FALSE (popover.isOpen());
    CHECK_FALSE (readout.isOpen());

    // By the keys, from the readout: focus moves to the on switch, and Tab walks its controls in order.
    const auto key = GENERATE (juce::KeyPress (juce::KeyPress::spaceKey), juce::KeyPress (juce::KeyPress::returnKey));
    readout.grabKeyboardFocus();
    REQUIRE (readout.hasKeyboardFocus (false));
    CHECK (host.press (key));
    REQUIRE (popover.isOpen());
    REQUIRE (host.focused() != nullptr);
    CHECK (popover.isParentOf (host.focused()));
    juce::StringArray walked { host.focused()->getTitle() };
    for (int i = 1; i < popoverControls.size(); ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
        REQUIRE (host.focused() != nullptr);
        CHECK (popover.isParentOf (host.focused()));
        walked.add (host.focused()->getTitle());
    }
    CHECK (walked == popoverControls);
    CHECK (host.press (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (popover.isOpen());
    CHECK_FALSE (readout.isOpen());
    CHECK (readout.hasKeyboardFocus (false));
}

TEST_CASE ("The Saturation popover's on switch, Drive and Saturation Position drive their parameters, one undo step each, and follow them, in the Compact View")
{
    host::EditorHost host;
    // The Expanded View has no Saturation readout: Saturation's controls are in its own sections.
    const bool compact = true;
    CAPTURE (compact);
    host.showView (compact);
    auto& popover = host.openSaturationPopover();
    auto& history = host.processor.session().editHistory();
    const auto in = [&popover] (auto& c) { return popover.isParentOf (&c); };

    auto& on = host.showing<juce::ToggleButton> ("Saturation");
    REQUIRE (in (on));
    host.edit (parameters::saturationId, 0.0f);
    REQUIRE (host.settleUntil ([&] { return ! on.getToggleState(); }));
    int steps = history.undoSteps();
    host::EditorHost::click (on);
    CHECK (host.value (parameters::saturationId) == 1.0f);
    CHECK (history.undoSteps() == steps + 1);

    auto& drive = host.knob ("Drive");
    REQUIRE (in (drive));
    steps = history.undoSteps();
    REQUIRE (drive.commitTypedText ("12"));
    CHECK_THAT (host.value (parameters::driveId), Catch::Matchers::WithinAbs (12.0f, 1.0e-4));
    CHECK (history.undoSteps() == steps + 1);
    host.edit (parameters::driveId, 3.0f);
    CHECK (host.settleUntil ([&] { return juce::approximatelyEqual (drive.getValue(), 3.0); }));

    auto& position = host.showing<juce::ComboBox> ("Saturation Position");
    REQUIRE (in (position));
    host.edit (parameters::saturationPositionId, 0.0f);
    host.settle();
    steps = history.undoSteps();
    host::EditorHost::pick (position, position.getItemText (1));
    CHECK (host.value (parameters::saturationPositionId) == 1.0f);
    CHECK (history.undoSteps() == steps + 1);
    host.edit (parameters::saturationPositionId, 0.0f);
    CHECK (host.settleUntil ([&] { return position.getSelectedItemIndex() == 0; }));
}

TEST_CASE ("A pick from the Saturation Position menu, a window of its own, leaves the Saturation popover open, in the Compact View")
{
    host::EditorHost host;
    // The Expanded View has no Saturation readout: Saturation's controls are in its own sections.
    const bool compact = true;
    CAPTURE (compact);
    host.showView (compact);
    host.edit (parameters::saturationPositionId, 0.0f);
    auto& popover = host.openSaturationPopover();
    auto& position = host.showing<juce::ComboBox> ("Saturation Position");
    REQUIRE (host.settleUntil ([&] { return position.getSelectedItemIndex() == 0; }));

    position.showPopup();
    auto& item = host.pressInOpenMenu (popover, position.getItemText (1));
    CHECK (popover.isOpen());
    REQUIRE (item.getAccessibilityHandler()->getActions().invoke (juce::AccessibilityActionType::press));
    harness::deliverModalResults();
    CHECK (harness::openMenu() == nullptr);
    // The box tells its listeners, its parameter's attachment among them, from the message loop, which tests don't
    // run; AsyncUpdater is its private base, which only a C-style cast reaches.
    ((juce::AsyncUpdater*) &position)->handleUpdateNowIfNeeded();
    CHECK (host.value (parameters::saturationPositionId) == 1.0f);
    CHECK (popover.isOpen());
}

TEST_CASE ("The Expanded View's main panel holds Drive with Colour on its ring and the Saturation switch above it, Drive reading Off, dimmed, while Saturation is off; Saturation Position is the footer's Saturation selector, after Style; the footer has no Saturation readout")
{
    host::EditorHost host;
    const auto named = [&host] (const juce::String& name) {
        return host.findAll<comp1::Section> ([&name] (comp1::Section& s) { return s.getName() == name && s.isShowing(); });
    };
    const auto titlesIn = [&host] (comp1::Section& section) {
        juce::StringArray titles;
        for (auto* c : host.findAll<juce::Component> ([&section] (juce::Component& c) { return section.isParentOf (&c) && c.isShowing() && c.getWantsKeyboardFocus(); }))
            titles.add (c->getTitle());
        return titles;
    };
    auto& main = host.expandedView().mainPanel();
    CHECK (main.driveKnob().isShowing());
    CHECK (main.colourRing().isShowing());
    CHECK (main.colourRing().getTitle() == "Colour");
    CHECK (main.colourRing().getBounds() == main.driveKnob().knob().getBounds() + main.driveKnob().getPosition());
    CHECK (main.saturationSwitch().isShowing());
    // Above Drive's knob, centred over it, as a main knob's icons sit.
    CHECK (main.saturationSwitch().getBottom() <= main.driveKnob().getY());
    CHECK (main.saturationSwitch().getBounds().getCentreX() == main.driveKnob().getBounds().getCentreX());
    CHECK (main.saturationSwitch().getTitle() == "Saturation");
    CHECK (named ("Saturation Detail").empty());
    auto& drive = main.driveKnob();
    host.edit (comp1::parameters::saturationId, 1.0f);
    host.edit (comp1::parameters::driveId, 6.0f);
    CHECK (drive.valueText() == "+6.0 dB");
    CHECK_FALSE (drive.off());
    CHECK (main.saturationSwitch().getToggleState());
    host.edit (comp1::parameters::saturationId, 0.0f);
    CHECK (drive.valueText() == "Off");
    CHECK (drive.off());
    CHECK_FALSE (main.saturationSwitch().getToggleState());
    CHECK (host.findAll<comp1::SaturationItem> ([] (comp1::SaturationItem& item) { return item.isShowing(); }).empty());

    // In the bottom bar, as every mode or type choice is: "Saturation", then Before or After in its box, right of Style.
    auto& selector = host.footer().saturationPositionSelector();
    CHECK (selector.isShowing());
    CHECK (selector.getLabel() == "Saturation");
    CHECK (selector.chip().getTitle() == "Saturation Position");
    CHECK (selector.getX() > host.footer().styleSelector().getRight());
    host.edit (comp1::parameters::saturationPositionId, 1.0f);
    host.settle();
    CHECK (selector.chip().getButtonText() == "After");
    // And no longer in the advanced rows.
    host::EditorHost::click (host.expandedView().advancedToggle());
    REQUIRE (host.settleUntil ([&] { return ! named ("Gate Detail").empty(); }));
    CHECK (named ("Saturation Detail").empty());
    CHECK_FALSE (titlesIn (*named ("Gate Detail").front()).contains ("Gate Position"));
    CHECK (host.footer().gatePositionSelector().isShowing());
    CHECK (host.footer().gatePositionSelector().getLabel() == "Gate");
    CHECK (host.footer().gatePositionSelector().getX() > selector.getRight());
}
