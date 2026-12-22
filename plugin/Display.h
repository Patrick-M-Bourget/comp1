#pragma once

#include "ThresholdAttachment.h"
#include "LevelGraph.h"
#include "plugkit/ui/FooterSelector.h"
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

class Display final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    Display (PluginProcessor& processor, LevelHistory& history);
    ~Display() override;

    void paintOverChildren (juce::Graphics&) override;
    void resized() override;


    // What a view shows, laid out under the switch, visible while its view is chosen.
    juce::Component& tabContent (DisplayTab tab);
    std::function<void()> onTabChanged;
    void setCompact (bool enabled);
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

    plugkit::ui::FooterSelector& keySelector() { return keySource; }
    plugkit::ui::FooterSelector& placementSelector() { return placement; }
    plugkit::ui::FooterSelector& characterSelector() { return character; }
    static constexpr int contentGap = 6, curveGap = 12;

private:
    void tick (double seconds) override;
    // Shows tab as the chosen one, with its content.
    void show (DisplayTab tab);

    // A display view's row in tabs: the view, its name on the switch, and what it shows.
    struct Tab
    {
        DisplayTab tab;
        const char* name;
        juce::Component& content;
    };

    PluginProcessor& processor;
    LevelGraph level;
    plugkit::ui::ThresholdLine line;
    std::optional<LiveThresholdAttachment> lineAttachment;
    bool compact = false;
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
        { DisplayTab::spectrum, "Detector", spectrum },
    } };
    staple::SegmentedSwitch views;

    plugkit::ui::FooterSelector keySource, placement, character;
};

} // namespace comp1
