#pragma once

#include "Controls.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "SectionPopover.h"

namespace comp1
{

// The Processing Mode popover's section, titled "Processing Mode": the Processing Mode chip (staple::ChoiceChip),
// reading "High Quality" or "Zero Latency"; under it the Lookahead knob; and under that the Oversampling chip,
// "Oversampling 4x", whose menu offers the factors at or under the cap and ticks the one in force (as the Processing
// Mode readout reads it). Tab walks them in that order. Lookahead and Oversampling are available only in High Quality:
// in Zero Latency they are disabled, not hidden, their values kept; Processing Mode is always available.
class ProcessingModeSection final : public ControlSection
{
public:
    explicit ProcessingModeSection (PluginProcessor& processor);

    int idealWidth() const override;
    int idealHeight() const override;
    void resized() override;

    // The gap between a chip and the knob, and a chip's height.
    static constexpr int chipGap = 12, chipHeight = staple::tokens::footer::itemHeight;

private:
    void follow() override;
    juce::Label latency;
    bool isControlEnabled (juce::Component& control) const override;

    PluginProcessor& processor;
    staple::ChoiceChip processingMode, oversampling;
    KnobControl* lookahead = nullptr;
    int chipWidth = 0;
};

// The Processing Mode popover the footer's Processing Mode readout opens (SectionPopover): the Processing Mode section
// (ProcessingModeSection). Opened from the keys, focus moves to Processing Mode.
using ProcessingModePopover = SectionPopover<ProcessingModeSection>;

// Keep the full accessible value even when the footer displays an abbreviation.
void updateProcessingMode (PluginProcessor&, plugkit::ui::FooterReadout&, bool narrow);

} // namespace comp1
