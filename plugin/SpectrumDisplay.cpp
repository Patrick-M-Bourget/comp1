#include "plugkit/ui/EditorShell.h"
#include "SpectrumDisplay.h"
#include "Controls.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/controls/ParseValue.h"
#include "Parameters.h"

#include "GainReductionShading.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/display/AnalyzerLayer.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace
{
namespace colour = staple::tokens::colour;
namespace display = plugkit::ui::display;

// The Analyzer's dB scale's step, as its labels take it at its default range.
constexpr int scaleStepDb = 10;

} // namespace

SpectrumDisplay::SpectrumDisplay (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p),
      sampleRate (plugkit::ui::sampleRateOrAssumed (p)), bypassFade (p.parameterState()),
      handles (p.session().editHistory(),
               parameters::parameterOf (p.parameterState(), parameters::detectionHighPassOnId),
               parameters::parameterOf (p.parameterState(), parameters::detectionHighPassFrequencyId),
               parameters::parameterOf (p.parameterState(), parameters::detectionLowPassOnId),
               parameters::parameterOf (p.parameterState(), parameters::detectionLowPassFrequencyId),
               DetectionHandles::FreeBand { parameters::parameterOf (p.parameterState(), parameters::detectionBandOnId),
                                            parameters::parameterOf (p.parameterState(), parameters::detectionBandFrequencyId),
                                            parameters::parameterOf (p.parameterState(), parameters::detectionBandGainId),
                                            parameters::parameterOf (p.parameterState(), parameters::detectionBandQId) }),
      bands ("Detector band", { "Low Cut", "Free Band", "High Cut" },
             [this] (int index) { selectBand (static_cast<DetectionHandles::Band> (index)); }),
      shape (parameters::parameterOf (p.parameterState(), parameters::detectionBandShapeId), p.session().editHistory(), {})
{
    setName ("Detector");
    setTitle ("Detector");
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (handles);
    handles.onSelect = [this] (auto band) { selectBand (band); };
    bands.setRefined (true);
    staple::setHelp (bands.segment (0), "High-pass the detector to reject bass without changing the audio.", "Low Cut");
    staple::setHelp (bands.segment (1), "Emphasize or reduce a frequency range in the detector.", "Free Band");
    staple::setHelp (bands.segment (2), "Low-pass the detector to reject treble without changing the audio.", "High Cut");
    staple::setHelp (field, "Press Return to apply the value or Escape to cancel.", "Detector value");
    addAndMakeVisible (bands);
    addChildComponent (shape);
    staple::setHelp (shape, parameters::helpOf (parameters::detectionBandShapeId), "Detection Band Shape");
    plugkit::ui::detector::configureAudition (audition, [this] (bool held) { processor.setDetectionAudition (held); });
    const std::array enableIds { parameters::detectionHighPassOnId, parameters::detectionBandOnId, parameters::detectionLowPassOnId };
    for (size_t i = 0; i < powers.size(); ++i)
    {
        auto& param = parameters::parameterOf (p.parameterState(), enableIds[i]);
        powers[i] = std::make_unique<staple::IconButton> (param.getName (100), staple::Icon::power);
        auto& button = *powers[i];
        plugkit::ui::detector::configureSwitch (button, true);
        staple::setHelp (button, parameters::helpOf (enableIds[i]), button.getName());
        buttons[i] = std::make_unique<juce::ButtonParameterAttachment> (param, button);
        addChildComponent (button);
    }
    field.setJustification (juce::Justification::centred);
    field.setFont (staple::font (staple::tokens::size::fs3));
    field.setColour (juce::TextEditor::backgroundColourId, colour::bg0);
    field.setColour (juce::TextEditor::textColourId, colour::text1);
    field.onFocusLost = [this] { field.setVisible (false); };
    const std::array ids { parameters::detectionHighPassFrequencyId, parameters::detectionHighPassSlopeId,
                           parameters::detectionBandFrequencyId, parameters::detectionBandGainId, parameters::detectionBandQId,
                           parameters::detectionLowPassFrequencyId, parameters::detectionLowPassSlopeId };
    for (size_t i = 0; i < readings.size(); ++i)
    {
        auto& param = parameters::parameterOf (p.parameterState(), ids[i]);
        const auto title = param.getName (100);
        readings[i] = std::make_unique<plugkit::ui::FooterReadout> (title, "", "");
        auto& item = *readings[i];
        item.makeDraggable (title, parameters::helpOf (ids[i]));
        auto& slider = item.setting();
        sliders[i] = std::make_unique<juce::SliderParameterAttachment> (param, slider);
        slider.describe (param);
        staple::useUnitEntry (slider, param.getLabel());
        item.onClick = [this, &item, &param] {
            field.setTitle (item.getTitle());
            field.setBounds (item.getBounds());
            field.setColour (juce::TextEditor::focusedOutlineColourId, staple::LookAndFeel::accent (*this, colour::curveMain));
            field.setText (param.getCurrentValueAsText(), false);
            field.onEscapeKey = [this, &item] {
                field.setVisible (false);
                item.grabKeyboardFocus();
            };
            field.onReturnKey = [this, &item] {
                if (item.setting().commitTypedText (field.getText()))
                    field.onEscapeKey();
                else
                    field.selectAll();
            };
            field.setVisible (true);
            field.grabKeyboardFocus();
            field.selectAll();
        };
        if (ids[i] == parameters::detectionHighPassSlopeId || ids[i] == parameters::detectionLowPassSlopeId)
            slider.setArrowSteps (6, 6);
        slider.onValueChange = [&item, &param] {
            auto text = controls::readoutValue (param, item.setting().getValue());
            if (param.getParameterID() == parameters::detectionBandQId)
                text = "Q " + text;
            item.setButtonText (text);
        };
        slider.onValueChange();
        addChildComponent (item);
    }
    for (auto& power : powers)
        power->onStateChange = [this] { updateBandControls(); };
    updateBandControls();
    addChildComponent (field);
    analyzer.showPreEq = true;
    analyzer.showPostEq = true;
    analyzer.showSidechain = false;
    analyzer.peakHold = false;
    input.prepare (sampleRate, analyzer.resolution);
    output.prepare (sampleRate, analyzer.resolution);
    // What piled up while no editor read the taps.
    processor.skip (Tap::input);
    processor.skip (Tap::output);
}

float SpectrumDisplay::outputAlpha() const { return bypassFade.dim (1.0f); }

float SpectrumDisplay::gainReductionAlpha() const { return bypassFade.dim (gainReductionShadingAlpha); }

SpectrumDisplay::~SpectrumDisplay()
{
    letGoOfDetectionAudition();
    audition.onStateChange = nullptr;
    for (auto& power : powers)
        power->onStateChange = nullptr;
}

void SpectrumDisplay::letGoOfDetectionAudition()
{
    if (audition.getToggleState())
        audition.setState (juce::Button::buttonNormal);
}

void SpectrumDisplay::visibilityChanged()
{
    if (! audition.isShowing())
        letGoOfDetectionAudition();
}

void SpectrumDisplay::selectBand (DetectionHandles::Band band)
{
    bands.setChosen (static_cast<int> (band));
    resized();
}

void SpectrumDisplay::updateBandControls()
{
    const auto selected = static_cast<size_t> (bands.chosen());
    const bool enabled = powers[selected]->getToggleState();
    if (! enabled)
        field.setVisible (false);
    shape.setEnabled (enabled);
    for (auto& reading : readings)
        reading->setEnabled (enabled);
}

void SpectrumDisplay::resized()
{
    field.setVisible (false);
    updateBandControls();
    handles.setBounds (getLocalBounds());
    auto row = getLocalBounds().removeFromTop (30).reduced (8, 3);
    const auto selected = static_cast<size_t> (bands.chosen());
    const bool freeBand = selected == static_cast<size_t> (DetectionHandles::Band::freeBand);
    bands.setBounds (row.removeFromLeft (std::min (bands.idealWidth(), row.getWidth() * 2 / 5)));
    row.removeFromLeft (6);
    for (size_t i = 0; i < powers.size(); ++i)
    {
        powers[i]->setVisible (i == selected);
        if (i == selected)
            powers[i]->setBounds (row.removeFromLeft (24));
    }
    shape.setVisible (freeBand);
    if (freeBand)
        shape.setBounds (row.removeFromLeft (std::min (100, row.getWidth() / 3)));
    const int width = std::min (88, row.getWidth() / (freeBand ? 3 : 2));
    for (size_t i = 0; i < readings.size(); ++i)
    {
        const auto band = i < 2 ? 0u : i < 5 ? 1u : 2u;
        readings[i]->setVisible (band == selected);
        if (band == selected)
            readings[i]->setBounds (row.removeFromLeft (width));
    }
}

display::DisplayGeometry SpectrumDisplay::geometry() const { return { .width = getWidth(), .height = getHeight() }; }

float SpectrumDisplay::yOf (const plugkit::ui::AnalyzerSpectrum& spectrum, float x) const
{
    return display::spectrumYAt (geometry(), analyzer, spectrum, x);
}

juce::Path SpectrumDisplay::gainReductionArea() const
{
    // Along the input's line, then back along the lower of the two: where the output is over the input, the two
    // edges meet and nothing is shaded.
    const auto width = static_cast<float> (getWidth());
    std::vector<juce::Point<float>> lower;
    juce::Path area;
    for (float x = 0.0f; x <= width; x += display::DisplayGeometry::pixelStep)
    {
        const float inputY = yOf (input, x);
        const juce::Point<float> point { x, inputY };
        if (juce::exactlyEqual (x, 0.0f))
            area.startNewSubPath (point);
        else
            area.lineTo (point);
        lower.push_back ({ x, std::max (inputY, yOf (output, x)) });
    }
    for (auto it = lower.rbegin(); it != lower.rend(); ++it)
        area.lineTo (*it);
    area.closeSubPath();
    return area;
}

void SpectrumDisplay::readTaps()
{
    tapBuffer.resize (static_cast<std::size_t> (std::max ({ 1, processor.capacity (Tap::input), processor.capacity (Tap::output) })));
    const int size = static_cast<int> (tapBuffer.size());
    const int inputRead = processor.read (Tap::input, tapBuffer.data(), size);
    if (inputRead > 0)
        input.push (tapBuffer.data(), inputRead);
    const int outputRead = processor.read (Tap::output, tapBuffer.data(), size);
    if (outputRead > 0)
        output.push (tapBuffer.data(), outputRead);
    samplesArriving = inputRead > 0 || outputRead > 0;
}

void SpectrumDisplay::tick (double seconds)
{
    if (audition.getToggleState() && (! audition.isShowing() || ! processor.detectionAudition()))
        letGoOfDetectionAudition();
    if (const double rate = plugkit::ui::sampleRateOrAssumed (processor); ! juce::exactlyEqual (rate, sampleRate))
    {
        sampleRate = rate;
        input.prepare (sampleRate, analyzer.resolution);
        output.prepare (sampleRate, analyzer.resolution);
    }
    // Drained whether it shows or not, so the taps never fill.
    readTaps();
    if (plugkit::ui::EditorShell::signalActivity (*this) <= 0) samplesArriving = false;
    // The fade follows Global Bypass whether it shows or not, so it is right whenever it next shows.
    const bool faded = bypassFade.step (seconds);
    // Analysed only while shown, and only as samples arrive: with no audio it holds still. Repainted then, and while
    // the fade moves.
    if (isShowing() && samplesArriving)
    {
        input.update (seconds, analyzer.speed);
        output.update (seconds, analyzer.speed);
    }
    if (isShowing() && (samplesArriving || faded))
        repaint();
}

bool SpectrumDisplay::isActive() const
{
    return isShowing() && (samplesArriving || bypassFade.isMoving());
}

void SpectrumDisplay::paint (juce::Graphics& g)
{
    const auto shape = geometry();
    const auto height = static_cast<float> (shape.height);
    // The Frequency lines, and a line at each level of the Analyzer's dB scale.
    auto lines = display::gridLines (shape);
    lines.gainY.clear();
    for (int level = scaleStepDb; level < analyzer.rangeDb; level += scaleStepDb)
        lines.gainY.push_back (static_cast<float> (level) / static_cast<float> (analyzer.rangeDb) * height);
    lines.zeroY = 0.0f;
    display::paintGrid (g, lines, { shape.width, shape.height });

    const auto origin = DisplayFades::originInWindow (*this);
    plugkit::ui::EditorShell::paintSignal (*this, g, [&] {
        const float shading = gainReductionAlpha();
        reductionFill.fill (g, gainReductionArea(), colour::dynRange.withAlpha (shading), colour::dynRangeInner.withAlpha (shading), height, origin);
        // The input's line at full strength, in plugkit-ui's Analyzer's pre line colour, then the output's fill and line
        // over it through a layer at the output's alpha: the output's line on top where the two meet, as paintAnalyzer
        // draws its post line over its pre line.
        g.setColour (colour::anPre);
        g.strokePath (display::spectrumLine (shape, analyzer, input), juce::PathStrokeType (1.0f));
        auto outputOnly = analyzer;
        outputOnly.showPreEq = false;
        g.beginTransparencyLayer (outputAlpha());
        display::paintAnalyzer (g, shape, { .settings = outputOnly, .preEq = input, .postEq = output });
        g.endTransparencyLayer();
    });
    fades.paint (g, *this);

    // The labels go over the fades, unfaded: the Frequency labels along the bottom (without the grid's Display Range
    // labels, which are no scale here) and the Analyzer's dB scale.
    auto shown = display::frequencyLabels (shape);
    const auto scale = display::analyzerScaleLabels (shape, analyzer);
    shown.insert (shown.end(), scale.begin(), scale.end());
    labels.paint (g, origin, shown);
}

std::unique_ptr<juce::AccessibilityHandler> SpectrumDisplay::createAccessibilityHandler()
{
    return plugkit::ui::accessibility::handler (*this, juce::AccessibilityRole::group, [] { return juce::String(); });
}

} // namespace comp1
