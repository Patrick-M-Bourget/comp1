#pragma once

// The Expanded View's main panel: the controls used most, in one row on the bell slab that floats over the display's
// foot, laid out as the suite's main panel row (plugkit's staple::mainPanel, Pat's pick for limiter1 and comp1, Dec 13:
// side controls beside the main knobs, as eq1's Band panel holds its band). Mode choices such as Style stay in the
// footer (Pat, Dec 13), so the row has no left side:
//
// - First, Comp, Attack and Release as the main knobs (staple::HeroControl in a staple::HeroRow). The » beside
//   Comp's name slides the Compressor's panel open beside it (CompressorPanel: Threshold over the Detection Level, Ratio,
//   Knee, Comp Follow, Detection Source and Detection Audition), as eq1's » opens a Band's dynamics; Attack and Release
//   move aside as it slides, and so does the slab. Closing lets go of Detection Audition. Auto, Auto Release's pill, sits
//   under Release's name.
// - At the right, Colour and Drive as small knobs (staple::LabelledKnob), Saturation's power switch beside Drive's name;
//   Drive reads "Off", its name dimmed, while Saturation is off.
//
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
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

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
    staple::PillButton& autoReleaseButton() { return autoRelease; }
    CompressorPanel& compressorPanel() { return *panel; }
    // The » beside Comp's name.
    staple::IconButton& compressorOpener() { return *heroes.opener (comp); }
    bool isCompressorPanelOpen() const { return heroes.isPanelOpen (comp); }
    // Opens or closes the Compressor's panel, sliding there if animate.
    void showCompressorPanel (bool open, bool animate) { heroes.showPanel (comp, open, animate); }
    staple::LabelledKnob& colourKnob() { return colour; }
    staple::LabelledKnob& driveKnob() { return drive; }
    staple::IconButton& saturationSwitch() { return saturation; }

    // The row's width now (staple::mainPanel::rowWidth), which follows the Compressor's panel as it slides, and height.
    int idealWidth() const;
    int idealHeight() const;
    // Called as the width changes, each frame of the slide.
    std::function<void()> onWidthChange;
    // The hairlines between the sides and the main knobs, in this component's coordinates, for the slab to draw.
    const std::vector<juce::Rectangle<int>>& dividers() const { return lines; }

    void resized() override;

    // The right side's columns, Colour's and Drive's, and the room right of Drive's name for Saturation's switch.
    static constexpr int sideColumn = 64, switchRoom = 16;
    // Auto's line under Release's name.
    static constexpr int autoLine = staple::PillButton::compactHeight + 4;
    static constexpr float smallKnob = staple::tokens::knob::frequency;

private:
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);
    bool following() const;
    int rightWidth() const { return 2 * sideColumn + staple::mainPanel::heroGap + switchRoom; }

    PluginProcessor& processor;
    staple::HeroControl comp, attack, release;
    std::optional<CompFollowAttachment> compAttachment;
    juce::SliderParameterAttachment attackAttachment, releaseAttachment;
    staple::PillButton autoRelease { "Auto" };
    juce::ButtonParameterAttachment autoReleaseAttachment;
    // Holds the panel's controls and their attachments; its SlideOutPanel is the hero row's.
    std::unique_ptr<CompressorPanel> panel;
    staple::HeroRow heroes;
    staple::LabelledKnob colour, drive;
    staple::IconButton saturation;
    juce::ButtonParameterAttachment saturationAttachment;
    std::vector<juce::Rectangle<int>> lines;
    bool saturationShown = false;
};

} // namespace comp1
