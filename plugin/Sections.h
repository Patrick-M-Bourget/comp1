#pragma once

#include "CompFollowAttachment.h"
#include "CompressorPanel.h"
#include "Controls.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/FooterPopoverFrame.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Tween.h"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace comp1
{

// The Expanded View's sections after the Style's, in signal order. Each knob's diameter is one of the kit's three:
// Comp and Threshold large, the controls used most medium, the rest small. The Compact View's Comp is the kit's hero.
namespace knobSize
{
inline constexpr float hero = staple::tokens::knob::hero, large = staple::tokens::knob::gain, medium = staple::tokens::knob::frequency,
                       small = staple::tokens::knob::small;
}

// Comp's knob, diameter across (large unless given) and labelled "Comp", added to section where place puts it and
// attached through attachment, a CompFollowAttachment (ADR 0004): grabbing it while Comp Follow is off follows
// (followComp), with the edit that follows as one undo step. What the Compact View's Comp is.
ControlSection::KnobControl& addCompKnob (ControlSection& section,
                                          PluginProcessor& processor,
                                          std::optional<CompFollowAttachment>& attachment,
                                          ControlSection::Place place = ControlSection::Place::ownColumn,
                                          float diameter = knobSize::large);

// Saturation, the Saturation popover's (SaturationPopover), in both views: Saturation on/off and Saturation Position
// over Drive, in that order, which is Tab's order too.
struct SaturationSection final : ControlSection
{
    explicit SaturationSection (PluginProcessor& processor);

private:
    bool isControlEnabled (juce::Component& control) const override;
    juce::ToggleButton& power;
};

struct StereoSection final : ControlSection
{
    explicit StereoSection (PluginProcessor& processor);
};

} // namespace comp1
