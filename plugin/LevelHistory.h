#pragma once

// The editor's one reader of the level history (PluginProcessor::readLevels), and a level as a meter shows it:
// plugkit's (plugkit/ui/LevelHistory.h), the code comp1 lifted there, over comp1's LevelRecord.

#include "PluginProcessor.h"
#include "learn/PreviewJob.h"
#include "learn/Apply.h"
#include <plugkit/RunGrid.h>
#include "plugkit/ui/LevelHistory.h"

namespace comp1
{

// One capture shared by Full and Compact. It lives only in this editor, on the
// message thread. It never consumes a second copy of the audio-thread queue.
class LevelHistory final : public plugkit::ui::LevelHistory<LevelRecord>
{
public:
    LevelHistory (juce::Component& editor, PluginProcessor& p)
        : plugkit::ui::LevelHistory<LevelRecord> (editor, p), processor (p), job (p.learnPreview) {}

    ~LevelHistory() override { job.cancel (generation); processor.learnCapture.reject (generation); }
    void toggleLearn();
    void applyPreview();
    void discardPreview() { finish ("Discarded. No changes."); }
    comp1::learn::Token previewToken() const { return generation; }
    const comp1::learn::Proposal* review() const
    {
        return proposal && current() ? &*proposal : nullptr;
    }
    bool canApply() const
    {
        return review() && decision && decision->rendered && ! proposal->changes.empty();
    }
    juce::String previewValue() const;
    bool computing() const { return job.owns (generation); }
    bool learning() const { return capturing; }
    double learnProgress() const { return capturing ? processor.learnCapture.fraction (generation) : 0.0; }
    bool waitingForSignal() const { return capturing && ! job.busy() && elapsed - lastProgressAt >= 0.5; }
    juce::String learnHelp (const Settings&) const;
    void tick (double seconds) override;

private:
    void finish (const char* message);
    PluginProcessor& processor;
    comp1::learn::PreviewJob& job;
    comp1::learn::ObservedRange observed;
   #if defined (COMP1_LEARN_TESTS)
    friend struct PendingPreviewTest;
    std::shared_future<void> testRelease; // unset except in the deterministic editor regression
   #endif
    comp1::learn::Token generation = 0;
    std::optional<comp1::learn::Decision> decision;
    bool current() const;
    std::optional<comp1::learn::Proposal> proposal;
    Settings original;
    juce::String result;
    int capturedChannels = 0;
    double lastFraction = 0, rate = 0, elapsed = 0, lastProgressAt = 0;
    bool capturing = false;
};
using ShownLevel = plugkit::ui::ShownLevel<LevelRecord>;

} // namespace comp1
