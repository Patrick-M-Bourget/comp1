#pragma once

#include "CompactView.h"
#include "Display.h"
#include "Footer.h"
#include "GainReductionMeter.h"
#include "LevelHistory.h"
#include "MainPanel.h"
#include "MeterLabel.h"
#include "plugkit/ui/PeakMeter.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <utility>
#include <vector>

namespace comp1
{

// comp1's editor, on plugkit's editor shell (EditorShell), which gives it its header, keys, UI Scale and window. It
// shows either view, the one the processor holds, each between the same header and footer (Footer), and each with its
// own window limits and size (PluginProcessor::windowOf, setView).
//
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);
    ~PluginEditor() override = default;

    plugkit::ui::PeakMeter& detectorMeter() { return keyMeter; }
    Display& display() { return displaySlot; }
    // The editor's one reader of the level history, which whatever shows levels over time subscribes to.
    LevelHistory& levelHistory() { return history; }
    GainReductionMeter& gainReductionMeter() { return gainReduction; }
    // The controls used most, on the slab over the display's foot.
    MainPanel& mainPanel() { return main; }
    // The view shown, which follows the processor's View on the tick, as after a restore.
    View shownView() const { return shown; }
    // Preserve a readable graph even while editing detector filters.
    int extraMinimumHeight();
    static constexpr int minimumDisplayHeight = 240;
    // The compact controls below the shared display.
    CompactView& compactView() { return compactBody; }
    // The footer's Full | Compact switch's segment for the view not shown (Footer::viewSwitch): a click shows that view.
    juce::Button& viewSwitch() { return footer.viewSwitch(); }

private:
    void layOutBody (juce::Rectangle<int> area) override;
    // The meters at the display's right, left to right, each with its label.
    std::array<std::pair<juce::Component*, MeterLabel*>, 2> labelledMeters();
    int slabHeight();
    juce::Rectangle<int> bodyArea;
    // The content's height outside the body (the header, the footer and the gaps and padding around them).
    int chromeHeight = 0;

    // Leaving Expanded View or Spectrum releases Detection Audition.
    void show (View view);
    // Holds the window to the shown view's limits at the UI Scale, and its size within them: after the shell applies
    // the Session's (the envelope of both views'), at open, after a UI Scale pick and on the tick.
    void applyViewWindow();
    void followView();
    // Before every component that subscribes to it, so it outlives them.
    LevelHistory history;
    void refreshReview();
    juce::Component review;
    juce::Label details;
    juce::TextButton apply { "Apply" }, dismiss { "Discard" };
    comp1::learn::Token shownProposal = 0;
    Display displaySlot;
    void updateInputMeter();
    plugkit::ui::PeakMeter inputMeter { history, { &LevelRecord::inputDb }, "Input", {} };
    plugkit::ui::PeakMeter keyMeter { history, { &LevelRecord::detectionLevelDb }, "Detector Level", {} };
    MeterLabel inputLabel { "IN" };
    GainReductionMeter gainReduction = makeGainReductionMeter (history);
    plugkit::ui::OutputMeter outputMeter;
    MeterLabel reductionLabel { "GR" }, outputLabel { "Out" };
    juce::Component sections;
    staple::ControlStrip slab;
    MainPanel main;
    Footer footer;
    CompactView compactBody;
    View shown = View::expanded;
    // Follows the processor's View on the editor's tick.
    struct ViewFollower final : plugkit::ui::EditorTick::Client
    {
        explicit ViewFollower (PluginEditor& e) : Client (e.compactBody), editor (e) {}
        void tick (double) override
        {
            editor.followView();
            editor.refreshReview();
        }
        PluginEditor& editor;
    } viewFollower { *this };
};

} // namespace comp1
