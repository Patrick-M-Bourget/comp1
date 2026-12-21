#include "Sections.h"
#include "plugkit/ui/DetectorActions.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/GateControls.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Icons.h"
#include "plugkit/ui/staple/Tokens.h"

#include <cmath>

namespace comp1
{

namespace
{
using Place = ControlSection::Place;

} // namespace

ControlSection::KnobControl& addCompKnob (ControlSection& section, PluginProcessor& processor, std::optional<CompFollowAttachment>& attachment, Place place, float diameter)
{
    auto& comp = section.addKnob (parameters::compId, diameter, "Comp", place, false);
    attachment.emplace (comp.knob, comp.parameter, processor.session().editHistory(), [&processor] { processor.followComp(); });
    return comp;
}

SaturationSection::SaturationSection (PluginProcessor& p) : ControlSection ("Saturation", p),
    power (addToggle (parameters::saturationId, "Saturation", true))
{
    addChoice (parameters::saturationPositionId, 84, false);
    addKnob (parameters::driveId, knobSize::medium, "Drive", Place::underStack);
    power.onStateChange = [this] { followProcessor(); };
    followProcessor();
}

bool SaturationSection::isControlEnabled (juce::Component& control) const
{
    const auto& drive = *knobControls().front();
    return power.getToggleState() || (&control != &drive.knob && &control != &drive.label);
}

StereoSection::StereoSection (PluginProcessor& p) : ControlSection ("Stereo", p)
{
    using staple::Icon;
    // Mid and Side drawn over the whole stereo image, the part they leave unprocessed at 30 %.
    addEdgeSelector (parameters::stereoPlacementId,
                     { Icon::placementStereo, Icon::placementMid, Icon::placementSide },
                     { std::nullopt, Icon::placementStereo, Icon::placementStereo },
                     true);
    addKnob (parameters::stereoLinkId, knobSize::medium, "Stereo Link");
    setAvailability ([&p] { return p.isStereoPlacementAvailable() && p.isStereoLinkAvailable(); });
}

} // namespace comp1
