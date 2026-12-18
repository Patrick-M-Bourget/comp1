#include "Sections.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/GateControls.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Icons.h"
#include "plugkit/ui/staple/Tokens.h"

#include <cmath>

namespace comp1
{

namespace
{
using Place = ControlSection::Place;

// An on/off host parameter's state, or a two-way choice's second.
bool isOn (PluginProcessor& processor, const juce::String& id)
{
    return parameters::isOn (*processor.parameterState().getRawParameterValue (id));
}

} // namespace

ControlSection::KnobControl& addCompKnob (ControlSection& section, PluginProcessor& processor, std::optional<CompFollowAttachment>& attachment, Place place, float diameter)
{
    auto& comp = section.addKnob (parameters::compId, diameter, "Comp", place, false);
    attachment.emplace (comp.knob, comp.parameter, processor.session().editHistory(), [&processor] { processor.followComp(); });
    return comp;
}

GateSection::GateSection (PluginProcessor& p) : ControlSection ("Gate", p), processor (p), power (addPower (parameters::gateId, true))
{
    // Gate Range on Threshold's ring: where it closes, and how far.
    auto& threshold = addKnob (parameters::gateThresholdId, knobSize::medium, "Threshold");
    addRing (threshold, parameters::gateRangeId, {});
    // Give the second set of time controls Gate1's readings, leaving the
    // compressor's attack and release glyphs easy to distinguish.
    threshold.knob.setDecibelFace();
    for (auto* timing : { &addKnob (parameters::gateAttackId, knobSize::medium, "Attack"),
                          &addKnob (parameters::gateHoldId, knobSize::medium, "Hold"),
                          &addKnob (parameters::gateReleaseId, knobSize::medium, "Release") })
        timing->knob.setNumericFace (plugkit::ui::gate::timeText);
    power.setIconSize (14.0f);
    useReadouts();
}

ControlSection::KnobWords GateSection::wordsOf (const KnobControl& control, double plain) const
{
    const bool on = isOn (processor, parameters::gateId);
    if (&control != knobControls().front().get())
        return { plugkit::ui::gate::timeText (plain), on };
    if (! on) return { "Off", false };
    return ControlSection::wordsOf (control, plain);
}

void GateSection::alignRow (int faceY, int labelY)
{
    power.setBounds (titleWidth() + 6, 0, powerSize, 20);
    const int width = readoutColumn + columnGap;
    int x = 0;
    for (const auto& control : knobControls())
    {
        const int size = control->knob.getIdealSize();
        control->knob.setBounds (juce::Rectangle<int> (size, size).withCentre ({ x + width / 2, faceY }));
        if (control->ring) control->ring->setBounds (control->knob.getBounds());
        control->label.setBounds (x, labelY, width, staple::LabelledKnob::labelHeight);
        x += width;
    }
}

SaturationSection::SaturationSection (PluginProcessor& p) : ControlSection ("Saturation", p)
{
    addToggle (parameters::saturationId, "Saturation", true);
    addChoice (parameters::saturationPositionId, 84, false);
    addKnob (parameters::driveId, knobSize::medium, "Drive", Place::underStack);
}

// The Detection section's title as a button: the chevron drawn after the title the section paints, text2, text1 while
// hovered or pressed, over the title and the chevron's area.
class DetectionSection::Disclosure final : public juce::Button
{
public:
    explicit Disclosure (DetectionSection& s) : juce::Button ("Detection"), section (s)
    {
        setTitle ("Detection");
        setWantsKeyboardFocus (true);
        staple::setHelp (*this, "Shows or hides the detector's settings: what it listens to, and its EQ.", "Detection");
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto area = getLocalBounds().toFloat().removeFromRight (static_cast<float> (chevronSize));
        staple::drawIcon (g, section.isOpen() ? staple::Icon::dropdown : staple::Icon::submenu,
                          area.withSizeKeepingCentre (static_cast<float> (chevronSize), static_cast<float> (chevronSize)),
                          highlighted || down ? staple::tokens::colour::text1 : staple::tokens::colour::text2);
    }

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return plugkit::ui::accessibility::handler (
            *this, juce::AccessibilityRole::button, [this] { return juce::String (section.isOpen() ? "open" : "collapsed"); }, [this] { juce::NullCheckedInvocation::invoke (onClick); });
    }

    DetectionSection& section;
};

DetectionSection::DetectionSection (PluginProcessor& p)
    : ControlSection ("Detection", p), processor (p), disclosureButton (std::make_unique<Disclosure> (*this))
{
    // First in Tab's order, before the controls it shows and hides.
    addSelfPlaced (*disclosureButton);
    disclosureButton->onClick = [this] {
        processor.setDetectionOpen (! processor.detectionOpen());
        show (processor.detectionOpen(), true);
    };
    addChoice (parameters::detectionSourceId, 96, true);
    addToggle (parameters::detectionHighPassOnId, "High-Pass", true);
    addKnob (parameters::detectionHighPassFrequencyId, knobSize::medium, "Frequency", Place::underStack);
    addKnob (parameters::detectionHighPassSlopeId, knobSize::medium, "Slope");
    addToggle (parameters::detectionLowPassOnId, "Low-Pass", true);
    addKnob (parameters::detectionLowPassFrequencyId, knobSize::medium, "Frequency", Place::underStack);
    addKnob (parameters::detectionLowPassSlopeId, knobSize::medium, "Slope");
    addToggle (parameters::detectionBandOnId, "Free Band", true);
    addKnob (parameters::detectionBandFrequencyId, knobSize::medium, "Frequency", Place::underStack);
    addChoice (parameters::detectionBandShapeId, 96, true);
    addKnob (parameters::detectionBandGainId, knobSize::medium, "Gain", Place::underStack);
    addKnob (parameters::detectionBandQId, knobSize::medium, "Q");
    audition.setTitle ("Detection Audition");
    audition.setTooltip ("Detection Audition: hold to hear what the detector hears");
    audition.setLitColour (staple::tokens::colour::anSc);
    audition.setClickingTogglesState (false);
    audition.setWantsKeyboardFocus (true);
    staple::setHelp (audition, "Hold to hear what the detector hears.", "Detection Audition");
    audition.onStateChange = [this] { auditionStateChanged(); };
    addSelfPlaced (audition);

    slide.apply = [this] (float) {
        // Hidden once closed, so Tab skips them.
        if (slide.value() <= 0.0f && slide.target() <= 0.0f)
            for (auto* c : body())
                c->setVisible (false);
        disclosureButton->repaint();
        repaint();
        if (onHeightChange != nullptr)
            onHeightChange();
    };
    shownSummary = summaryOfParameters();
    show (processor.detectionOpen(), false);
}

DetectionSection::~DetectionSection()
{
    audition.onStateChange = nullptr;
    if (holdingAudition)
        processor.setDetectionAudition (false);
}

juce::Button& DetectionSection::disclosure() { return *disclosureButton; }

void DetectionSection::auditionStateChanged()
{
    const bool down = audition.getState() == juce::Button::buttonDown;
    if (down == holdingAudition)
        return;
    holdingAudition = down;
    audition.setToggleState (down, juce::dontSendNotification);
    processor.setDetectionAudition (down);
}

void DetectionSection::letGoOfDetectionAudition()
{
    if (holdingAudition)
        audition.setState (juce::Button::buttonNormal);
}

std::vector<juce::Component*> DetectionSection::body()
{
    std::vector<juce::Component*> controls;
    for (auto* c : getChildren())
        if (c != disclosureButton.get())
            controls.push_back (c);
    return controls;
}

void DetectionSection::show (bool open, bool animate)
{
    if (open)
        for (auto* c : body())
            // In the readout look a knob's own label stays hidden: the readout draws its name.
            c->setVisible (! (usesReadouts() && dynamic_cast<juce::Label*> (c) != nullptr));
    else
        letGoOfDetectionAudition();
    if (animate)
        slide.towards (open ? 1.0f : 0.0f);
    else
        slide.jump (open ? 1.0f : 0.0f);
}

void DetectionSection::follow()
{
    if (processor.detectionOpen() != isOpen())
        show (processor.detectionOpen(), false);
    // A restored session lets go of Detection Audition behind the button's back, and a button that isn't showing
    // (the editor's window hidden but not closed) can't be released, so it lets go too.
    if (holdingAudition && (! processor.detectionAudition() || ! audition.isShowing()))
        letGoOfDetectionAudition();
    if (auto now = summaryOfParameters(); now != shownSummary)
    {
        shownSummary = std::move (now);
        repaint();
    }
}

juce::String DetectionSection::summaryOfParameters()
{
    // Frequency to one decimal in kHz: "80 Hz", "2.0 kHz".
    const auto frequency = [this] (const juce::String& id) {
        auto& p = parameter (id);
        return plugkit::ui::valueText::frequency (p.convertFrom0to1 (p.getValue()), { .kHz = 1 });
    };
    const auto band = [&] (const juce::String& onId, const juce::String& name, const juce::String& frequencyId) {
        return name + " " + (isOn (processor, onId) ? frequency (frequencyId) : juce::String ("off"));
    };
    const juce::String dot { juce::CharPointer_UTF8 (" \xc2\xb7 ") };
    return parameter (parameters::detectionSourceId).getCurrentValueAsText() + dot
           + band (parameters::detectionHighPassOnId, "HP", parameters::detectionHighPassFrequencyId) + dot
           + band (parameters::detectionLowPassOnId, "LP", parameters::detectionLowPassFrequencyId) + dot
           + (isOn (processor, parameters::detectionBandOnId)
                  ? band (parameters::detectionBandOnId, parameter (parameters::detectionBandShapeId).getCurrentValueAsText(), parameters::detectionBandFrequencyId)
                  : juce::String ("Free band off"));
}

int DetectionSection::idealWidth() const { return ControlSection::idealWidth() + columnGap + auditionSize; }

int DetectionSection::idealHeight() const
{
    const int open = ControlSection::idealHeight();
    return titleHeight + juce::roundToInt (slide.value() * static_cast<float> (open - titleHeight));
}

void DetectionSection::paint (juce::Graphics& g)
{
    ControlSection::paint (g);
    if (isOpen())
        return;
    g.setFont (staple::font (staple::tokens::size::fs2));
    g.setColour (staple::tokens::colour::text3);
    const int x = disclosureButton->getRight() + summaryGap;
    g.drawText (shownSummary, juce::Rectangle<int> (x, 0, getWidth() - x, titleHeight), juce::Justification::centredLeft, true);
}

void DetectionSection::resized()
{
    // The controls where they sit open, whatever the height: the slide uncovers them.
    ControlSection::resized();
    // Detection Audition in a column of its own after the controls, at their top.
    audition.setBounds (ControlSection::idealWidth() + columnGap, titleHeight + dividerGap, auditionSize, auditionSize);
    disclosureButton->setBounds (0, 0, titleWidth() + chevronGap + chevronSize, titleHeight);
}

StereoSection::StereoSection (PluginProcessor& p) : ControlSection ("Stereo", p)
{
    using staple::Icon;
    // Mid and Side drawn over the whole stereo image, the part they leave unprocessed at 30 %.
    addEdgeSelector (parameters::stereoPlacementId,
                     { Icon::placementStereo, Icon::placementMid, Icon::placementSide },
                     { std::nullopt, Icon::placementStereo, Icon::placementStereo },
                     true);
    addKnob (parameters::stereoLinkId, knobSize::medium, "Stereo Link");
    setAvailability ([&p] { return p.isStereoPlacementAvailable() && p.isStereoLinkAvailable(); });
}

} // namespace comp1
