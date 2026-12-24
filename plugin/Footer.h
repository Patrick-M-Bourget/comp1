#pragma once

#include "LevelHistory.h"
#include "OutputPopover.h"
#include "PluginProcessor.h"
#include "plugkit/ui/PluginFooter.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/ViewSwitch.h"
#include "ProcessingModePopover.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace comp1
{

class Footer final : public plugkit::ui::PluginFooter
{
public:
    Footer (PluginProcessor& processor, LevelHistory& history);
    ~Footer() override;

    plugkit::ui::FooterSelector& keySelector() { return keySource; }
    plugkit::ui::FooterSelector& placementSelector() { return placement; }
    plugkit::ui::FooterSelector& characterSelector() { return character; }
    plugkit::ui::FooterReadout& processingMode() { return quality; }
    ProcessingModePopover& processingModePopover() { return qualityPanel; }
    // The view icon (plugkit-ui's ViewSwitch), just left of the UI Scale menu: Full is the Expanded View. A
    // pick sets the session's view, as the UI Scale menu's View section does, then calls the switch's onPicked, which
    // the editor answers; the switch follows the session's view on the editor's tick.
    plugkit::ui::ViewSwitch& views() { return PluginFooter::viewSwitch(); }
    // The shared view button: a click on it, or Space or Return, shows that view.
    juce::Button& viewSwitch() { return PluginFooter::viewSwitch(); }
private:
    void layoutItems (juce::Rectangle<int>) override;
    bool tickItems (const Reading& reading) override;

    PluginProcessor& processor;
    bool shortForms = false;
    plugkit::ui::FooterSelector keySource;
    plugkit::ui::FooterSelector placement, character;
    plugkit::ui::FooterReadout quality { "Processing Mode", {}, {} };
    ProcessingModePopover qualityPanel;
};

} // namespace comp1
