#include "HeroComp.h"

#include "Parameters.h"
#include "plugkit/ui/CompressorControls.h"

namespace comp1
{

HeroComp::HeroComp (ControlSection::KnobControl& c, PluginProcessor& p, LevelHistory& history)
    : plugkit::ui::EditorTick::Client (c.knob), comp (c), processor (p),
      ring (c.knob,
            parameters::parameterOf (p.parameterState(), parameters::thresholdId),
            history,
            LevelRing::detectionLevel(),
            LevelRing::aroundThreshold (c.knob, parameters::parameterOf (p.parameterState(), parameters::thresholdId), [&p] {
                return p.playedCurve().thresholdDb;
            })),
      arcColour (c.knob.getArcColour())
{
    auto& threshold = parameters::parameterOf (p.parameterState(), parameters::thresholdId);
    plugkit::ui::compressor::configureCompFace (comp.knob, [&p] {
        return parameters::isOn (*p.parameterState().getRawParameterValue (parameters::compFollowId));
    }, threshold);
    thresholdReading.emplace (threshold, [this] (float) { comp.knob.repaint(); });
    comp.setRing (ring.handler());
    follow();
}

HeroComp::~HeroComp()
{
    // Before the ring the knob draws goes.
    comp.knob.setRing (nullptr);
}

void HeroComp::tick (double) { follow(); }

void HeroComp::follow()
{
    const bool following = parameters::isOn (*processor.parameterState().getRawParameterValue (parameters::compFollowId));
    const auto colour = following ? arcColour : arcColour.withMultipliedAlpha (offArcAlpha);
    if (colour != comp.knob.getArcColour())
        comp.knob.setArcColour (colour);
}

} // namespace comp1
