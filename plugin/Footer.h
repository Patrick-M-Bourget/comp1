#pragma once

#include "LevelHistory.h"
#include "OutputPopover.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/PluginFooter.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/Session.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/ViewSwitch.h"
#include "ProcessingModePopover.h"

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

class Footer final : public plugkit::ui::PluginFooter
{
public:
    Footer (PluginProcessor& processor, LevelHistory& history);
    ~Footer() override;

    plugkit::ui::FooterSelector& keySelector() { return keySource; }
    plugkit::ui::FooterSelector& placementSelector() { return placement; }
    plugkit::ui::FooterSelector& characterSelector() { return character; }
    ProcessingModeItem& processingMode() { return processingModeItem; }
    AutoGainDot& autoGainDot() { return dot; }
    // The view icon (plugkit-ui's ViewSwitch), just left of the UI Scale menu: Full is the Expanded View. A
    // pick sets the session's view, as the UI Scale menu's View section does, then calls the switch's onPicked, which
    // the editor answers; the switch follows the session's view on the editor's tick.
    plugkit::ui::ViewSwitch& views() { return PluginFooter::viewSwitch(); }
    // The shared view button: a click on it, or Space or Return, shows that view.
    juce::Button& viewSwitch() { return PluginFooter::viewSwitch(); }
private:
    void paintOverChildren (juce::Graphics&) override;
    bool tickItems (const Reading& reading) override;
    void layoutItems (juce::Rectangle<int> row) override;

    PluginProcessor& processor;
    plugkit::ui::FooterSelector keySource;
    plugkit::ui::FooterSelector placement, character;
    ProcessingModeItem processingModeItem;
    AutoGainDot dot;
};

} // namespace comp1
