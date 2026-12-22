#pragma once

#include "LearnAction.h"
#include "LevelRing.h"
#include "GainReductionMeter.h"
#include "ThresholdAttachment.h"
#include "plugkit/ui/staple/controls/HeroRow.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/PowerToggle.h"

namespace comp1
{

// Both layouts use the same bindings, live gain reduction lane and learn actions.
class MainPanel final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    MainPanel (PluginProcessor& processor, LevelHistory& history, bool compact = false);
    ~MainPanel() override;

    staple::HeroRow& heroRow() { return heroes; }
    staple::HeroControl& compControl() { return comp; }
    staple::HeroControl& attackControl() { return attack; }
    staple::HeroControl& releaseControl() { return release; }
    staple::HeroControl& ratioControl() { return ratio; }
    staple::IconButton& autoReleaseButton() { return autoRelease; }
    staple::ParameterRing& holdRing() { return *hold; }
    staple::ParameterRing& kneeRing() { return *knee; }
    staple::Knob& colourKnob() { return colour.knob(); }
    LevelRing& gainReductionRing() { return reduction; }

    int idealWidth() const;
    int idealHeight() const { return heroes.idealHeight(); }
    int wheelCentreX() const { return getWidth() / 2; }
    int wheelCentreY() const { return heroes.faceCentreY(); }
    void resized() override { heroes.setBounds (getLocalBounds()); }

private:
    void tick (double) override { learn->refresh(); }
    juce::RangedAudioParameter& parameter (const juce::String& id);
    PluginProcessor& processor;
    const bool compact;
    staple::HeroControl comp, attack, release, ratio, colour;
    // Local scale only. The meter reads 0–24 dB like the GR rail, independently of threshold travel.
    juce::AudioParameterFloat reductionScale { juce::ParameterID { "gr_scale", 1 }, "GR scale",
                                               juce::NormalisableRange<float> { 0.0f, static_cast<float> (GainReductionMeter::defaultScaleDb) }, 0.0f };
    LevelRing reduction;
    std::optional<LiveThresholdAttachment> threshold;
    std::optional<LearnAction> learn;
    std::optional<juce::ParameterAttachment> thresholdChanged;
    juce::SliderParameterAttachment ratioAttachment, releaseAttachment;
    std::optional<juce::SliderParameterAttachment> attackAttachment, colourAttachment;
    std::unique_ptr<staple::PowerToggleAttachment> colourPower;
    staple::IconButton autoRelease { "Auto Release", staple::Icon::automatic };
    juce::ButtonParameterAttachment autoReleaseAttachment;
    std::unique_ptr<staple::ParameterRing> knee, hold;
    staple::HeroRow heroes;
};

} // namespace comp1
