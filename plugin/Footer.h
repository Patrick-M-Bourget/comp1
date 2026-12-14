#pragma once

#include "LevelHistory.h"
#include "OutputPopover.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterAdvanced.h"
#include "plugkit/ui/FooterBypass.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/Session.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/ViewSwitch.h"
#include "ProcessingModePopover.h"
#include "SaturationPopover.h"
#include "StereoPopover.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <vector>

namespace comp1
{

// The Auto Gain dot: a dot of diameter, in Auto Gain's on ink (the A toggle's, text1), centred in its bounds, which the
// footer gives it in the gap right of the Output readout. No text; its tooltip reads "Auto Gain: " and the amount. It
// takes no keyboard focus and is hidden from screen readers, as the readout's description says the amount.
class AutoGainDot final : public juce::Component, public juce::SettableTooltipClient
{
public:
    AutoGainDot();

    void paint (juce::Graphics& g) override;

    static constexpr float diameter = 4.0f;
};

// The footer both views share, laid out as every plugin's footer is (the design system's Footer), with its sizes and gaps
// from staple::tokens::footer: Global Bypass at the far left (plugkit-ui's FooterBypass: the power button, showing Off
// while on, with "Bypassed" fading in beside it); then the Style selector (plugkit-ui's FooterSelector, as delay1's and
// eq1's: "Style", then the Style in a filled box with an upward chevron); in the Expanded View, after it, the
// Saturation and Gate selectors, Saturation Position ("Saturation", Before or After) and Gate Position ("Gate", Pre or
// Post), as every mode or type choice sits in the bottom bar (staple::mainPanel; Pat, 2026-12-13); at the right, in the Expanded View, the
// Advanced toggle (plugkit-ui's FooterAdvanced), which opens and closes that view's advanced rows, then the readouts:
// Processing Mode (ProcessingModeItem), Stereo (StereoItem), Saturation (SaturationItem) and Output (OutputItem); then
// the Full | Compact switch (plugkit-ui's ViewSwitch, where every plugin with a Compact view has it) and the UI Scale
// menu, in that order, which is Tab's order too. Each readout opens its
// popover (FooterItem). The selector moves right while "Bypassed" shows. Where the row leaves too little room for the
// Stereo and the Saturation readouts' widest texts, the Stereo readout shrinks to its label, "ST", and where that is not
// enough, the Saturation readout to "SAT" too. The Saturation readout shows in the Compact View alone (showPartsFor):
// the Expanded View has Saturation's controls in its own sections.
//
// The Style selector's box reads the Style. Its menu lists the offered Styles (PluginProcessor::offeredStyles) in
// Style's order, each with the Character it plays in brackets, "Drums (FET)", or alone where the Style is that
// Character, "FET"; a screen reader reads that item as its value. A pick chooses the Style
// (PluginProcessor::chooseStyle), so its defaults are written as one undo step; the selector never writes the Style
// parameter itself. Up and down don't step it, as each step would write a Style's defaults. It shows the Style
// parameter, so it follows an undo, a loaded Preset, a restored session and an A/B switch.
//
// The Output readout (outputReading) is at least footer::outputWidth wide, and wider as what it reads needs. While there
// is an Auto Gain amount to show (shownAutoGain: one that reads other than zero, with Global Bypass off), the Auto Gain
// dot (AutoGainDot) shows in the gap right of it; the dot's place is kept while it is hidden, so nothing moves. Both
// follow the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    Footer (PluginProcessor& processor, LevelHistory& history);
    ~Footer() override;

    void resized() override;

    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }
    OutputItem& output() { return outputItem; }
    ProcessingModeItem& processingMode() { return processingModeItem; }
    SaturationItem& saturation() { return saturationItem; }
    StereoItem& stereo() { return stereoItem; }
    AutoGainDot& autoGainDot() { return dot; }
    // The Advanced toggle, shown in the Expanded View alone; the editor answers its onToggle.
    plugkit::ui::FooterAdvanced& advancedToggle() { return advanced; }
    plugkit::ui::FooterBypass& globalBypass() { return bypass; }
    plugkit::ui::FooterSelector& styleSelector() { return style; }
    // Shown in the Expanded View alone (showPartsFor): the Compact View's Saturation popover holds Saturation Position.
    plugkit::ui::FooterSelector& saturationPositionSelector() { return saturationPosition; }
    plugkit::ui::FooterSelector& gatePositionSelector() { return gatePosition; }

    // The Full | Compact switch (plugkit-ui's ViewSwitch), just left of the UI Scale menu: Full is the Expanded View. A
    // pick sets the session's view, as the UI Scale menu's View section does, then calls the switch's onPicked, which
    // the editor answers; the switch follows the session's view on the editor's tick.
    plugkit::ui::ViewSwitch& views() { return viewSwitcher; }
    // The switch's segment for the view not shown: a click on it, or Space or Return, shows that view.
    juce::Button& viewSwitch() { return viewSwitcher.switcher().segment (processor.view() == View::compact ? 0 : 1); }
    // Shows the footer's pieces for the view shown: the Expanded View's Advanced toggle and selectors, or the Compact
    // View's Saturation readout.
    void showPartsFor (View shown);

private:
    void tick (double) override;

    PluginProcessor& processor;
    plugkit::ui::FooterBypass bypass;
    plugkit::ui::FooterSelector style, saturationPosition, gatePosition;
    ProcessingModeItem processingModeItem;
    plugkit::ui::FooterAdvanced advanced;
    StereoItem stereoItem;
    SaturationItem saturationItem;
    OutputItem outputItem;
    AutoGainDot dot;
    plugkit::ui::ViewSwitch viewSwitcher;
    plugkit::ui::UiScaleMenu uiScale;
};

} // namespace comp1
