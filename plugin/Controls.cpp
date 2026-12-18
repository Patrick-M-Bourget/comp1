#include "Controls.h"

#include "Parameters.h"
#include "plugkit/ui/eq/ShapeIcon.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <algorithm>
#include <cmath>

namespace comp1
{

namespace
{
namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;

} // namespace

namespace controls
{

juce::String spokenValue (const juce::RangedAudioParameter& parameter, double plain)
{
    const auto& id = parameter.getParameterID();
    if (id == parameters::ratioId)
        return plugkit::ui::valueText::ratio (plain);
    return plugkit::ui::accessibility::spokenValue (parameter, parameter.convertTo0to1 (static_cast<float> (plain)));
}

double valueFromText (const juce::RangedAudioParameter& parameter, const juce::String& text)
{
    const auto unit = parameter.getLabel();
    if (const auto parsed = staple::parseValue (text, unit))
        return *parsed;
    auto trimmed = text.trim();
    if (unit.isNotEmpty() && trimmed.endsWithIgnoreCase (unit))
        trimmed = trimmed.dropLastCharacters (unit.length()).trim();
    return parameter.convertFrom0to1 (parameter.getValueForText (trimmed));
}

juce::String readoutValue (const juce::RangedAudioParameter& parameter, double plain)
{
    namespace valueText = plugkit::ui::valueText;
    const auto unit = parameter.getLabel();
    if (parameter.getParameterID() == parameters::ratioId || ! std::isfinite (plain))
        return spokenValue (parameter, plain);
    if (unit == "dB")
        return valueText::signedDb (plain);
    if (unit == "ms")
    {
        // "10.0 ms" under 100 ms, then whole ms, then seconds to 2 decimals, as eq1's readouts read.
        return valueText::time (plain, { .belowTenMs = 1, .ms = plain < 100.0 ? 1 : 0, .s = 2, .fromTenS = 2 });
    }
    if (unit == "Hz")
        return valueText::frequency (plain);
    return spokenValue (parameter, plain);
}

void showRangeOf (juce::Slider& knob, const juce::RangedAudioParameter& parameter)
{
    // As SliderParameterAttachment sets a slider up, so the knob moves as an attached one does.
    const auto range = parameter.getNormalisableRange();
    juce::NormalisableRange<double> shown {
        range.start,
        range.end,
        [range] (double, double, double normalised) { return static_cast<double> (range.convertFrom0to1 (static_cast<float> (normalised))); },
        [range] (double, double, double plain) { return static_cast<double> (range.convertTo0to1 (static_cast<float> (plain))); },
        [range] (double, double, double plain) { return static_cast<double> (range.snapToLegalValue (static_cast<float> (plain))); }
    };
    shown.interval = range.interval;
    shown.skew = range.skew;
    shown.symmetricSkew = range.symmetricSkew;
    knob.setNormalisableRange (shown);
    knob.textFromValueFunction = [&parameter] (double plain) { return parameter.getText (parameter.convertTo0to1 (static_cast<float> (plain)), 0); };
    knob.setDoubleClickReturnValue (true, parameter.convertFrom0to1 (parameter.getDefaultValue()));
}

void describe (plugkit::ui::KeyboardSlider& knob, const juce::RangedAudioParameter& parameter)
{
    knob.setTitle (parameter.getName (100));
    if (parameter.getLabel() == "ms" || parameter.getLabel() == "Hz")
        staple::useUnitEntry (knob, parameter.getLabel());
    // As its Knob Readout shows it, in eq1's look, the same in both views.
    knob.spokenValue = [&parameter] (double plain) { return readoutValue (parameter, plain); };
    knob.valueFromTextFunction = [&parameter] (const juce::String& text) { return valueFromText (parameter, text); };
}

juce::Font labelFont() { return staple::font (size::fs2); }

void setUpKnob (staple::Knob& knob, juce::Label& label, const juce::String& text)
{
    knob.setLook (staple::Knob::Look::refined);
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (labelFont());
    // In eq1's look, as the suite's readouts are (plugkit's tokens::readout::label, from its next tag).
    label.setColour (juce::Label::textColourId, colour::text3);
    label.setInterceptsMouseClicks (false, false);
    // The knob is read by its title; its label would read the same name again.
    label.setAccessible (false);
    knob.setLabel (&label);
}

} // namespace controls

ControlSection::KnobControl::KnobControl (juce::RangedAudioParameter& p, float diameter, const juce::String& labelText)
    : parameter (p), knob (diameter, p.getName (100))
{
    controls::setUpKnob (knob, label, labelText);
    using plugkit::ui::eq::BandGlyph;
    if (p.paramID == parameters::detectionBandFrequencyId || p.paramID == parameters::detectionHighPassFrequencyId
        || p.paramID == parameters::detectionLowPassFrequencyId)
        setBandGlyph (knob, BandGlyph::frequency);
    else if (p.paramID == parameters::detectionBandQId)
        setBandGlyph (knob, BandGlyph::q);
    else if (p.paramID == parameters::detectionBandGainId)
    {
        knob.setBipolar (true);
        knob.setDecibelFace();
    }
    else if (p.paramID == parameters::detectionHighPassSlopeId)
        knob.setGlyph (staple::Icon::lowCut);
    else if (p.paramID == parameters::detectionLowPassSlopeId)
        knob.setGlyph (staple::Icon::highCut);
    else if (p.paramID == parameters::gateHoldId)
        knob.setGlyph (staple::Icon::lookahead);
    else if (p.paramID == parameters::gateThresholdId)
        knob.setGlyph (staple::Icon::duck);
    else if (p.paramID == parameters::gateAttackId)
        knob.setGlyph (staple::Icon::attack);
    else if (p.paramID == parameters::gateReleaseId)
        knob.setGlyph (staple::Icon::release);
    else if (p.paramID == parameters::rangeId)
        knob.setGlyph (staple::Icon::distance);
}

ControlSection::ControlSection (const juce::String& title, PluginProcessor& p)
    : Section (title), plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p)
{
}

ControlSection::~ControlSection() = default;

juce::RangedAudioParameter& ControlSection::parameter (const juce::String& id) { return parameters::parameterOf (processor.parameterState(), id); }

void ControlSection::setAvailability (std::function<bool()> available)
{
    availability = std::move (available);
    tick (0.0);
}

ControlSection::Column& ControlSection::columnFor (bool newColumn)
{
    if (newColumn || columns.empty() || columns.back().knob != nullptr)
        columns.emplace_back();
    return columns.back();
}

void ControlSection::addControl (juce::Component& control, int width, int height, bool newColumn)
{
    columnFor (newColumn).stack.push_back ({ &control, width, height });
    control.setExplicitFocusOrder (++focusOrder);
    addAndMakeVisible (control);
}

void ControlSection::addSelfPlaced (juce::Component& control)
{
    control.setExplicitFocusOrder (++focusOrder);
    addAndMakeVisible (control);
}

staple::ParameterRing& ControlSection::addRing (KnobControl& control, const juce::String& parameterId, const juce::String& hint)
{
    auto ring = std::make_unique<staple::ParameterRing> (control.knob, parameter (parameterId));
    ring->setStyle (staple::ParameterRing::Style::hairline);
    staple::setHelp (*ring, hint.isNotEmpty() ? hint : parameters::helpOf (parameterId), ring->getTitle());
    auto& added = *ring;
    control.ring = &added;
    control.ringed = true;
    addSelfPlaced (added);
    others.push_back (std::move (ring));
    resized();
    return added;
}

ControlSection::KnobControl& ControlSection::addKnob (const juce::String& parameterId, float diameter, const juce::String& labelText, Place place, bool attached)
{
    auto& control = *knobs.emplace_back (std::make_unique<KnobControl> (parameter (parameterId), diameter, labelText));
    if (attached)
        control.attachment = std::make_unique<juce::SliderParameterAttachment> (control.parameter, control.knob);
    else
        controls::showRangeOf (control.knob, control.parameter);
    controls::describe (control.knob, control.parameter);
    if (place == Place::ownColumn || columns.empty() || columns.back().knob != nullptr)
        columns.emplace_back();
    columns.back().knob = &control;
    // Its parameter's line in the help strip; a hint given later (useReadouts) replaces it.
    control.hint = parameters::helpOf (parameterId);
    staple::setHelp (control.knob, control.hint);
    control.knob.setExplicitFocusOrder (++focusOrder);
    addAndMakeVisible (control.knob);
    addAndMakeVisible (control.label);
    return control;
}

juce::ToggleButton& ControlSection::addToggle (const juce::String& parameterId, const juce::String& text, bool newColumn, bool attached)
{
    auto& p = parameter (parameterId);
    auto owned = std::make_unique<juce::ToggleButton> (text);
    auto& toggle = *owned;
    others.push_back (std::move (owned));
    toggle.setTitle (p.getName (100));
    toggle.setTooltip (p.getName (100));
    staple::setHelp (toggle, parameters::helpOf (parameterId), p.getName (100));
    if (attached)
        buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (p, toggle));
    addControl (toggle, staple::LookAndFeel::idealToggleWidth (text), toggleHeight, newColumn);
    return toggle;
}

staple::PillButton& ControlSection::addPill (const juce::String& parameterId, const juce::String& text, bool newColumn, bool attached)
{
    auto& p = parameter (parameterId);
    auto owned = std::make_unique<staple::PillButton> (text);
    auto& pill = *owned;
    others.push_back (std::move (owned));
    pill.setTitle (p.getName (100));
    staple::setHelp (pill, parameters::helpOf (parameterId), p.getName (100));
    pill.setTooltip (p.getName (100));
    pill.setClickingTogglesState (true);
    if (attached)
        buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (p, pill));
    addControl (pill, pill.idealWidth(), toggleHeight, newColumn);
    return pill;
}

staple::IconButton& ControlSection::addPower (const juce::String& parameterId, bool newColumn)
{
    auto& p = parameter (parameterId);
    auto owned = std::make_unique<staple::IconButton> (p.getName (100), staple::Icon::power);
    auto& power = *owned;
    others.push_back (std::move (owned));
    power.setTitle (p.getName (100));
    power.setTooltip (p.getName (100) + ": on or off");
    staple::setHelp (power, parameters::helpOf (parameterId), p.getName (100));
    power.setLitColour (staple::tokens::colour::curveMain);
    power.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (p, power));
    addControl (power, powerSize, powerSize, newColumn);
    return power;
}

juce::ComboBox& ControlSection::addChoice (const juce::String& parameterId, int width, bool newColumn)
{
    auto& p = parameter (parameterId);
    auto owned = std::make_unique<juce::ComboBox> (p.getName (100));
    auto& box = *owned;
    others.push_back (std::move (owned));
    box.addItemList (p.getAllValueStrings(), 1);
    box.setTitle (p.getName (100));
    box.setTooltip (p.getName (100));
    staple::setHelp (box, parameters::helpOf (parameterId), p.getName (100));
    choiceAttachments.push_back (std::make_unique<juce::ComboBoxParameterAttachment> (p, box));
    addControl (box, width, choiceHeight, newColumn);
    return box;
}

staple::EdgeSelector& ControlSection::addEdgeSelector (const juce::String& parameterId,
                                                       const std::vector<staple::Icon>& icons,
                                                       const std::vector<std::optional<staple::Icon>>& contexts,
                                                       bool newColumn)
{
    auto& p = parameter (parameterId);
    auto owned = std::make_unique<staple::EdgeSelector> (p.getName (100));
    auto& selector = *owned;
    others.push_back (std::move (owned));
    const auto choices = p.getAllValueStrings();
    jassert (static_cast<size_t> (choices.size()) == icons.size());
    for (int i = 0; i < choices.size(); ++i)
    {
        const auto index = static_cast<size_t> (i);
        selector.addItem (choices[i], i + 1, icons[index], std::nullopt, index < contexts.size() ? contexts[index] : std::nullopt);
    }
    selector.setTitle (p.getName (100));
    selector.setTooltip (p.getName (100));
    staple::setHelp (selector, parameters::helpOf (parameterId), p.getName (100));
    choiceAttachments.push_back (std::make_unique<juce::ComboBoxParameterAttachment> (p, selector));
    addControl (selector, edgeSelectorWidth, edgeSelectorHeight, newColumn);
    return selector;
}

void ControlSection::useReadouts()
{
    readouts = true;
    setCaptioned (true);
    for (auto& control : knobs)
    {
        // The label stays as the spot the Knob Readout covers, hidden, its name drawn by paint (staple::paintKnobName).
        // A section already showing its controls (the Detection section, open as its editor opens) would otherwise keep
        // it visible.
        control->label.setVisible (false);
        auto* c = control.get();
        control->knob.onLitChange = [this, c] { repaint (c->label.getBounds()); };
        control->knob.spokenValue = [this, c] (double plain) { return wordsOf (*c, plain).value; };
        if (control->hint.isNotEmpty())
            staple::setHelp (control->knob, control->hint);
    }
    shownLiveness = livenessNow();
    resized();
}

ControlSection::KnobWords ControlSection::wordsOf (const KnobControl& control, double plain) const
{
    return { controls::readoutValue (control.parameter, plain), control.knob.isEnabled() };
}

juce::String ControlSection::livenessNow() const
{
    juce::String all;
    for (const auto& control : knobs)
        all << (wordsOf (*control, control->knob.getValue()).live ? '1' : '0');
    return all;
}

int ControlSection::readoutWidth (const KnobControl& control) const
{
    return std::max ({ readoutColumn,
                       juce::roundToInt (control.knob.getDiameter()) + 2 * knobExtent (control) + knobSidePadding,
                       staple::textWidth (staple::readoutLabelFont(), control.label.getText()) + knobSidePadding });
}

int ControlSection::underFace() const
{
    return readouts ? staple::LabelledKnob::gap + staple::LabelledKnob::labelHeight : labelGap + labelHeight;
}

void ControlSection::paint (juce::Graphics& g)
{
    Section::paint (g);
    if (! readouts)
        return;
    for (const auto& control : knobs)
        if (control->knob.isVisible())
            staple::paintKnobName (g, { control->label.getText(), wordsOf (*control, control->knob.getValue()).live,
                                        staple::KnobName::Size::small, true, control->knob.isLit() }, control->label.getBounds());
}

void ControlSection::KnobControl::setRing (staple::Knob::RingHandler& handler)
{
    knob.setRing (&handler);
    ringed = true;
}

int ControlSection::knobExtent (const KnobControl& control)
{
    // Keep the advanced row on one baseline, including Threshold's outer lane.
    if (control.knob.getLook() == staple::Knob::Look::refined && (! control.ringed || control.ring != nullptr))
        return juce::roundToInt (staple::tokens::knob::refined::ringOffset + staple::tokens::knob::ringHitWidth / 2.0f);
    // A ParameterRing's lane, whole, so it stays inside the section and the label goes under it.
    if (control.ring != nullptr)
        return juce::roundToInt (staple::ParameterRing::offset + staple::ParameterRing::lane);
    return control.ringed ? juce::roundToInt (staple::tokens::knob::ringOffset + staple::tokens::knob::ringLane / 2.0f) : 0;
}

int ControlSection::columnWidth (const Column& column) const
{
    int width = 0;
    for (const auto& item : column.stack)
        width = std::max (width, item.width);
    if (column.knob != nullptr)
        width = std::max ({ width,
                            readouts ? readoutWidth (*column.knob) : minimumKnobColumn,
                            juce::roundToInt (column.knob->knob.getDiameter()) + 2 * knobExtent (*column.knob) + knobSidePadding });
    return width;
}

int ControlSection::stackHeight (const Column& column) const
{
    int height = 0;
    for (const auto& item : column.stack)
        height += item.height + rowGap;
    return height;
}

int ControlSection::knobTop() const
{
    int top = 0;
    for (const auto& column : columns)
        if (column.knob != nullptr)
            top = std::max (top, stackHeight (column) + knobExtent (*column.knob));
    return top;
}

int ControlSection::idealWidth() const
{
    int width = 0;
    for (const auto& column : columns)
        width += columnWidth (column) + columnGap;
    return std::max (titleWidth() + 2, width - columnGap);
}

int ControlSection::idealHeight() const
{
    int height = 0;
    const int top = knobTop();
    for (const auto& column : columns)
    {
        height = std::max (height, stackHeight (column));
        if (column.knob != nullptr)
            height = std::max (height,
                               top + juce::roundToInt (column.knob->knob.getDiameter()) + knobExtent (*column.knob) + underFace());
    }
    return titleHeight + dividerGap + height;
}

void ControlSection::resized()
{
    const auto area = controlArea();
    const int top = knobTop();
    int x = area.getX();
    if (columns.size() == 1)
        x += std::max (0, (area.getWidth() - columnWidth (columns.front())) / 2);
    for (const auto& column : columns)
    {
        const int width = columnWidth (column);
        int y = area.getY();
        if (! column.knob && column.stack.size() == 1 && column.stack.front().width == powerSize && column.stack.front().height == powerSize)
            y += (area.getHeight() - underFace() - powerSize) / 2;
        for (const auto& item : column.stack)
        {
            item.component->setBounds (x, y, std::min (width, item.width), item.height);
            y += item.height + rowGap;
        }
        if (auto* control = column.knob)
        {
            // The face at the top of the knobs' line, centred in the column; the knob's square takes in its shadow
            // and ring, which may reach over its neighbours: only its face and ring take the mouse.
            const int diameter = juce::roundToInt (control->knob.getDiameter());
            const int extent = knobExtent (*control);
            const juce::Point<int> centre { x + width / 2, area.getY() + top + diameter / 2 };
            const int side = control->knob.getIdealSize();
            control->knob.setBounds (juce::Rectangle<int> (side, side).withCentre (centre));
            if (control->ring != nullptr)
                control->ring->setBounds (control->knob.getBounds());
            if (readouts)
                control->label.setBounds (x, centre.y + diameter / 2 + extent + staple::LabelledKnob::gap, width, staple::LabelledKnob::labelHeight);
            else
                control->label.setBounds (x, centre.y + diameter / 2 + extent + labelGap, width, labelHeight);
        }
        x += width + columnGap;
    }
}

void ControlSection::tick (double)
{
    follow();
    const bool available = availability == nullptr || availability();
    for (auto* child : getChildren())
        if (const bool enabled = available && isControlEnabled (*child); child->isEnabled() != enabled)
            child->setEnabled (enabled);
    if (readouts)
        if (auto now = livenessNow(); now != shownLiveness)
        {
            shownLiveness = std::move (now);
            repaint();
        }
}

} // namespace comp1
