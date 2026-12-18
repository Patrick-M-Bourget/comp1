#pragma once

#include "CompactView.h"
#include "Display.h"
#include "Footer.h"
#include "GainReductionMeter.h"
#include "LevelHistory.h"
#include "MainPanel.h"
#include "MeterLabel.h"
#include "PluginProcessor.h"
#include "Sections.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"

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
// The Expanded View's body, under the header, laid out as eq1's, gate1's and limiter1's are (plugkit's design system,
// "The window, in every plugin"): the display (Display: Level, Curve and Spectrum on its view switch) fills the body,
// with two meters at its right edge, the compressor's Gain Reduction and the Output Meter, each labelled on one line
// under its bar (COMP, OUT; MeterLabel). The Gate shows on the display's Level view and its State Light, the Limiter on
// its Limit light. The controls sit on a bell slab (plugkit's ControlSlab) floating over the display's foot, centred
// under the display. The slab widens for the Comp drawer and keeps its knob baseline when Detection opens.
//
// One row holds compression, drive and gate timing. Detection opens directly above it.
// Stereo Placement and Stereo Link are in the footer's stereo popover (StereoItem), Lookahead
// and Oversampling in its Processing Mode popover (ProcessingModePopover), Output Gain, Ceiling, Dry, Wet, Auto Gain and
// the Limiter in its Output popover.
//
// The Compact View's body is CompactView, after the header in Tab's order.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);
    ~PluginEditor() override;

    Display& display() { return displaySlot; }
    // The editor's one reader of the level history, which whatever shows levels over time subscribes to.
    LevelHistory& levelHistory() { return history; }
    GainReductionMeter& gainReductionMeter() { return gainReduction; }
    staple::LevelRing& ceilingRing() { return *footer.outputPopover().ceilingRing(); }
    DetectionSection& detectionSection() { return detection; }
    // The controls used most, on the slab over the display's foot.
    MainPanel& mainPanel() { return main; }
    // The view shown, which follows the processor's View on the tick, as after a restore. The hidden view's
    // components are hidden; the Level and Gain Reduction Graph and the meters keep their subscriptions meanwhile.
    View shownView() const { return shown; }
    // Preserve a readable graph even while editing detector filters.
    int extraMinimumHeight();
    static constexpr int minimumDisplayHeight = 240;
    // The Compact View's body under the shared header and footer (CompactView).
    CompactView& compactView() { return compactBody; }
    // The footer's Full | Compact switch's segment for the view not shown (Footer::viewSwitch): a click shows that view.
    juce::Button& viewSwitch() { return footer.viewSwitch(); }

private:
    void layOutBody (juce::Rectangle<int> area) override;
    // The meters at the display's right, left to right, each with its label.
    std::array<std::pair<juce::Component*, MeterLabel*>, 2> labelledMeters();
    int slabHeight();
    // The area last laid out, for laying it out again as the Detection section slides.
    juce::Rectangle<int> bodyArea;
    // The content's height outside the body (the header, the footer and the gaps and padding around them).
    int chromeHeight = 0;

    // Shows view, hiding the other's components: leaving the Expanded View lets go of Detection Audition, as collapsing
    // the Detection section does.
    void show (View view);
    // Holds the window to the shown view's limits at the UI Scale, and its size within them: after the shell applies
    // the Session's (the envelope of both views'), at open, after a UI Scale pick and on the tick.
    void applyViewWindow();
    void followView();
    // Before every component that subscribes to it, so it outlives them.
    LevelHistory history;
    Display displaySlot;
    GainReductionMeter gainReduction = makeGainReductionMeter (history);
    plugkit::ui::OutputMeter outputMeter;
    MeterLabel compLabel { "Comp" }, outputLabel { "Out" };
    // The slab and what sits on it: the main panel, gate and detector. Named "Sections", as a test finds it.
    juce::Component sections;
    // The slab, a bell floating over the display's foot, as limiter1's and gate1's (plugkit's shared ControlSlab).
    staple::ControlSlab slab { staple::ControlSlab::Shape::bell };
    MainPanel main;
    GateSection gate;
    DetectionSection detection;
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
        }
        PluginEditor& editor;
    } viewFollower { *this };
};

} // namespace comp1
