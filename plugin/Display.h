#pragma once

#include "CompFollowAttachment.h"
#include "LevelGraph.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "SpectrumDisplay.h"
#include "TimingResponseInset.h"
#include "TransferCurveInset.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/ThresholdLine.h"
#include "plugkit/ui/staple/controls/SegmentedSwitch.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <iterator>
#include <optional>
#include <span>

namespace comp1
{

// The Expanded View's display, one picture with three views: Level, Curve and Spectrum, picked on the suite's view
// switch (staple::SegmentedSwitch, as delay1's and reverb1's Trail and Field) in its top-left corner, and under it the
// chosen view:
//
// - **Level:** the Level and Gain Reduction Graph (LevelGraph), fed from the editor's level history, with the Threshold
//   Line on it (plugkit's ThresholdLine), dragged up and down to set Threshold. The line is attached as the Threshold
//   knob is, through a CompFollowAttachment (ADR 0004): a grab while Comp Follow is on turns it off first, in the same
//   undo step, and while following it shows the followed Threshold. It is titled "Threshold Line", so the knob stays the
//   one control titled "Threshold". While the Gate is on, its Gate Threshold shows as a dashed dyn-range line across the
//   graph, captioned "GATE −30.0 dB" at its right.
// - **Curve:** the Transfer Curve (TransferCurveInset, its Threshold and Ratio handles, Alt for Knee) and the Timing
//   Response (TimingResponseInset, its Attack and Release handles) side by side, as large as the view lets them be.
// - **Spectrum:** the Spectrum display (SpectrumDisplay), fed from the Engine's input and output taps.
//
// Right of the switch, the State Light (staple::paintStateLight, as every plugin's): "Compressing" in curve-main while
// the compressor's Gain Reduction is over stateThresholdDb, else "Gating" in dyn-range while the Gate's is, else
// "Listening" in text3, and "Bypassed" in text3 under Global Bypass, each held for stateHoldSeconds after it stops. At
// the top right, the Style's name in capitals (text3), as reverb1 names its Space; left of it, while the Limiter is on,
// the Limit light: "LIMIT" with a dot lit in dyn-range while the Limiter's Gain Reduction is over stateThresholdDb (held
// as the state is), else dim.
//
// Named "Display", and each view's content by its name, as a test finds them. The chosen view is the processor's
// (PluginProcessor::displayTab): a pick on the switch chooses it, and the display follows the processor's on the
// editor's tick, so it shows a restored session's.
class Display final : public juce::Component, private plugkit::ui::EditorTick::Client, private LevelHistory::Subscriber
{
public:
    Display (PluginProcessor& processor, LevelHistory& history);
    ~Display() override;

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;

    // What a view shows, laid out under the switch, visible while its view is chosen.
    juce::Component& tabContent (DisplayTab tab);
    DisplayTab shownTab() const { return shown; }
    // The view switch, a segment a view, left to right in displayTabs' order.
    staple::SegmentedSwitch& viewSwitch() { return views; }
    LevelGraph& levelGraph() { return level; }
    plugkit::ui::ThresholdLine& thresholdLine() { return line; }
    // What fills the Spectrum view.
    SpectrumDisplay& spectrumDisplay() { return spectrum; }
    // The Curve view's two graphs.
    TransferCurveInset& transferCurveInset() { return inset; }
    TimingResponseInset& timingResponseInset() { return timing; }

    // The State Light's word now; the Limit light: whether it shows, and whether it is lit.
    juce::String stateText() const { return state; }
    bool showsLimitLight() const { return limiterOn; }
    bool isLimitLit() const { return limiting; }

    static constexpr int switchGap = 16, contentGap = 6, curveGap = 12, lightWidth = 160, cornerRight = 8, limitWidth = 64;
    // A stage acting by more than this many dB lights the state; the word stays this long after it stops.
    static constexpr double stateThresholdDb = 0.5, stateHoldSeconds = 0.3;

private:
    void tick (double seconds) override;
    void levelsRead (std::span<const LevelRecord> records) override;
    // Shows tab as the chosen one, with its content.
    void show (DisplayTab tab);
    juce::Rectangle<float> topRow() const;
    juce::Rectangle<float> lightArea() const;
    juce::Rectangle<float> limitArea() const;

    // A display view's row in tabs: the view, its name on the switch, and what it shows.
    struct Tab
    {
        DisplayTab tab;
        const char* name;
        juce::Component& content;
    };

    PluginProcessor& processor;
    LevelHistory& levels;
    LevelGraph level;
    plugkit::ui::ThresholdLine line;
    std::optional<CompFollowAttachment> lineAttachment;
    DisplayTab shown = DisplayTab::level;
    // The Curve view: the two graphs side by side.
    juce::Component curve;
    TransferCurveInset inset;
    TimingResponseInset timing;
    SpectrumDisplay spectrum;
    // The views, left to right: a row for each of displayTabs, in its order, each at its tab's rowOf.
    std::array<Tab, std::size (displayTabs)> tabs { {
        { DisplayTab::level, "Level", level },
        { DisplayTab::curve, "Curve", curve },
        { DisplayTab::spectrum, "Spectrum", spectrum },
    } };
    staple::SegmentedSwitch views;

    // Seconds since each stage last acted, as the records read show it.
    double sinceCompressing = 1.0e9, sinceGating = 1.0e9, sinceLimiting = 1.0e9;
    bool compressingRead = false, gatingRead = false, limitingRead = false;
    juce::String state { "Listening" }, styleName;
    bool limiterOn = false, limiting = false, gateOn = false;
    double gateThresholdDb = 0.0;
};

} // namespace comp1
