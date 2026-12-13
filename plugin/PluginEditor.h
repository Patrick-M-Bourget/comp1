#pragma once

#include "CompactView.h"
#include "Display.h"
#include "Footer.h"
#include "GainReductionMeter.h"
#include "LevelHistory.h"
#include "MeterLabel.h"
#include "PluginProcessor.h"
#include "Sections.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/OutputMeter.h"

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
// The Expanded View's body, under the header: the display (Display: Level, Curve and Spectrum on its view switch) with
// two meters at its right edge, the compressor's Gain Reduction and the Output Meter, each labelled on one line under
// its bar (COMP, OUT; MeterLabel), the meters as tall as the display but for that line. The Gate shows on the display's
// Level view and its State Light, the Limiter on its Limit light. Under the display the sections, in the suite's
// readout look, on one grid of four columns: the front row, Compressor, Shape, Character and Gate, with the Show
// advanced pill at its right end; and while Show advanced is open (PluginProcessor::advancedOpen, saved with the
// session), a row of Compressor Detail, Saturation Detail and Gate Detail side by side, and under it the Detection
// section, each spanning all four. Each column is as wide as the widest it holds, and each section takes its columns'
// width (its controls from the left) and its own height, the Detection section's following its slide open or closed
// (DetectionSection), the display taking up what they give. The display takes whatever the window grows by, and the
// section rows its width. Stereo Placement and Stereo Link are in the footer's stereo popover (StereoItem), Lookahead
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
    LevelRing& detectionLevelRing() { return shape.detectionLevelRing(); }
    LevelRing& ceilingRing() { return footer.output().popover().section().ceilingRing(); }
    DetectionSection& detectionSection() { return detection; }
    // The Show advanced pill, at the front row's right end, and whether its row shows.
    staple::PillButton& showAdvancedPill() { return showAdvanced; }
    bool showsAdvanced() const { return advancedShown; }

    // The view shown, which follows the processor's View on the tick, as after a restore. The hidden view's
    // components are hidden; the Level and Gain Reduction Graph and the meters keep their subscriptions meanwhile.
    View shownView() const { return shown; }
    // How much taller than the Expanded View's own minimum the window must be for the display to keep
    // minimumDisplayHeight with the advanced rows (and the Detection section, open) under it: none with them hidden.
    // While it is more than none the window's minimum grows by it, and a smaller window grows to it.
    int extraMinimumHeight();
    static constexpr int minimumDisplayHeight = 240;
    // The Compact View's body under the shared header and footer (CompactView).
    CompactView& compactView() { return compactBody; }
    // The footer's switch between the views, the one showing.
    juce::Button& viewSwitch() { return footer.viewSwitch(); }

private:
    void layOutBody (juce::Rectangle<int> area) override;
    // The meters at the display's right, left to right, each with its label.
    std::array<std::pair<juce::Component*, MeterLabel*>, 2> labelledMeters();
    // One cell of the sections' grid: the columns it spans, first to last, and the sections it holds side by side,
    // left to right, the last taking what the others leave.
    struct GridCell
    {
        int first, last;
        std::vector<Section*> sections;
    };
    using GridRow = std::vector<GridCell>;
    static constexpr int gridColumns = 4;
    // The sections' grid, the one description that their layout, their height and Tab's order read: row by row, each
    // row's cells left to right in signal order.
    std::vector<GridRow> sectionGrid();
    // A row's sections, left to right.
    static std::vector<Section*> sectionsOf (const GridRow& row);
    // The section rows' height, together with the gap between them.
    int sectionRowsHeight();
    static constexpr int sectionGap = 12;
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
    // Shows the advanced rows as the processor holds them, laying the body out again when that changes.
    void followAdvanced();

    // Before every component that subscribes to it, so it outlives them.
    LevelHistory history;
    Display displaySlot;
    GainReductionMeter gainReduction = makeGainReductionMeter (history);
    plugkit::ui::OutputMeter outputMeter;
    MeterLabel compLabel { "Comp" }, outputLabel { "Out" };
    // The sections, left to right in signal order. Named "Sections", as a test finds it.
    juce::Component sections;
    CompressorSection compressor;
    ShapeSection shape;
    CharacterSection character;
    GateSection gate;
    staple::PillButton showAdvanced { "Show advanced" };
    CompressorDetailSection compressorDetail;
    SaturationDetailSection saturationDetail;
    GateDetailSection gateDetail;
    DetectionSection detection;
    bool advancedShown = false;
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
            editor.followAdvanced();
        }
        PluginEditor& editor;
    } viewFollower { *this };
};

} // namespace comp1
