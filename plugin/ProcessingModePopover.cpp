#include "ProcessingModePopover.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/ValueText.h"
#include "comp1/Latency.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/staple/Help.h"

#include <algorithm>

namespace comp1
{

namespace
{
double sampleRateOf (const PluginProcessor& processor)
{
    const double prepared = processor.preparedSampleRateHz();
    return prepared > 0.0 ? prepared : plugkit::ui::assumedSampleRate;
}

juce::RangedAudioParameter& oversamplingOf (PluginProcessor& processor)
{
    return parameters::parameterOf (processor.parameterState(), parameters::oversamplingId);
}

juce::RangedAudioParameter& processingModeOf (PluginProcessor& processor)
{
    return parameters::parameterOf (processor.parameterState(), parameters::processingModeId);
}

// The Oversampling in force: the stored one, or the cap at the processor's sample rate when it is over it.
int oversamplingInForceOf (PluginProcessor& processor)
{
    const auto stored = static_cast<Oversampling> (staple::choiceOf (oversamplingOf (processor)));
    return static_cast<int> (oversamplingInForce (stored, sampleRateOf (processor)));
}

} // namespace

void updateProcessingMode (PluginProcessor& processor, plugkit::ui::FooterReadout& readout, bool narrow)
{
    auto text = processingModeOf (processor).getCurrentValueAsText();
    juce::String compact (narrow ? "Zero" : "Zero Lat.");
    if (parameters::inHighQuality (processor.parameterState()))
    {
        const auto factor = oversamplingOf (processor).getAllValueStrings()[oversamplingInForceOf (processor)];
        text += " " + factor;
        compact = juce::String::fromUTF8 ("HQ · ") + factor.replace ("x", juce::String::fromUTF8 ("×"));
    }
    if (text != readout.getButtonText())
        readout.setButtonText (text);
    readout.setShortLabel (compact);
}

ProcessingModeSection::ProcessingModeSection (PluginProcessor& p)
    : ControlSection ("Processing Mode", p), processor (p), processingMode (processingModeOf (p), p.session().editHistory(), {}),
      oversampling (oversamplingOf (p),
                    p.session().editHistory(),
                    { .offered =
                          [&p] {
                              std::vector<int> allowed;
                              for (int i = 0; i <= static_cast<int> (maxOversampling (sampleRateOf (p))); ++i)
                                  allowed.push_back (i);
                              return allowed;
                          },
                      .shown = [&p] { return oversamplingInForceOf (p); },
                      .available = [&p] { return parameters::inHighQuality (p.parameterState()); } })
{
    oversampling.setInlineLabel ("Oversampling");
    // In Tab's order: Processing Mode, Lookahead, Oversampling.
    addSelfPlaced (processingMode);
    lookahead = &addKnob (parameters::lookaheadId, staple::tokens::knob::frequency, "Lookahead");
    addSelfPlaced (oversampling);
    staple::setHelp (processingMode, parameters::helpOf (parameters::processingModeId), "Processing Mode");
    staple::setHelp (oversampling, parameters::helpOf (parameters::oversamplingId), "Oversampling");
    latency.setName ("Host latency");
    latency.setTitle ("Host latency");
    latency.setFont (staple::readoutValueFont());
    latency.setJustificationType (juce::Justification::centred);
    latency.setColour (juce::Label::textColourId, staple::tokens::colour::text2);
    latency.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (latency);
    follow();
    chipWidth = std::max (processingMode.widestIdealWidth(), oversampling.widestIdealWidth());
}

void ProcessingModeSection::follow()
{
    const int samples = processor.getLatencySamples();
    const double rate = processor.preparedSampleRateHz();
    const auto text = juce::String (samples) + " samples"
                    + (rate > 0 ? " / " + plugkit::ui::valueText::time (samples * 1000.0 / rate) : juce::String());
    if (latency.getText() != text) latency.setText (text, juce::dontSendNotification);
}

bool ProcessingModeSection::isControlEnabled (juce::Component& control) const
{
    return &control == &processingMode || &control == &latency || parameters::inHighQuality (processor.parameterState());
}

int ProcessingModeSection::idealWidth() const { return std::max (ControlSection::idealWidth(), chipWidth); }

int ProcessingModeSection::idealHeight() const { return ControlSection::idealHeight() + 2 * (chipGap + chipHeight) + chipHeight; }

void ProcessingModeSection::resized()
{
    // The columns' layout puts the knob at the control area's top: it moves down under the Processing Mode chip.
    ControlSection::resized();
    auto area = controlArea();
    processingMode.setBounds (area.removeFromTop (chipHeight).withWidth (chipWidth));
    for (auto* c : { static_cast<juce::Component*> (&lookahead->knob), static_cast<juce::Component*> (&lookahead->label) })
        c->setTopLeftPosition (c->getPosition().translated (0, chipHeight + chipGap));
    latency.setBounds (area.removeFromBottom (chipHeight));
    oversampling.setBounds (area.removeFromBottom (chipHeight).withWidth (chipWidth));
}

} // namespace comp1
