#include "CompactView.h"
#include "plugkit/ui/staple/controls/MainPanelRow.h"
#include "plugkit/ui/staple/controls/Wheel.h"

#include "Parameters.h"
#include "plugkit/ui/staple/controls/ParseValue.h"
#include "plugkit/ui/eq/ShapeIcon.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "Sections.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace layout = staple::tokens::layout;

namespace
{
bool isOnOff (const juce::RangedAudioParameter& parameter) { return dynamic_cast<const juce::AudioParameterBool*> (&parameter) != nullptr; }

int diameterOf (float knobSize) { return juce::roundToInt (knobSize); }

// Share Full's side knob axis and label baseline, including smaller companions.
void place (staple::Knob& knob, juce::Label& label, juce::Rectangle<int> area)
{
    const auto caption = area.removeFromBottom (staple::LabelledKnob::labelHeight);
    const juce::Point<int> centre { area.getCentreX(), caption.getY() - staple::mainPanel::wheelSideCentreToLabel };
    knob.setBounds (juce::Rectangle<int> (knob.getIdealSize(), knob.getIdealSize()).withCentre (centre));
    label.setBounds (caption);
}

// The room above a slot's primary for its icon: a HeroControl's top icon and its gap.
constexpr int iconRoom = staple::HeroControl::topIcon + staple::HeroControl::topIconsGap;

bool isAutoRelease (const CompactSlotControl& control) { return *control.parameterId == parameters::autoReleaseId; }
} // namespace

CompactSlot::CompactSlot (const juce::String& name, PluginProcessor& p, bool onLeft)
    : processor (p), leftSlot (onLeft), primaryKnob (knobSize::large), companionKnob (knobSize::medium)
{
    setName (name);
    controls::setUpKnob (primaryKnob, primaryLabel, {});
    controls::setUpKnob (companionKnob, companionLabel, {});
    // Tab's order: the primary, then the Companion, whichever kind shows.
    primaryKnob.setExplicitFocusOrder (leftSlot ? 2 : 1);
    companionKnob.setExplicitFocusOrder (leftSlot ? 1 : 2);
    companionToggle.setExplicitFocusOrder (leftSlot ? 1 : 2);
    // Above the primary, but after it for Tab, as the Companion it is.
    autoIcon.setExplicitFocusOrder (leftSlot ? 1 : 2);
    autoIcon.setClickingTogglesState (true);
    autoIcon.setLitColour (staple::tokens::colour::curveMain);
    autoIcon.setIconSize (13.0f);
    staple::setHelp (autoIcon, parameters::helpOf (parameters::autoReleaseId), "Auto Release");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &primaryKnob, &primaryLabel, &companionKnob, &companionLabel, &companionToggle, &autoIcon })
        addChildComponent (*c);
    primaryKnob.setVisible (true);
    // Leave the labels as readout anchors, as in Advanced. The kit paints the names.
    primaryKnob.onLitChange = [this] { repaint (primaryLabel.getBounds()); };
    companionKnob.onLitChange = [this] { repaint (companionLabel.getBounds()); };
    fade.apply = [this] (float progress) { applyCrossfade (progress); };
}

CompactSlot::~CompactSlot() = default;

juce::RangedAudioParameter& CompactSlot::parameter (const CompactSlotControl& control)
{
    return parameters::parameterOf (processor.parameterState(), *control.parameterId);
}

void CompactSlot::show (const CompactSlotRow& row, bool crossfading)
{
    // The slot as it looks now, mid-crossfade included, at the screen's pixel density so it stays sharp.
    juce::Image looked;
    if (crossfading && isShowing() && ! getLocalBounds().isEmpty())
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
        const auto density = static_cast<float> (display != nullptr ? display->scale : 1.0);
        looked = createComponentSnapshot (getLocalBounds(), true, density * juce::Component::getApproximateScaleFactorForComponent (this));
    }
    outgoing = looked;

    // Each attachment goes before its control is set up again, so nothing the set-up does reaches a parameter; a new
    // attachment shows its parameter's value without writing it.
    primaryEnabled.reset();
    primaryKnob.setEnabled (true);
    primaryLabel.setEnabled (true);
    primaryAttachment.reset();
    companionKnobAttachment.reset();
    companionToggleAttachment.reset();

    auto& primaryParameter = parameter (row.primary);
    primaryAttachment = std::make_unique<juce::SliderParameterAttachment> (primaryParameter, primaryKnob);
    // Style reuses each dial for different quantities. Rebind the parser and
    // error hint too, or e.g. Vocal's negative Gate Threshold is parsed as time.
    const auto bindDial = [] (staple::Knob& dial, juce::RangedAudioParameter& param) {
        controls::describe (dial, param);
        staple::useUnitEntry (dial, param.getLabel());
        if (param.paramID == parameters::rangeId) dial.setTitle ("Max GR");
        if (param.paramID == parameters::detectionHighPassFrequencyId) dial.setTitle ("Low Cut Frequency");
        staple::setHelp (dial, parameters::helpOf (param.paramID), dial.getTitle());
    };
    bindDial (primaryKnob, primaryParameter);
    const auto iconFor = [] (const juce::String& id) -> std::optional<staple::Icon> {
        using I = staple::Icon;
        if (id == parameters::attackId) return I::attack;
        if (id == parameters::releaseId) return I::release;
        if (id == parameters::gateThresholdId) return I::duck;
        if (id == parameters::driveId) return I::clip;
        if (id == parameters::colourId) return I::character;
        if (id == parameters::rangeId) return I::distance;
        if (id == parameters::holdId) return I::lookahead;
        if (id == parameters::kneeId) return I::inflate;
        return std::nullopt;
    };
    // The same knob is rebound when Style changes. Drop the previous drawing first.
    primaryKnob.paintFaceContent = {};
    primaryKnob.setGlyph (iconFor (primaryParameter.paramID));
    if (primaryParameter.paramID == parameters::detectionHighPassFrequencyId)
        plugkit::ui::eq::setBandGlyph (primaryKnob, plugkit::ui::eq::BandGlyph::frequency);
    companionKnob.setGlyph (iconFor (*row.companion.parameterId));
    primaryLabel.setText (row.primary.text, juce::dontSendNotification);

    auto& companionParameter = parameter (row.companion);
    // A companion governs its own dial only. High-Pass beside Attack leaves Attack live.
    if ((primaryParameter.paramID == parameters::driveId && companionParameter.paramID == parameters::saturationId)
        || (primaryParameter.paramID == parameters::gateThresholdId && companionParameter.paramID == parameters::gateId)
        || (primaryParameter.paramID == parameters::detectionHighPassFrequencyId && companionParameter.paramID == parameters::detectionHighPassOnId))
    {
        primaryEnabled = std::make_unique<juce::ParameterAttachment> (companionParameter, [this] (float on) {
            primaryKnob.setEnabled (on > 0.5f);
            primaryLabel.setEnabled (on > 0.5f);
        });
        primaryEnabled->sendInitialUpdate();
    }
    const bool icon = isAutoRelease (row.companion);
    const bool toggle = ! icon && isOnOff (companionParameter);
    if (icon)
    {
        autoIcon.setTitle (companionParameter.getName (100));
        companionToggleAttachment = std::make_unique<juce::ButtonParameterAttachment> (companionParameter, autoIcon);
    }
    else if (toggle)
    {
        companionToggle.setButtonText (row.companion.text);
        companionToggle.setTitle (companionParameter.paramID == parameters::detectionHighPassOnId ? "Low Cut" : companionParameter.getName (100));
        staple::setHelp (companionToggle, parameters::helpOf (*row.companion.parameterId), companionToggle.getTitle());
        companionToggleAttachment = std::make_unique<juce::ButtonParameterAttachment> (companionParameter, companionToggle);
    }
    else
    {
        companionKnobAttachment = std::make_unique<juce::SliderParameterAttachment> (companionParameter, companionKnob);
        bindDial (companionKnob, companionParameter);
        companionLabel.setText (row.companion.text, juce::dontSendNotification);
    }
    autoIcon.setVisible (icon);
    companionToggle.setVisible (toggle);
    companionKnob.setVisible (! toggle && ! icon);
    // The parts this row doesn't use have no parameter, so no line.
    staple::setNeedsNoHelp (companionToggle, ! toggle);
    staple::setNeedsNoHelp (companionKnob, toggle || icon);
    resized();

    // A screen reader keeps the handlers it holds, so it is told their names and values changed: one reading a control
    // now hears the new parameter. Nothing is announced; the footer's Style selector announces the Style.
    for (juce::Component* control : { static_cast<juce::Component*> (&primaryKnob), &companion() })
        if (auto* handler = control->getAccessibilityHandler())
        {
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::titleChanged);
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }

    if (outgoing.isValid())
    {
        fade.jump (0.0f);
        fade.towards (1.0f);
    }
    else
        fade.jump (1.0f);
}

void CompactSlot::applyCrossfade (float progress)
{
    for (auto* child : getChildren())
        child->setAlpha (progress);
    if (progress >= 1.0f)
        outgoing = {};
    repaint();
}

void CompactSlot::paintOverChildren (juce::Graphics& g)
{
    if (outgoing.isValid())
        g.beginTransparencyLayer (fade.value());
    const auto name = [&g] (const staple::Knob& knob, const juce::Label& label) {
        if (knob.isVisible())
            staple::paintKnobName (g, { label.getText(), knob.isEnabled(), staple::KnobName::Size::small, true, knob.isLit() }, label.getBounds());
    };
    name (primaryKnob, primaryLabel);
    name (companionKnob, companionLabel);
    if (outgoing.isValid())
        g.endTransparencyLayer();
    if (! outgoing.isValid())
        return;
    g.setOpacity (1.0f - fade.value());
    g.drawImage (outgoing, getLocalBounds().toFloat());
}

juce::Component& CompactSlot::companion()
{
    if (autoIcon.isVisible())
        return autoIcon;
    if (companionToggle.isVisible())
        return companionToggle;
    return companionKnob;
}

int CompactSlot::idealWidth()
{
    namespace refined = staple::tokens::knob::refined;
    const auto font = staple::font (refined::labelSize, staple::Weight::bold).withExtraKerningFactor (refined::labelTracking);
    int width = diameterOf (knobSize::large) + ControlSection::knobSidePadding;
    for (const auto& row : compactSlots)
        for (const auto* slot : { &row.a, &row.b })
        {
            width = std::max (width, staple::textWidth (font, juce::String (slot->primary.text).toUpperCase()));
            // A Companion's text, as a toggle's (the wider of the two kinds).
            width = std::max ({ width, staple::textWidth (font, juce::String (slot->companion.text).toUpperCase()), staple::LookAndFeel::idealToggleWidth (slot->companion.text) });
        }
    return 2 * width;
}

int CompactSlot::idealHeight()
{
    return iconRoom + diameterOf (knobSize::large) / 2 + staple::mainPanel::wheelSideCentreToLabel + staple::LabelledKnob::labelHeight;
}

void CompactSlot::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (iconRoom);
    const auto primary = leftSlot ? area.removeFromRight (area.getWidth() / 2) : area.removeFromLeft (area.getWidth() / 2);
    place (primaryKnob, primaryLabel, primary);
    autoIcon.setBounds (staple::Wheel::cornerBounds (primaryKnob, *this, staple::Wheel::Corner::upperRight).constrainedWithin (getLocalBounds()));
    place (companionKnob, companionLabel, area);
    // The toggle centred on the small knob's face, as wide as its text.
    const int toggleWidth = std::min (area.getWidth(), staple::LookAndFeel::idealToggleWidth (companionToggle.getButtonText()));
    companionToggle.setBounds (juce::Rectangle<int> (toggleWidth, ControlSection::toggleHeight)
                                   .withCentre ({ area.getCentreX(), primaryKnob.getBounds().getCentreY() }));
}

CompactView::CompactView (PluginProcessor& p, LevelHistory& history)
    : processor (p),
      slots { std::make_unique<CompactSlot> ("Compact Slot A", p, true), std::make_unique<CompactSlot> ("Compact Slot B", p, false) },
      compressor ({}, p)
{
    setName ("Compact View");
    // Behind the row; a screen reader passes it.
    slab.setAccessible (false);
    addAndMakeVisible (slab);
    auto& amount = compressor.addKnob (parameters::compId, staple::tokens::knob::refined::wheelCompact, "Comp", ControlSection::Place::ownColumn, false);
    bindCompWheel (amount.knob, processor, compAttachment, followingShown);
    // Comp is already named below the dial. Keep the group title for accessibility.
    compressor.setTitle ("Compressor");
    compressor.useReadouts();
    hero.emplace (amount, p, history);
    learn.emplace (amount.knob, history, p);
    // Parameter notifications can arrive between a style change and the next editor frame.
    followChanged.emplace (parameters::parameterOf (p.parameterState(), parameters::compFollowId), [this] (float) {
        bindCompWheel (compressor.knobControls().front()->knob, processor, compAttachment, followingShown);
    });
    thresholdChanged.emplace (parameters::parameterOf (p.parameterState(), parameters::thresholdId), [this] (float) {
        if (compAttachment) compAttachment->show();
    });

    int order = 0;
    for (juce::Component* part : std::initializer_list<juce::Component*> { slots[0].get(), &compressor, slots[1].get() })
    {
        addAndMakeVisible (*part);
        part->setExplicitFocusOrder (++order);
    }
    amount.knob.setExplicitFocusOrder (1);
    learn->automatic.setExplicitFocusOrder (2);
    learn->button.setExplicitFocusOrder (3);
    compressor.addAndMakeVisible (learn->automatic);
    compressor.addAndMakeVisible (learn->button);
    followStyle();
}

CompactView::~CompactView() = default;

void CompactView::followStyle()
{
    bindCompWheel (compressor.knobControls().front()->knob, processor, compAttachment, followingShown);
    learn->refresh();
    const auto index = static_cast<std::size_t> (dynamic_cast<juce::AudioParameterChoice&> (parameters::parameterOf (processor.parameterState(), parameters::styleId)).getIndex());
    const auto style = compactSlots[std::min (index, std::size (compactSlots) - 1)].style;
    if (shownStyle == style)
        return;
    // The first Style shown appears at once; a change crossfades, except under reduced motion.
    const bool crossfade = shownStyle.has_value() && ! reducedMotion;
    shownStyle = style;
    const auto& row = compactSlots[compactSlotsRowOf (style)];
    slots[0]->show (row.a, crossfade);
    slots[1]->show (row.b, crossfade);
}

void CompactView::resized()
{
    const auto bounds = getLocalBounds();
    const auto centre = bounds.getCentreX();
    slab.setBounds (bounds);
    slab.setBulge (static_cast<float> (centre), staple::tokens::knob::refined::wheelCompact);
    const int pitch = compressor.idealWidth() / 2 + CompactSlot::idealWidth() / 2 + layout::gap;
    const int slotY = getHeight() - layout::gap - CompactSlot::idealHeight();
    for (int i = 0; i < 2; ++i)
        slots[static_cast<std::size_t> (i)]->setBounds (centre + (i == 0 ? -pitch : pitch) - CompactSlot::idealWidth() / 2,
                                                      slotY, CompactSlot::idealWidth(), CompactSlot::idealHeight());
    compressor.setBounds (centre - compressor.idealWidth() / 2, getHeight() - layout::gap - compressor.idealHeight(),
                          compressor.idealWidth(), compressor.idealHeight());
    auto& dial = compressor.knobControls().front()->knob;
    const float outer = dial.getFaceRadius() + staple::tokens::knob::ringOffset;
    learn->automatic.setBounds (staple::Wheel::cornerBounds (dial, compressor, staple::Wheel::Corner::upperLeft, outer)
                                    .constrainedWithin (compressor.getLocalBounds()));
    learn->button.setBounds (staple::Wheel::cornerBounds (dial, compressor, staple::Wheel::Corner::upperRight, outer)
                                 .constrainedWithin (compressor.getLocalBounds()));
}

} // namespace comp1
