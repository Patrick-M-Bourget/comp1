#include "SpectrumDisplay.h"
#include "Parameters.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/AssumedSampleRate.h"

namespace comp1
{
namespace
{
juce::String detectorId (int slot, const juce::String& field)
{
    namespace key = plugkit::ui::eq::field;
    using namespace parameters;
    if (field == key::frequency)
        return slot == 1 ? detectionHighPassFrequencyId : slot == 2 ? detectionBandFrequencyId : detectionLowPassFrequencyId;
    if (slot == 2)
    {
        if (field == key::gain) return detectionBandGainId;
        if (field == key::q) return detectionBandQId;
    }
    else if (field == key::slope)
        return slot == 1 ? detectionHighPassSlopeId : detectionLowPassSlopeId;
    return {};
}

} // namespace

SpectrumDisplay::SpectrumDisplay (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p),
      bands (p.parameterState(), 3, detectorId), editing (bands, p.session().editHistory()), detector (*this, editing)
{
    setName ("Detector");
    setTitle ("Detector");
    setInterceptsMouseClicks (false, true);
    using namespace parameters;
    plugkit::ui::detector::configureCompressorBands (bands, parameterOf (p.parameterState(), detectionHighPassOnId),
        parameterOf (p.parameterState(), detectionBandOnId), parameterOf (p.parameterState(), detectionLowPassOnId),
        parameterOf (p.parameterState(), detectionBandShapeId));
    detector.cardDuringDrag = true;
    detector.setHasFocusOutline (true);
    detector.setDisplayHelp ("Drag a node to activate and adjust it. Hover for controls or focus a node and press Return.", "Detector");
    addAndMakeVisible (detector);
    plugkit::ui::detector::configureAudition (audition, [this] (bool held) { processor.setDetectionAudition (held); });
}

SpectrumDisplay::~SpectrumDisplay()
{
    letGoOfDetectionAudition();
    audition.onStateChange = nullptr;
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

const std::atomic<float>* SpectrumDisplay::globalBypass() const
{
    return processor.parameterState().getRawParameterValue (parameters::globalBypassId);
}

void SpectrumDisplay::resized() { detector.setBounds (getLocalBounds()); }

double SpectrumDisplay::sampleRate() const { return plugkit::ui::sampleRateOrAssumed (processor); }

plugkit::ui::AnalyzerSettings SpectrumDisplay::analyzerSettings() const
{
    plugkit::ui::AnalyzerSettings settings;
    settings.showPreEq = settings.showSidechain = settings.peakHold = false;
    settings.showPostEq = true;
    return settings;
}

int SpectrumDisplay::analysisCapacity() const { return processor.capacity (Tap::key); }

int SpectrumDisplay::readAnalysis (plugkit::ui::eq::Tap tap, float* samples, int size)
{
    return tap == plugkit::ui::eq::Tap::postEq ? processor.read (Tap::key, samples, size) : 0;
}

void SpectrumDisplay::skipAnalysis (plugkit::ui::eq::Tap tap)
{
    if (tap == plugkit::ui::eq::Tap::postEq) processor.skip (Tap::key);
}

void SpectrumDisplay::tick (double)
{
    const auto settings = processor.heldSettings();
    const bool missingKey = settings.detectionSource == DetectionSource::External && processor.getChannelCountOfBus (true, 1) == 0;
    const bool available = plugkit::ui::detector::updateAuditionAvailability (audition, settings.globalBypass, missingKey);
    if (audition.getToggleState() && (! available || ! audition.isShowing() || ! processor.detectionAudition()))
        letGoOfDetectionAudition();
}

std::unique_ptr<juce::AccessibilityHandler> SpectrumDisplay::createAccessibilityHandler()
{
    return plugkit::ui::accessibility::handler (*this, juce::AccessibilityRole::group, [] { return juce::String(); });
}

} // namespace comp1
