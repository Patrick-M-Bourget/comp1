#pragma once

#include "PluginProcessor.h"
#include "Section.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/staple/Icons.h"
#include "plugkit/ui/staple/controls/EdgeSelector.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace comp1
{

namespace controls
{
// A host parameter's value as a screen reader reads it and a knob's tooltip shows it: plugkit's spokenValue
// (accessibility::spokenValue), in comp1's own units where it has them: Ratio as "4:1", "4.5:1" and "∞:1", Ceiling
// as "−3.00 dBFS". Dry's and Wet's bottom is the parameter's own "Off".
juce::String spokenValue (const juce::RangedAudioParameter& parameter, double plain);

// A value typed for parameter, as the user types it or a screen reader sets it: in its unit, as staple::parseValue
// reads it ("−3 dBFS", "4:1", "250 ms", "1.2k"), else the parameter's own text ("∞", "Off"), with the unit it is read
// with taken off ("∞:1").
double valueFromText (const juce::RangedAudioParameter& parameter, const juce::String& text);

// Sets knob up to show parameter: its range, its text, and its default for a double-click, as JUCE's
// SliderParameterAttachment does, for a knob the editor writes the parameter from itself (CompFollowAttachment).
void showRangeOf (juce::Slider& knob, const juce::RangedAudioParameter& parameter);

// Titles knob with parameter's name, and has it read, show and take typed values in comp1's units (above).
void describe (staple::Knob& knob, const juce::RangedAudioParameter& parameter);

// A host parameter's value as a knob's readout shows it, in eq1's look: dB signed to a tenth ("−18.0 dB"), times in
// ms to a tenth under 100 ms and whole from there ("12.5 ms", "250 ms"), in s to two decimals from 1 s ("1.20 s"),
// Frequencies as plugkit writes them; anything else as a screen reader reads it (spokenValue: "4:1", "100%").
juce::String readoutValue (const juce::RangedAudioParameter& parameter, double plain);

// The font of a knob's label.
juce::Font labelFont();
// Gives knob a section's look, its arc in curveMain, and label, saying text, a knob label's: centred in labelFont,
// in text2, letting the mouse through to the knob, and silent to a screen reader, which reads the knob's title.
void setUpKnob (staple::Knob& knob, juce::Label& label, const juce::String& text);
} // namespace controls

// A section of controls (Section), in either view: its controls in columns, left to right in the order
// they are added, which is Tab's order too. A column holds a knob with its label under its face, or a stack of small
// controls (toggles, choices, Edge selectors), or a stack with a knob under it. The knobs of a section sit on one
// line, under the tallest stack over a knob. Each control is titled with its host parameter's name, and attached to
// it unless the section writes it itself.
//
// While the section isn't available (setAvailability), its controls are disabled: dimmed, their values kept, and
// skipped by Tab. The section follows it on the editor's tick.
class ControlSection : public Section, private plugkit::ui::EditorTick::Client
{
public:
    // A knob and its label: the label is the knob's name within its section ("Range" in the Gate's).
    struct KnobControl
    {
        KnobControl (juce::RangedAudioParameter& parameter, float diameter, const juce::String& labelText);

        juce::RangedAudioParameter& parameter;
        staple::Knob knob;
        juce::Label label;
        std::unique_ptr<juce::SliderParameterAttachment> attachment;
        bool ringed = false;
        // In the readout look: the line under its value, and whether its value is drawn a step up, as a hero's.
        juce::String hint;
        bool hero = false;

        // Gives the knob's lane, outside its face, to handler, and puts the label under it.
        void setRing (staple::Knob::RingHandler& handler);
    };

    ControlSection (const juce::String& title, PluginProcessor& processor);
    ~ControlSection() override;

    // Puts the section in the suite's readout look (eq1's, as plugkit's LabelledKnob draws it): its title a caption
    // (Section::setCaptioned), and each knob's words drawn with staple::paintKnobReadout, its name over its face and its
    // value, with its hint under it, beneath, followed on the tick. The Expanded View's sections are in it.
    void useReadouts();
    bool usesReadouts() const { return readouts; }
    // The section's knobs, in the order added.
    const std::vector<std::unique_ptr<KnobControl>>& knobControls() const { return knobs; }
    // What a knob's readout says now: its label, its value as a screen reader reads it (controls::spokenValue), its
    // hint, lit while the knob is enabled. A section that says more overrides it (comp1's Comp reads "Manual").
    virtual staple::KnobReadout readoutOf (const KnobControl& control) const;

    // Whether the controls are enabled, read on the tick; always, unless set.
    void setAvailability (std::function<bool()> available);
    // Follows the processor now, as on the editor's tick: what the section shows beyond its attachments, and which of
    // its controls are enabled.
    void followProcessor() { tick (0.0); }

    // Where a knob goes: in a column of its own, or under the stack of the column being filled.
    enum class Place
    {
        ownColumn,
        underStack
    };
    // A knob of diameter, attached unless attached is false.
    KnobControl& addKnob (const juce::String& parameterId, float diameter, const juce::String& label, Place place = Place::ownColumn, bool attached = true);
    // An on/off parameter's toggle, labelled text, stacked in the column being filled, or starting a new one.
    juce::ToggleButton& addToggle (const juce::String& parameterId, const juce::String& text, bool newColumn, bool attached = true);
    // An on/off parameter's pill (staple::PillButton) saying text, titled with the parameter's name.
    staple::PillButton& addPill (const juce::String& parameterId, const juce::String& text, bool newColumn, bool attached = true);
    // An on/off parameter's power switch (staple::IconButton with the power icon), titled with its name.
    staple::IconButton& addPower (const juce::String& parameterId, bool newColumn);
    // A choice parameter's ComboBox, width wide, listing its choices.
    juce::ComboBox& addChoice (const juce::String& parameterId, int width, bool newColumn);
    // A choice parameter's Edge selector, an icon for each of its choices in order, and a context icon for each
    // (drawn under it at 30 %) where given.
    staple::EdgeSelector& addEdgeSelector (const juce::String& parameterId,
                                           const std::vector<staple::Icon>& icons,
                                           const std::vector<std::optional<staple::Icon>>& contexts,
                                           bool newColumn);

    int idealWidth() const override;
    int idealHeight() const override;

    void resized() override;
    void paint (juce::Graphics& g) override;

    // The readout look's lines: the name over the face, the value and the hint under it (LabelledKnob's), and the
    // least a knob's column is, so its words fit.
    static constexpr int readoutLabelHeight = staple::LabelledKnob::labelHeight, readoutValueHeight = staple::LabelledKnob::valueHeight,
                         readoutHintHeight = staple::LabelledKnob::hintHeight, readoutGap = staple::LabelledKnob::gap, readoutColumn = 84;
    static constexpr int columnGap = 8, rowGap = 4, labelHeight = 14, labelGap = 2, toggleHeight = 22, choiceHeight = 24;
    static constexpr int edgeSelectorWidth = 104, powerSize = 24, edgeSelectorHeight = 34, minimumKnobColumn = 50, knobSidePadding = 14;

protected:
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // A control the section places itself, outside the columns: added, enabled with the others, and next in Tab's order.
    void addSelfPlaced (juce::Component& control);
    // The width at the right of the columns that the section places something in itself, which spreading the columns
    // leaves alone; by default, none.
    virtual int reservedRight() const { return 0; }
    // Called on the editor's tick, before the availability is shown: what a section that shows more follows.
    virtual void follow() {}
    // Whether control is enabled while the section is available; by default, always.
    virtual bool isControlEnabled (juce::Component& control) const
    {
        juce::ignoreUnused (control);
        return true;
    }

private:
    void tick (double seconds) override;

    struct Item
    {
        juce::Component* component;
        int width, height;
    };
    struct Column
    {
        std::vector<Item> stack;
        KnobControl* knob = nullptr;
    };
    Column& columnFor (bool newColumn);
    void addControl (juce::Component& control, int width, int height, bool newColumn);
    int columnWidth (const Column& column) const;
    int stackHeight (const Column& column) const;
    // How far the knobs' faces sit under the control area's top: under the tallest stack over a knob.
    int knobTop() const;
    static int knobExtent (const KnobControl& control);
    // The readout look's column for a knob: wide enough for its face and its words.
    int readoutWidth (const KnobControl& control) const;
    // The readout look's height over a knob's face and under it.
    int overFace() const;
    int underFace() const;
    // What every knob's readout says, to repaint when it changes.
    juce::String readoutsNow() const;

    PluginProcessor& processor;
    std::function<bool()> availability;
    std::vector<std::unique_ptr<KnobControl>> knobs;
    std::vector<std::unique_ptr<juce::Component>> others;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> choiceAttachments;
    std::vector<Column> columns;
    int focusOrder = 0;
    bool readouts = false;
    juce::String shownReadouts;
};

} // namespace comp1
