#pragma once

#include "LearnAction.h"

// The Full wheel edits Threshold unless Follow links it to the style macro.
// Ratio and its Knee ring stay visible in both modes.
#include "CompFollowAttachment.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/HeroRow.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>

namespace comp1
{

class MainPanel final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    MainPanel (PluginProcessor& processor, LevelHistory& history);
    ~MainPanel() override;

    staple::HeroRow& heroRow() { return heroes; }
    staple::HeroControl& compControl() { return comp; }
    staple::HeroControl& attackControl() { return attack; }
    staple::HeroControl& releaseControl() { return release; }
    staple::IconButton& autoReleaseButton() { return autoRelease; }
    // Hold on Release's ring, and Colour on Drive's.
    staple::ParameterRing& holdRing() { return *hold; }
    staple::ParameterRing& colourRing() { return *colour; }
    staple::HeroControl& ratioControl() { return ratio; }
    staple::ParameterRing& kneeRing() { return *knee; }
    staple::ParameterRing& rangeRing() { return *range; }
    staple::LabelledKnob& driveKnob() { return drive; }
    staple::IconButton& saturationSwitch() { return saturation; }

    int idealWidth() const;
    int idealHeight() const;
    int wheelCentreX() const;
    int wheelCentreY() const { return heroes.faceCentreY(); }
    void resized() override;

    // The right side's column, Drive's with its ring, and Saturation's switch at the upper right.
    static constexpr int sideColumn = staple::mainPanel::heroColumn + staple::mainPanel::heroGap;

private:
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);
    bool following() const;
    int timingWidth() const;
    void bindWheel();

    PluginProcessor& processor;
    staple::HeroControl comp, attack, release, ratio;
    std::optional<CompFollowAttachment> compAttachment, ratioAttachment;
    std::optional<LearnAction> learn;
    std::optional<juce::ParameterAttachment> followChanged, thresholdChanged;
    juce::SliderParameterAttachment attackAttachment, releaseAttachment;
    staple::IconButton autoRelease { "Auto Release", staple::Icon::automatic };
    juce::ButtonParameterAttachment autoReleaseAttachment;
    std::unique_ptr<staple::ParameterRing> knee, range;
    staple::HeroRow heroes;
    staple::LabelledKnob drive;
    staple::IconButton saturation;
    juce::ButtonParameterAttachment saturationAttachment;
    std::unique_ptr<staple::ParameterRing> hold, colour;
    std::unique_ptr<juce::ParameterAttachment> driveEnabled;
    bool followingShown = false;
};

} // namespace comp1
