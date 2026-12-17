#include "plugkit/ui/EditorShell.h"
#include "SpectrumDisplay.h"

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
      sampleRate (plugkit::ui::sampleRateOrAssumed (p)), bypassFade (p.parameterState()), handles (p)
{
    setName ("Spectrum");
    setTitle ("Spectrum");
    // Only the Detection EQ's handles take the mouse.
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (handles);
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

void SpectrumDisplay::resized() { handles.setBounds (getLocalBounds()); }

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
