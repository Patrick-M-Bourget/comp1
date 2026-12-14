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

// The Expanded View's advanced sections, in the suite's readout look (ControlSection::useReadouts), which show while
// the footer's Advanced has them open (PluginProcessor::advancedOpen): Compressor Detail, the Gate and
// Gate Detail side by side, and the Detection section under them. The controls used most are the main panel's
// (MainPanel.h), Threshold, Ratio and Comp Follow in its Compressor panel (CompressorPanel.h). Each host parameter has
// one control among them, or in the footer's popovers.

// Gate: the Gate's power switch over Gate Threshold, with Gate Range on its ring; Threshold reads "Off", dimmed, while
// the Gate is off.
class GateSection final : public ControlSection
{
public:
    explicit GateSection (PluginProcessor& processor);
    KnobWords wordsOf (const KnobControl& control, double plain) const override;

private:
    PluginProcessor& processor;
};

// Compressor Detail, under Show advanced: Range (Hold is on Release's ring, Knee in the Compressor's panel).
struct CompressorDetailSection final : ControlSection
{
    explicit CompressorDetailSection (PluginProcessor& processor);
};

// Gate Detail, under Show advanced: Gate Attack, Gate Hold and Gate Release (Gate Range is on Threshold's ring).
struct GateDetailSection final : ControlSection
{
    explicit GateDetailSection (PluginProcessor& processor);
};

// Saturation, the Saturation popover's (SaturationPopover), in both views: Saturation on/off and Saturation Position
// over Drive, in that order, which is Tab's order too.
struct SaturationSection final : ControlSection
{
    explicit SaturationSection (PluginProcessor& processor);
};

// Detection: Detection Source and the High-pass's on/off over its Frequency, then its Slope; the Low-pass's on/off over
// its Frequency, then its Slope; the Free band's on/off and Shape over its Frequency, then its Gain and Q; and last, in
// a column of its own, a held Detection Audition button (detectionAudition()). Held by mouse, or by Space while
// focused, it holds PluginProcessor::setDetectionAudition; it lets go on release, as the section closes, when the
// editor switches to the Compact View (letGoOfDetectionAudition) or closes, and follows a restore that let go of it.
//
// It opens and closes. Its title is a disclosure button titled "Detection" (disclosure()), drawn as the title with a
// chevron after it, pointing right while collapsed and down while open, whose value a screen reader reads as
// "collapsed" or "open"; a click, Return or Space on it toggles PluginProcessor::detectionOpen, which the section
// follows on the editor's tick, so a restore moves it too. A click slides it open or closed (a staple::Tween); a
// restore, or the editor opening, shows it at once. Collapsed, it is one strip: its title and, after the chevron, a
// summary of the Detection EQ (summary()); its controls are hidden, so Tab skips them. Closing lets go of Detection
// Audition, as the slide starts. Its width is the same either way, and its height (idealHeight) follows the slide:
// onHeightChange asks the editor to lay the rows out again, so the Expanded View's display takes what it gives up.
class DetectionSection final : public ControlSection
{
public:
    explicit DetectionSection (PluginProcessor& processor);
    ~DetectionSection() override;

    juce::Button& disclosure();
    staple::IconButton& detectionAudition() { return audition; }
    // Lets go of Detection Audition if this section's button holds it.
    void letGoOfDetectionAudition();
    // Open, or sliding open.
    bool isOpen() const { return slide.target() > 0.0f; }
    // "Internal · HP 80 Hz · LP off · Bell 2.0 kHz": the Detection Source, then the High-pass's, the Low-pass's and the
    // Free band's Frequency (the Free band's after its Shape), "off" for a band that is. Follows the parameters on the
    // editor's tick.
    const juce::String& summary() const { return shownSummary; }

    // Called as the height changes, each frame of the slide.
    std::function<void()> onHeightChange;

    int idealWidth() const override;
    int idealHeight() const override;
    void paint (juce::Graphics& g) override;
    void resized() override;

    // The disclosure's chevron: its side, and its gap after the title; the summary's gap after it.
    static constexpr int chevronSize = 10, chevronGap = 6, summaryGap = 12;
    // The Detection Audition button's side.
    static constexpr int auditionSize = 28;

private:
    class Disclosure;

    void follow() override;
    // Shows the section open or collapsed, sliding there if animate.
    void show (bool open, bool animate);
    // The controls under the title, which collapse hides.
    std::vector<juce::Component*> body();
    juce::String summaryOfParameters();
    void auditionStateChanged();

    PluginProcessor& processor;
    std::unique_ptr<Disclosure> disclosureButton;
    staple::IconButton audition { "Detection Audition", staple::Icon::headphones };
    bool holdingAudition = false;
    staple::Tween slide { staple::tokens::motion::dur3Ms, 0.0f };
    juce::String shownSummary;
};

// Stereo, the stereo popover's (StereoPopover), in both views: Stereo Placement and Stereo Link, available only on a
// stereo track: on a mono one both are disabled, their values kept.
struct StereoSection final : ControlSection
{
    explicit StereoSection (PluginProcessor& processor);
};

} // namespace comp1
