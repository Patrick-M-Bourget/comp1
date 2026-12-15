#include "Parameters.h"

#include "comp1/Style.h"
#include "plugkit/ui/ParameterTable.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <algorithm>
#include <cmath>
#include <limits>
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

// Ratio, 1:1 to ∞:1: the travel is the square of 1 - 1/Ratio, the share of the level over Threshold taken off. So ∞:1
// sits at the top, reached exactly, and the low Ratios, where a step is heard most, get the most travel (2:1 at a
// quarter, 4:1 just past half). The maths runs in double, as plugkit's logarithmic travel does.
juce::NormalisableRange<float> ratioRange()
{
    return { static_cast<float> (parameterRanges::ratio.low),
             static_cast<float> (parameterRanges::ratio.high),
             [] (float, float, float normalised) {
                 return static_cast<float> (1.0 / (1.0 - std::sqrt (double { normalised })));
             },
             [] (float, float, float value) {
                 const double taken = 1.0 - 1.0 / double { value };
                 return static_cast<float> (taken * taken);
             },
             [] (float, float, float value) { return value; } };
}

// A level in dB down to Off, Dry's and Wet's: the travel is even in dB from levelTravelFloorDb at its bottom to the
// range's top, and its bottom is Off (-inf), reached exactly, so a host's 0 is Off. At the floor, a path summed with
// the other at unity moves the level by under 0.03 dB. The floor makes the span 64 dB, a power of two, so 0 dB, the
// default Wet, and every quarter dB sit at travel a float holds exactly, and pass through it unrounded. The maths
// runs in double, as plugkit's logarithmic travel does.
constexpr double levelTravelFloorDb = -52.0;
juce::NormalisableRange<float> levelRange (ParameterRange range)
{
    const double span = range.high - levelTravelFloorDb;
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [span] (float, float, float normalised) {
                 return normalised <= 0.0f ? -std::numeric_limits<float>::infinity()
                                           : static_cast<float> (levelTravelFloorDb + span * double { normalised });
             },
             [span] (float, float, float value) {
                 if (value <= levelTravelFloorDb)
                     return 0.0f;
                 return static_cast<float> (std::min (1.0, (double { value } - levelTravelFloorDb) / span));
             },
             [] (float, float, float value) { return value <= levelTravelFloorDb ? -std::numeric_limits<float>::infinity() : value; } };
}

// Ceiling's text with ValueText's minus sign (U+2212), as every value in the suite is written: "−3.00", in dBFS.
// Typed text reads either minus sign, with or without the unit.
juce::AudioParameterFloatAttributes ceilingText()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("dBFS")
        .withStringFromValueFunction ([] (float value, int) { return plugkit::ui::valueText::signedDb (value, { .decimals = 2, .unit = false, .plus = false }); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const auto parsed = staple::parseValue (text, "dBFS");
            return parsed.has_value() ? static_cast<float> (*parsed) : text.getFloatValue();
        });
}

// Ratio's text: ∞ at the top, which inf reads as too.
juce::AudioParameterFloatAttributes ratioText()
{
    static const juce::String infinitySign { juce::CharPointer_UTF8 ("\xe2\x88\x9e") };
    return juce::AudioParameterFloatAttributes()
        .withLabel (":1")
        .withStringFromValueFunction ([] (float value, int) { return std::isinf (value) ? infinitySign : juce::String (value, 2); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const auto trimmed = text.trim();
            if (trimmed == infinitySign || trimmed.equalsIgnoreCase ("inf"))
                return std::numeric_limits<float>::infinity();
            return trimmed.getFloatValue();
        });
}

// A level's text: Off at -inf, which "Off" and "-inf" read as too; dB elsewhere.
juce::AudioParameterFloatAttributes levelText()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("dB")
        .withStringFromValueFunction ([] (float value, int) { return std::isinf (value) ? juce::String ("Off") : juce::String (value, 2); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const auto trimmed = text.trim();
            if (trimmed.equalsIgnoreCase ("off") || trimmed.equalsIgnoreCase ("-inf"))
                return -std::numeric_limits<float>::infinity();
            return trimmed.getFloatValue();
        });
}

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
        { styleId, "The compressor's character: Clean, VCA, FET, Opto, Vocal, Instrument, Bus or Drums. Picking one sets its controls to suit." },
        { detectionSourceId, "What the detector listens to: the track itself, or a sidechain from your DAW." },
        { detectionHighPassOnId, "Turns the detector's high-pass on or off, so bass pushes it less." },
        { detectionHighPassFrequencyId, "Below this the detector hears less; turn up so bass pumps it less." },
        { detectionHighPassSlopeId, "How steeply the detector's high-pass cuts; higher is steeper." },
        { detectionLowPassOnId, "Turns the detector's low-pass on or off, so bright hits push it less." },
        { detectionLowPassFrequencyId, "Above this the detector hears less; turn down so bright hits push it less." },
        { detectionLowPassSlopeId, "How steeply the detector's low-pass cuts; higher is steeper." },
        { detectionBandOnId, "Turns the detector's own EQ band on or off, to make it react more or less to one range." },
        { detectionBandShapeId, "The detector band's shape: Bell, Low Shelf or High Shelf." },
        { detectionBandFrequencyId, "Where the detector's band sits." },
        { detectionBandGainId, "Boost to make it react more to that range; cut to make it react less." },
        { detectionBandQId, "How narrow the detector's band is; higher is narrower." },
        { stereoPlacementId, "What it compresses: both sides, only the Mid (the centre), or only the Side." },
        { stereoLinkId, "How much the two sides share one detector; up holds the stereo image, down lets each side move alone." },
        { gateId, "Turns the Gate on or off: it turns down the quiet parts between notes." },
        { gateThresholdId, "Sound below this is turned down; turn up to gate more." },
        { gateRangeId, "How far the Gate turns sound down; more is quieter." },
        { gateAttackId, "How fast the Gate opens; longer softens the start of notes." },
        { gateReleaseId, "How fast the Gate closes; longer lets tails ring." },
        { gateHoldId, "How long the Gate stays open before it starts closing." },
        { gatePositionId, "Whether the Gate comes before (Pre) or after (Post) the compressor." },
        { compId, "How much it squeezes; up compresses harder. While Comp Follow is on it sets Threshold and Ratio." },
        { compFollowId, "While lit, Comp sets Threshold and Ratio for you; touching either turns it off." },
        { thresholdId, "The level where it starts to squeeze; drag down to compress more of the signal." },
        { ratioId, juce::String::fromUTF8 ("How hard it squeezes above Threshold; higher is firmer, \xe2\x88\x9e:1 limits.") },
        { kneeId, "How gently it starts: a softer knee eases in around Threshold." },
        { attackId, "How fast it grabs; shorter catches more of each hit's front." },
        { releaseId, "How fast it lets go; longer is smoother, shorter is punchier." },
        { autoReleaseId, "While lit, Release follows the music." },
        { holdId, "How long it holds the squeeze before Release begins." },
        { rangeId, "The most it will turn down; more lets it take more." },
        { colourId, "The Style's own distortion, which grows as it squeezes; up adds more." },
        { saturationId, "Turns Saturation on or off." },
        { driveId, "How hard it saturates; up adds more distortion." },
        { saturationPositionId, "Whether Saturation comes before or after the compressor." },
        { processingModeId, "Zero Latency, or High Quality with Lookahead and Oversampling, which add latency." },
        { lookaheadId, "How early it sees peaks coming, so it catches them cleanly; adds latency." },
        { oversamplingId, "Runs the distortion at a higher rate for less aliasing; higher costs more CPU." },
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
    const auto& gate = defaults.gate;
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
        // Style: its choices are Style's, in its frozen order (ADR 0003), which sessions save by index. It sets the
        // Character the Engine plays (SettingsReader); choosing one through the Plugin Shell writes its defaults too
        // (PluginProcessor::chooseStyle). Hosts can't automate it: a Style arriving without its defaults would play a
        // Character at another Style's settings, and writing them would change many parameters during playback (ADR 0002).
        Choice { styleId, "Style", { "Clean", "VCA", "FET", "Opto", "Vocal", "Instrument", "Bus", "Drums" }, static_cast<int> (Style::Clean), false },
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
        // Its choices are StereoPlacement's, in its order, which sessions save by index: comp1 offers Stereo, Mid and Side.
        Choice { stereoPlacementId, "Stereo Placement", { "Stereo", "Mid", "Side" }, static_cast<int> (defaults.stereoPlacement) },
        Float { stereoLinkId, "Stereo Link", linear (ranges::stereoLink), defaults.stereoLink, fixedText (1, "%") },
        // The Gate: its ranges and travel are the compressor's controls of the same names'. Gate Position's choices are
        // GatePosition's, stored in sessions by index, so their order never changes (ADR 0003).
        Bool { gateId, "Gate", gate.on },
        Float { gateThresholdId, "Gate Threshold", linear (ranges::threshold), gate.thresholdDb, fixedText (2, "dB") },
        Float { gateRangeId, "Gate Range", linear (ranges::range), gate.rangeDb, fixedText (2, "dB") },
        Float { gateAttackId, "Gate Attack", logarithmic (ranges::attack), gate.attackMs, fixedText (3, "ms") },
        Float { gateReleaseId, "Gate Release", logarithmic (ranges::release), gate.releaseMs, fixedText (1, "ms") },
        Float { gateHoldId, "Gate Hold", table::skewed (ranges::hold, 50.0), gate.holdMs, fixedText (1, "ms") },
        Choice { gatePositionId, "Gate Position", { "Pre", "Post" }, static_cast<int> (defaults.gatePosition) },
        // Comp and Comp Follow first (ADR 0004): while Comp Follow is on, Comp sets Threshold and Ratio along the Style's
        // Comp Curve, and the stored Threshold and Ratio below it are ignored. Both are automatable, so a session
        // that switches Comp Follow mid-song plays back the same way every time.
        Float { compId, "Comp", linear (ranges::comp), defaults.comp, fixedText (1, "%") },
        Bool { compFollowId, "Comp Follow", defaults.compFollow },
        Float { thresholdId, "Threshold", linear (ranges::threshold), defaults.thresholdDb, fixedText (2, "dB") },
        Float { ratioId, "Ratio", ratioRange(), defaults.ratio, ratioText() },
        Float { kneeId, "Knee", linear (ranges::knee), defaults.kneeDb, fixedText (2, "dB") },
        Float { attackId, "Attack", logarithmic (ranges::attack), defaults.attackMs, fixedText (3, "ms") },
        Float { releaseId, "Release", logarithmic (ranges::release), defaults.releaseMs, fixedText (1, "ms") },
        Bool { autoReleaseId, "Auto Release", defaults.autoRelease },
        // Hold starts at 0 ms, which a log range can't reach; 50 ms sits at its centre.
        Float { holdId, "Hold", table::skewed (ranges::hold, 50.0), defaults.holdMs, fixedText (1, "ms") },
        Float { rangeId, "Range", linear (ranges::range), defaults.rangeDb, fixedText (2, "dB") },
        // Colour, the Character's own distortion, which Clean doesn't have; the Character itself is Style's.
        Float { colourId, "Colour", linear (ranges::colour), defaults.colour, fixedText (1, "%") },
        Bool { autoGainId, "Auto Gain", defaults.autoGain },
        // Saturation Position's choices are SaturationPosition's, stored in sessions by index, so their order never
        // changes (ADR 0003).
        Bool { saturationId, "Saturation", defaults.saturation },
        Float { driveId, "Drive", linear (ranges::drive), defaults.driveDb, fixedText (2, "dB") },
        Choice { saturationPositionId, "Saturation Position", { "Before", "After" }, static_cast<int> (defaults.saturationPosition) },
        // Dry and Wet, the levels the two paths are summed at.
        Float { dryId, "Dry", levelRange (ranges::dry), defaults.dryDb, levelText() },
        Float { wetId, "Wet", levelRange (ranges::wet), defaults.wetDb, levelText() },
    });
    // The Output section's, plugkit's (eq1's): Output Gain (-inf to +36 dB, 0 dB at its centre, which passes audio
    // through bit for bit), Output Pan, Pan Mode and Phase Invert, with eq1's IDs; Auto Gain is comp1's own, above.
    plugkit::ui::addOutputParameters (layout, outputParameterIds());
    table::addTo (layout, {
        // The Limiter, last: on or off, and its Ceiling, linear in dB.
        Bool { limiterId, "Limiter", defaults.limiter },
        Float { ceilingId, "Ceiling", linear (ranges::ceiling), defaults.ceilingDb, ceilingText() },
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
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters)
    : style (parameters.getRawParameterValue (styleId)),
      gate (parameters.getRawParameterValue (gateId)),
      gateThreshold (parameters.getRawParameterValue (gateThresholdId)),
      gateRange (parameters.getRawParameterValue (gateRangeId)),
      gateAttack (parameters.getRawParameterValue (gateAttackId)),
      gateRelease (parameters.getRawParameterValue (gateReleaseId)),
      gateHold (parameters.getRawParameterValue (gateHoldId)),
      gatePosition (parameters.getRawParameterValue (gatePositionId)),
      comp (parameters.getRawParameterValue (compId)),
      compFollow (parameters.getRawParameterValue (compFollowId)),
      threshold (parameters.getRawParameterValue (thresholdId)),
      ratio (parameters.getRawParameterValue (ratioId)),
      knee (parameters.getRawParameterValue (kneeId)),
      attack (parameters.getRawParameterValue (attackId)),
      release (parameters.getRawParameterValue (releaseId)),
      autoRelease (parameters.getRawParameterValue (autoReleaseId)),
      hold (parameters.getRawParameterValue (holdId)),
      range (parameters.getRawParameterValue (rangeId)),
      colour (parameters.getRawParameterValue (colourId)),
      autoGain (parameters.getRawParameterValue (autoGainId)),
      saturation (parameters.getRawParameterValue (saturationId)),
      drive (parameters.getRawParameterValue (driveId)),
      saturationPosition (parameters.getRawParameterValue (saturationPositionId)),
      dry (parameters.getRawParameterValue (dryId)),
      wet (parameters.getRawParameterValue (wetId)),
      output (parameters, outputParameterIds()),
      limiter (parameters.getRawParameterValue (limiterId)),
      ceiling (parameters.getRawParameterValue (ceilingId)),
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
      stereoLink (parameters.getRawParameterValue (stereoLinkId)),
      processingMode (parameters.getRawParameterValue (processingModeId)),
      lookahead (parameters.getRawParameterValue (lookaheadId)),
      oversampling (parameters.getRawParameterValue (oversamplingId)),
      globalBypass (parameters.getRawParameterValue (globalBypassId))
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
    const auto chosen = choice (style, Style::Drums);
    return { .gate = { .on = on (gate),
                       .thresholdDb = plain (gateThreshold),
                       .rangeDb = plain (gateRange),
                       .attackMs = plain (gateAttack),
                       .releaseMs = plain (gateRelease),
                       .holdMs = plain (gateHold) },
             .gatePosition = choice (gatePosition, GatePosition::Post),
             // Style alone decides the Character, and the Comp Curve.
             .character = characterOf (chosen),
             .comp = plain (comp),
             .compFollow = on (compFollow),
             .compCurve = compCurveOf (chosen),
             .thresholdDb = plain (threshold),
             .ratio = plain (ratio),
             .kneeDb = plain (knee),
             .attackMs = plain (attack),
             .releaseMs = plain (release),
             .autoRelease = on (autoRelease),
             .holdMs = plain (hold),
             .rangeDb = plain (range),
             .colour = plain (colour),
             .autoGain = on (autoGain),
             .saturation = on (saturation),
             .driveDb = plain (drive),
             .saturationPosition = choice (saturationPosition, SaturationPosition::After),
             .dryDb = plain (dry),
             .wetDb = plain (wet),
             .outputGainDb = out.gainDb,
             .outputPan = out.pan,
             .panMode = out.panMode,
             .phaseInvert = out.phaseInvert,
             .limiter = on (limiter),
             .ceilingDb = plain (ceiling),
             .detectionSource = choice (detectionSource, DetectionSource::External),
             .detectionEq = eq,
             .stereoPlacement = choice (stereoPlacement, StereoPlacement::Side),
             .stereoLink = plain (stereoLink),
             .processingMode = choice (processingMode, ProcessingMode::HighQuality),
             .lookaheadMs = plain (lookahead),
             .oversampling = choice (oversampling, Oversampling::x8),
             .globalBypass = on (globalBypass) };
}

} // namespace comp1::parameters
