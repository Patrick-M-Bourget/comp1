#include "Parameters.h"

#include "plugkit/ui/ParameterTable.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace comp1::parameters
{

namespace
{

namespace table = plugkit::ui::parameterTable;
using table::fixedText;
using table::linear;
using table::logarithmic;

// The choice index of the free band's Shape that designs as shape.
int freeBandShapeIndex (plugkit::Shape shape)
{
    for (const auto choice : { FreeBandShape::Bell, FreeBandShape::LowShelf, FreeBandShape::HighShelf })
        if (shapeOf (choice) == shape)
            return static_cast<int> (choice);
    return static_cast<int> (FreeBandShape::Bell);
}

} // namespace

juce::RangedAudioParameter& parameterOf (juce::AudioProcessorValueTreeState& parameters, const juce::String& id)
{
    if (auto* parameter = parameters.getParameter (id))
        return *parameter;
    jassertfalse;
    throw std::invalid_argument ("No host parameter has the ID " + id.toStdString());
}

juce::String helpOf (const juce::String& id)
{
    static const std::map<juce::String, juce::String> lines {
        { characterId, "Change the compressor response. Threshold, Ratio, timing and Colour settings stay in place." },
        { detectionSourceId, "What the detector listens to: the track itself, or a sidechain from your DAW." },
        { detectionHighPassOnId, "Use Low Cut to keep bass from triggering compression." },
        { detectionHighPassFrequencyId, "Raise Low Cut to reduce how strongly bass triggers compression." },
        { detectionHighPassSlopeId, "How steeply the detector's high-pass cuts; higher is steeper." },
        { detectionLowPassOnId, "Turns the detector's low-pass on or off, so bright hits push it less." },
        { detectionLowPassFrequencyId, "Above this the detector hears less; turn down so bright hits push it less." },
        { detectionLowPassSlopeId, "How steeply the detector's low-pass cuts; higher is steeper." },
        { detectionBandOnId, "Turns the detector's own EQ band on or off, to make it react more or less to one range." },
        { detectionBandShapeId, "The detector band's shape: Bell, Low Shelf or High Shelf." },
        { detectionBandFrequencyId, "Where the detector's band sits." },
        { detectionBandGainId, "Boost to make it react more to that range; cut to make it react less." },
        { detectionBandQId, "How narrow the detector's band is; higher is narrower." },
        { stereoPlacementId, "Stereo shares gain reduction. Dual Mono compresses each channel independently. Mid or Side compresses just that part of the signal." },
        { autoThresholdId, "Track the detector level continuously. Turn off to keep the current threshold." },
        { thresholdId, "The level where it starts to squeeze; drag down to compress more of the signal." },
        { ratioId, juce::String::fromUTF8 ("Set compression above Threshold. \xe2\x88\x9e:1 limits. Adjust Knee on the outer ring.") },
        { kneeId, "Increase the knee for a gentler transition around the threshold." },
        { attackId, "How fast it grabs; shorter catches more of each hit's front." },
        { releaseId, "In Clean with Auto off, gain reduction in dB falls by 63% in this time after the signal drops below the knee. Adjust Hold on the outer ring." },
        { autoReleaseId, "Sustained compression extends recovery up to five times the Release setting in Clean." },
        { holdId, "Keep gain reduction steady for this long before release begins." },
        { colourEnabledId, "Bypass Colour without changing its amount." },
        { colourId, "Add harmonics after compression. Turn up for more colour without changing the detector." },
        { processingModeId, "Zero Latency, or High Quality with Lookahead and Oversampling, which add latency." },
        { lookaheadId, "How early it sees peaks coming, so it catches them cleanly; adds latency." },
        { oversamplingId, "In High Quality, higher rates reduce Colour aliasing and use more CPU. With Colour off, the sound stays the same." },
    };
    const auto found = lines.find (id);
    return found != lines.end() ? found->second : juce::String();
}

bool inHighQuality (juce::AudioProcessorValueTreeState& parameters)
{
    return juce::roundToInt (parameters.getRawParameterValue (processingModeId)->load (std::memory_order_relaxed))
           == static_cast<int> (ProcessingMode::HighQuality);
}

bool inGlobalBypass (juce::AudioProcessorValueTreeState& parameters) { return isOn (*parameters.getRawParameterValue (globalBypassId)); }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    // Each default is Settings' own, so the host's defaults and the Engine's are one.
    const Settings defaults;
    const auto& eq = defaults.detectionEq;
    namespace ranges = parameterRanges;
    using table::Bool;
    using table::Choice;
    using table::Float;
    const auto frequency = [] (const juce::String& id, const juce::String& name, double defaultValue) {
        return Float { id, name, logarithmic (ranges::detectionFrequency), defaultValue, fixedText (1, "Hz") };
    };
    const auto slope = [] (const juce::String& id, const juce::String& name, double defaultValue) {
        return Float { id, name, table::stepped (ranges::detectionSlope, 6.0), defaultValue, fixedText (0, "dB/oct") };
    };
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    table::addTo (layout, {
        Choice { characterId, "Character", { "Clean", "VCA", "FET", "Opto" }, static_cast<int> (defaults.character) },
        // Its choices are DetectionSource's, in its order, which sessions save by index.
        Choice { detectionSourceId, "Detection Source", { "Internal", "External" }, static_cast<int> (defaults.detectionSource) },
        // The Detection EQ: the high-pass, the low-pass and the free band, each with its own on/off. The free band's
        // Shapes are FreeBandShape's, in its order, which sessions save by index.
        Bool { detectionHighPassOnId, "Detection High-Pass", eq.highPass.on },
        frequency (detectionHighPassFrequencyId, "Detection High-Pass Frequency", eq.highPass.filter.frequency),
        slope (detectionHighPassSlopeId, "Detection High-Pass Slope", eq.highPass.filter.slope),
        Bool { detectionLowPassOnId, "Detection Low-Pass", eq.lowPass.on },
        frequency (detectionLowPassFrequencyId, "Detection Low-Pass Frequency", eq.lowPass.filter.frequency),
        slope (detectionLowPassSlopeId, "Detection Low-Pass Slope", eq.lowPass.filter.slope),
        Bool { detectionBandOnId, "Detection Free Band", eq.freeBand.on },
        Choice { detectionBandShapeId, "Detection Free Band Shape", { "Bell", "Low Shelf", "High Shelf" }, freeBandShapeIndex (eq.freeBand.filter.shape) },
        frequency (detectionBandFrequencyId, "Detection Free Band Frequency", eq.freeBand.filter.frequency),
        Float { detectionBandGainId, "Detection Free Band Gain", linear (ranges::detectionGain), eq.freeBand.filter.gain, fixedText (2, "dB") },
        Float { detectionBandQId, "Detection Free Band Q", logarithmic (ranges::detectionQ), eq.freeBand.filter.q, fixedText (3, {}) },
        // Its choices are StereoPlacement's, in its order, which sessions save by index: comp1 offers Stereo, Mid, Side and Dual Mono.
        Choice { stereoPlacementId, "Stereo Placement", { "Stereo", "Mid", "Side", "Dual Mono" }, static_cast<int> (defaults.stereoPlacement) },
        Float { thresholdId, "Threshold", linear (ranges::threshold), defaults.thresholdDb, fixedText (2, "dB") },
        Float { ratioId, "Ratio", table::compressorRatioRange(), defaults.ratio, table::compressorRatioText() },
        Float { kneeId, "Knee", linear (ranges::knee), defaults.kneeDb, fixedText (2, "dB") },
        Float { attackId, "Attack", logarithmic (ranges::attack), defaults.attackMs, fixedText (3, "ms") },
        Float { releaseId, "Release", logarithmic (ranges::release), defaults.releaseMs, fixedText (1, "ms") },
        Bool { autoReleaseId, "Auto Release", defaults.autoRelease },
        // Hold starts at 0 ms, which a log range can't reach; 50 ms sits at its centre.
        Float { holdId, "Hold", table::skewed (ranges::hold, 50.0), defaults.holdMs, fixedText (1, "ms") },
        Bool { colourEnabledId, "Colour Enabled", defaults.colourEnabled },
        Float { colourId, "Colour", linear (ranges::colour), defaults.colour, fixedText (1, "%") },
        Bool { autoGainId, "Auto Gain", defaults.autoGain },
    });
    // The Output section's, plugkit's (eq1's): Output Gain (-inf to +36 dB, 0 dB at its centre, which passes audio
    // through bit for bit), Output Pan, Pan Mode and Phase Invert, with eq1's IDs; Auto Gain is comp1's own, above.
    plugkit::ui::addOutputParameters (layout, outputParameterIds());
    table::addTo (layout, {
        // Processing Mode's choices are stored in sessions by index, so their order never changes (ADR 0003). Hosts can't
        // automate it: a switch changes the latency the host compensates for, and fades the output out and in.
        Choice { processingModeId, "Processing Mode", { "Zero Latency", "High Quality" }, static_cast<int> (defaults.processingMode), false },
        Float { lookaheadId, "Lookahead", linear (ranges::lookahead), defaults.lookaheadMs, fixedText (2, "ms") },
        // Oversampling's choices are stored by index too, so their order never changes (ADR 0003). The setting is kept as
        // stored at any sample rate; one over the rate's cap plays the cap (comp1/Latency.h's maxOversampling). Hosts can't
        // automate it: a change fades the nonlinear stages' residual out and in.
        Choice { oversamplingId, "Oversampling", { "1x", "2x", "4x", "8x" }, static_cast<int> (defaults.oversampling), false },
        // Not JUCE's bypass parameter (the processor doesn't override getBypassParameter()), so the host's own bypass
        // stays separate from it.
        Bool { globalBypassId, "Global Bypass", defaults.globalBypass },
    });
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { autoThresholdId, 2 },
                                                           "Auto Threshold", defaults.autoThreshold));
    plugkit::ui::addInputParameters (layout, 3);
    plugkit::ui::addMixParameter (layout, 3);
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters)
    : character (parameters.getRawParameterValue (characterId)),
      colourEnabled (parameters.getRawParameterValue (colourEnabledId)),
      autoThreshold (parameters.getRawParameterValue (autoThresholdId)),
      threshold (parameters.getRawParameterValue (thresholdId)),
      ratio (parameters.getRawParameterValue (ratioId)),
      knee (parameters.getRawParameterValue (kneeId)),
      attack (parameters.getRawParameterValue (attackId)),
      release (parameters.getRawParameterValue (releaseId)),
      autoRelease (parameters.getRawParameterValue (autoReleaseId)),
      hold (parameters.getRawParameterValue (holdId)),
      colour (parameters.getRawParameterValue (colourId)),
      autoGain (parameters.getRawParameterValue (autoGainId)),
      output (parameters, outputParameterIds()),
      detectionSource (parameters.getRawParameterValue (detectionSourceId)),
      highPassOn (parameters.getRawParameterValue (detectionHighPassOnId)),
      highPassFrequency (parameters.getRawParameterValue (detectionHighPassFrequencyId)),
      highPassSlope (parameters.getRawParameterValue (detectionHighPassSlopeId)),
      lowPassOn (parameters.getRawParameterValue (detectionLowPassOnId)),
      lowPassFrequency (parameters.getRawParameterValue (detectionLowPassFrequencyId)),
      lowPassSlope (parameters.getRawParameterValue (detectionLowPassSlopeId)),
      bandOn (parameters.getRawParameterValue (detectionBandOnId)),
      bandShape (parameters.getRawParameterValue (detectionBandShapeId)),
      bandFrequency (parameters.getRawParameterValue (detectionBandFrequencyId)),
      bandGain (parameters.getRawParameterValue (detectionBandGainId)),
      bandQ (parameters.getRawParameterValue (detectionBandQId)),
      stereoPlacement (parameters.getRawParameterValue (stereoPlacementId)),
      processingMode (parameters.getRawParameterValue (processingModeId)),
      lookahead (parameters.getRawParameterValue (lookaheadId)),
      oversampling (parameters.getRawParameterValue (oversamplingId)),
      globalBypass (parameters.getRawParameterValue (globalBypassId)),
      inputGain (parameters.getRawParameterValue (inputGainId)),
      inputPan (parameters.getRawParameterValue (inputPanId)),
      mix (parameters.getRawParameterValue (mixId))
{
}

Settings SettingsReader::read() const
{
    const auto plain = [] (const std::atomic<float>* value) { return static_cast<double> (value->load (std::memory_order_relaxed)); };
    const auto out = output.read();
    const auto on = [] (const std::atomic<float>* value) { return isOn (*value); };
    // A choice's index, as its enum, the choices in the enum's order up to last.
    const auto choice = [&plain]<typename Choice> (const std::atomic<float>* value, Choice last) {
        return static_cast<Choice> (std::clamp (static_cast<int> (std::lround (plain (value))), 0, static_cast<int> (last)));
    };
    // Each band's filter starts from the defaults, which hold what no host parameter sets (the cuts' Q, the shelves'
    // Slope).
    DetectionEq eq;
    eq.highPass.on = on (highPassOn);
    eq.highPass.filter.frequency = plain (highPassFrequency);
    eq.highPass.filter.slope = plain (highPassSlope);
    eq.lowPass.on = on (lowPassOn);
    eq.lowPass.filter.frequency = plain (lowPassFrequency);
    eq.lowPass.filter.slope = plain (lowPassSlope);
    eq.freeBand.on = on (bandOn);
    eq.freeBand.filter.shape = shapeOf (choice (bandShape, FreeBandShape::HighShelf));
    eq.freeBand.filter.frequency = plain (bandFrequency);
    eq.freeBand.filter.gain = plain (bandGain);
    eq.freeBand.filter.q = plain (bandQ);
    return { .character = choice (character, Character::Opto),
             .autoThreshold = on (autoThreshold),
             .thresholdDb = plain (threshold),
             .ratio = plain (ratio),
             .kneeDb = plain (knee),
             .attackMs = plain (attack),
             .releaseMs = plain (release),
             .autoRelease = on (autoRelease),
             .holdMs = plain (hold),
             .colour = plain (colour),
             .colourEnabled = on (colourEnabled),
             .autoGain = on (autoGain),
             .outputGainDb = out.gainDb,
             .outputPan = out.pan,
             .panMode = out.panMode,
             .phaseInvert = out.phaseInvert,
             .detectionSource = choice (detectionSource, DetectionSource::External),
             .detectionEq = eq,
             .stereoPlacement = choice (stereoPlacement, StereoPlacement::DualMono),
             .processingMode = choice (processingMode, ProcessingMode::HighQuality),
             .lookaheadMs = plain (lookahead),
             .oversampling = choice (oversampling, Oversampling::x8),
             .globalBypass = on (globalBypass),
             .inputGainDb = plain (inputGain),
             .inputPan = plain (inputPan) / 100.0,
             .mix = plain (mix) / 100.0 };
}

} // namespace comp1::parameters
