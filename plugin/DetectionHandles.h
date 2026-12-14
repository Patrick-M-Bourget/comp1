#pragma once

#include "InsetEdit.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/display/DisplayGeometry.h"
#include "plugkit/ui/staple/controls/DragHandle.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace comp1
{

// The Detection EQ's handles on the Spectrum display (#307): its bands set where you see them, as eq1's Band handles are.
//
// - **Detection High-Pass and Detection Low-Pass:** a handle each on the display's 0 dB line at its Frequency, dragged
//   left and right.
// - **Detection Free Band:** a handle at its Frequency, across, and its Gain, up and down on +/- 30 dB (the Gain's range)
//   about the display's middle: a drag sets both; Alt held, an up and down drag sets its Q instead (up narrows it), as
//   does the mouse wheel over it.
// - **Looks:** the control handle (staple::handles), dimmed to its off look while its band is off; a drag still sets an
//   off band, as its knobs do. A handle hovered or dragged shows its readout card: the band and its value(s).
// - **Edits:** a drag, its Frequency and Gain together, is one undo step; Shift drags finely, as on the insets
//   (InsetEdit); each wheel move over the Free band is one step.
// - **Follows** the parameters on the editor's tick, so a knob, the host or undo moves the handles.
//
// The bands' knobs stay in the Detection section, for typing, the keyboard and the screen reader: the handles are
// hidden from it, and take no focus. Only the handles take the mouse: a press beside one passes through.
class DetectionHandles final : public juce::Component, private staple::DragHandle::Owner, private plugkit::ui::EditorTick::Client
{
public:
    enum class Band
    {
        highPass,
        freeBand,
        lowPass
    };

    explicit DetectionHandles (PluginProcessor& processor);
    ~DetectionHandles() override;

    staple::DragHandle& handle (Band band) { return *handles[static_cast<std::size_t> (band)]; }
    // Where a band's handle is centred, in this component.
    juce::Point<float> centreOf (Band band) const { return handles[static_cast<std::size_t> (band)]->centre; }
    // The display's Frequency scale across, and the Free band's Gain up and down over its range.
    plugkit::ui::display::DisplayGeometry geometry() const;

    // The readout card shown now: the hovered or dragged band's.
    struct Readout
    {
        juce::String title, value;
        Band at;
    };
    std::optional<Readout> readout() const;

    // The Free band's handle's radius, and the circle a press takes it in.
    static constexpr float radius = 7.0f, hitRadius = 12.0f;

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    enum class Setting
    {
        frequency, // with the Free band's Gain
        q
    };
    struct Drag
    {
        Band band;
        Setting setting;
        juce::Point<float> from; // the handle's centre when anchored
        double fromQ = 0.0;      // Q's travel when anchored
        juce::Point<float> offset;
    };

    Band whichIs (const staple::DragHandle& handle) const;
    juce::RangedAudioParameter& onOf (Band band) const;
    juce::RangedAudioParameter& frequencyOf (Band band) const;
    bool isOn (Band band) const;
    void layOutHandles();
    void anchorAt (const juce::MouseEvent& e);
    // Sets parameter to value (plain), opening its gesture inside the edit's transaction if it isn't yet.
    void set (juce::RangedAudioParameter& parameter, double value);
    void beginEdit();
    void endEdit();

    // DragHandle::Owner
    staple::handles::Look lookOf (const staple::DragHandle& handle) const override;
    void grab (staple::DragHandle& handle, const juce::MouseEvent& e) override;
    void dragTo (const juce::MouseEvent& e) override;
    void letGo() override;
    void altChanged (staple::DragHandle&) override { repaint(); }

    // EditorTick::Client
    void tick (double seconds) override;

    PluginProcessor& processor;
    juce::RangedAudioParameter &highPassOn, &highPassFrequency, &lowPassOn, &lowPassFrequency, &bandOn, &bandFrequency, &bandGain, &bandQ;
    std::array<std::unique_ptr<staple::DragHandle>, 3> handles;
    std::optional<Drag> drag;
    InsetEdit edits;
    bool editOpen = false;
    std::vector<juce::RangedAudioParameter*> gestures; // open inside the edit
    std::array<float, 8> followed {};                  // the parameters as last laid out
};

} // namespace comp1
