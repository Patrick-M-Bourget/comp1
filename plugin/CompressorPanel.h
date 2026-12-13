#pragma once

#include "CompFollowAttachment.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <optional>

namespace comp1
{

// The Compressor's slide-out panel, the suite's (staple::SlideOutPanel, eq1's dynamics section), opened by the » beside
// Comp: Threshold as the fader at its left, over the Detection Level; at the column's top Detection Source (lit while
// External) and the held Detection Audition; the Follows Comp pill under them; and Ratio and Knee as its two small
// knobs ("R", "K"). Threshold and Ratio are attached on ADR 0004's terms (CompFollowAttachment): grabbing either while
// Comp Follow is on stops following, and while following they show the followed values; the pill turns Comp Follow on
// through followComp() and off through stopFollowingComp(), as the Shape section's did.
class CompressorPanel final : public juce::Component, private LevelHistory::Subscriber, private plugkit::ui::EditorTick::Client
{
public:
    CompressorPanel (PluginProcessor& processor, LevelHistory& history);
    ~CompressorPanel() override;

    staple::SlideOutPanel& panel() { return slideOut; }
    staple::ThresholdFader& threshold() { return slideOut.threshold(); }
    staple::Knob& ratio() { return slideOut.firstKnob(); }
    staple::Knob& knee() { return slideOut.secondKnob(); }
    staple::PillButton& compFollow() { return follows; }
    staple::IconButton& detectionSource() { return source; }
    staple::IconButton& detectionAudition() { return audition; }
    // Lets go of Detection Audition if this panel's button holds it.
    void letGoOfDetectionAudition();

    void resized() override;

private:
    void levelsRead (std::span<const LevelRecord> records) override;
    void tick (double) override;
    bool following() const;

    PluginProcessor& processor;
    LevelHistory& history;
    staple::SlideOutPanel slideOut;
    staple::IconButton source { "Detection Source", staple::Icon::detectionSource }, audition { "Detection Audition", staple::Icon::headphones };
    staple::PillButton follows;
    bool holdingAudition = false;
    double detectionLevel;
    std::optional<CompFollowAttachment> thresholdAttachment, ratioAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> kneeAttachment;
    std::unique_ptr<juce::ParameterAttachment> sourceAttachment;
};

} // namespace comp1
