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

void bindCompWheel (staple::Knob& dial, PluginProcessor& processor, std::optional<CompFollowAttachment>& compAttachment, bool& followingShown)
{
    const bool macro = parameters::parameterOf (processor.parameterState(), parameters::compFollowId).getValue() >= 0.5f;
    if (compAttachment && (macro == followingShown || compAttachment->isEditing())) return;
    compAttachment.reset();
    followingShown = macro;
    auto& target = parameters::parameterOf (processor.parameterState(), macro ? parameters::compId : parameters::thresholdId);
    controls::showRangeOf (dial, target);
    dial.valueFromTextFunction = [&target] (const juce::String& text) { return controls::valueFromText (target, text); };
    staple::setHelp (dial, macro ? "Adjust threshold and ratio together for this style."
                                 : "Lower the threshold for more compression. Adjusting it leaves Auto.", "Comp");
    compAttachment.emplace (dial, target, processor.session().editHistory(), [&processor, macro] {
        if (! macro) processor.stopFollowingComp();
    }, [&processor, macro]() -> std::optional<double> {
        if (! macro && processor.autoThresholdOn()) return processor.effectiveThresholdDb();
        return std::nullopt;
    });
    dial.repaint();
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
