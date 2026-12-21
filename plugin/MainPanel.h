#pragma once

#include "LearnAction.h"

// The expanded dynamics strip keeps timing left of Comp and Range and Drive
// on the right. The drawer exposes Threshold, Ratio and Knee. Release carries
// Hold on its ring and Auto Release at its upper right. Drive carries Colour
// on its ring with the saturation switch in the same corner.

// Each knob shows only its name under it; its value is in its Knob Readout, and what it does in the help strip
// (staple::setHelp). Comp is attached through a CompFollowAttachment (ADR 0004): grabbing it while Comp Follow is off
// follows (followComp), with the edit that follows as one undo step, and while Comp Follow is off its value reads
// "Manual". Tab walks the row left to right.

#include "CompFollowAttachment.h"
#include "CompressorPanel.h"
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
    CompressorPanel& compressorPanel() { return *panel; }
    // The » beside Comp's name.
    staple::IconButton& compressorOpener() { return *heroes.opener (comp); }
    bool isCompressorPanelOpen() const { return heroes.isPanelOpen (comp); }
    // Opens or closes the Compressor's panel, sliding there if animate.
    void showCompressorPanel (bool open, bool animate) { heroes.showPanel (comp, open, animate); }
    staple::LabelledKnob& driveKnob() { return drive; }
    staple::IconButton& saturationSwitch() { return saturation; }

    // The strip reserves room for the drawer as it opens, keeping Comp centred.
    int idealWidth() const;
    int idealHeight() const;
    int wheelCentreX() const;
    int wheelCentreY() const { return heroes.faceCentreY(); }
    // Called as the width changes, each frame of the slide.
    std::function<void()> onWidthChange;

    void resized() override;

    // The right side's column, Drive's with its ring, and Saturation's switch at the upper right.
    static constexpr int sideColumn = staple::mainPanel::heroColumn + staple::mainPanel::heroGap;

private:
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);
    bool following() const;
    int timingWidth() const;
    int drawerWidth() const;

    PluginProcessor& processor;
    staple::HeroControl comp, attack, release;
    std::optional<juce::ParameterAttachment> thresholdReading;
    std::optional<CompFollowAttachment> compAttachment;
    std::optional<LearnAction> learn;
    juce::SliderParameterAttachment attackAttachment, releaseAttachment;
    staple::IconButton autoRelease { "Auto Release", staple::Icon::automatic };
    juce::ButtonParameterAttachment autoReleaseAttachment;
    // Holds the panel's controls and their attachments; its SlideOutPanel is the hero row's.
    std::unique_ptr<CompressorPanel> panel;
    staple::HeroRow heroes;
    staple::LabelledKnob range, drive;
    staple::IconButton saturation;
    juce::ButtonParameterAttachment saturationAttachment;
    std::unique_ptr<staple::ParameterRing> hold, colour;
    std::unique_ptr<juce::ParameterAttachment> driveEnabled;
    bool followingShown = false;
};

} // namespace comp1
