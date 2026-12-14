#pragma once

#include "CompFollowAttachment.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <optional>

namespace comp1
{

// The Compressor's slide-out panel, the suite's (staple::SlideOutPanel, eq1's dynamics section), opened by the » beside
// Comp: Threshold as the fader at its left, over the Detection Level; at the column's top Detection Source (lit while
// External) and the held Detection Audition; the Follow pill (Comp Follow) under them; and Ratio as its one small knob
// ("R") with Knee on its ring (staple::SlideOutPanel::Knobs::oneWithRing, a staple::ParameterRing). Threshold and Ratio are attached on ADR 0004's terms (CompFollowAttachment): grabbing either while
// Comp Follow is on stops following, and while following they show the followed values; the pill turns Comp Follow on
// through followComp() and off through stopFollowingComp().
//
// The panel itself (panel()) is placed by whatever holds it: the main panel's hero row (staple::HeroRow), which opens it
// beside Comp. This component holds its controls and their attachments, out of view, and follows the processor on the
// editor's tick while it is in the editor.
class CompressorPanel final : public juce::Component, private LevelHistory::Subscriber, private plugkit::ui::EditorTick::Client
{
public:
    CompressorPanel (PluginProcessor& processor, LevelHistory& history);
    ~CompressorPanel() override;

    staple::SlideOutPanel& panel() { return slideOut; }
    staple::ThresholdFader& threshold() { return slideOut.threshold(); }
    staple::Knob& ratio() { return slideOut.firstKnob(); }
    staple::ParameterRing& knee() { return *kneeRing; }
    staple::PillButton& compFollow() { return follows; }
    staple::IconButton& detectionSource() { return source; }
    staple::IconButton& detectionAudition() { return audition; }
    // Lets go of Detection Audition if this panel's button holds it.
    void letGoOfDetectionAudition();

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
    std::unique_ptr<staple::ParameterRing> kneeRing;
    std::unique_ptr<juce::ParameterAttachment> sourceAttachment;
};

} // namespace comp1
