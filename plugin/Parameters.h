#pragma once

#include "comp1/Settings.h"
#include "plugkit/ui/OutputParameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace comp1::parameters
{

// Parameter IDs are stable: hosts store them in sessions and automation, so they never change.
inline const juce::String styleId { "style" };
inline const juce::String compId { "comp" };
inline const juce::String autoThresholdId { "auto_threshold" };
inline const juce::String compFollowId { "comp_follow" };
inline const juce::String thresholdId { "threshold" };
inline const juce::String ratioId { "ratio" };
inline const juce::String kneeId { "knee" };
inline const juce::String attackId { "attack" };
inline const juce::String releaseId { "release" };
inline const juce::String autoReleaseId { "auto_release" };
inline const juce::String holdId { "hold" };
inline const juce::String rangeId { "range" };
inline const juce::String colourId { "colour" };
inline const juce::String autoGainId { "auto_gain" };
inline const juce::String saturationId { "saturation" };
inline const juce::String driveId { "drive" };
inline const juce::String saturationPositionId { "saturation_position" };
inline const juce::String dryId { "dry" };
inline const juce::String wetId { "wet" };
inline const juce::String outputGainId { "output_gain" };
// The Output section's other parameters, plugkit's with eq1's IDs (plugkit::ui::addOutputParameters).
inline const juce::String outputPanId { "output_pan" };
inline const juce::String panModeId { "pan_mode" };
inline const juce::String phaseInvertId { "phase_invert" };
inline const juce::String limiterId { "limiter" };
inline const juce::String ceilingId { "ceiling" };
inline const juce::String detectionSourceId { "detection_source" };
inline const juce::String detectionHighPassOnId { "detection_high_pass_on" };
inline const juce::String detectionHighPassFrequencyId { "detection_high_pass_frequency" };
inline const juce::String detectionHighPassSlopeId { "detection_high_pass_slope" };
inline const juce::String detectionLowPassOnId { "detection_low_pass_on" };
inline const juce::String detectionLowPassFrequencyId { "detection_low_pass_frequency" };
inline const juce::String detectionLowPassSlopeId { "detection_low_pass_slope" };
inline const juce::String detectionBandOnId { "detection_band_on" };
inline const juce::String detectionBandShapeId { "detection_band_shape" };
inline const juce::String detectionBandFrequencyId { "detection_band_frequency" };
inline const juce::String detectionBandGainId { "detection_band_gain" };
inline const juce::String detectionBandQId { "detection_band_q" };
inline const juce::String stereoPlacementId { "stereo_placement" };
inline const juce::String stereoLinkId { "stereo_link" };
inline const juce::String processingModeId { "processing_mode" };
inline const juce::String lookaheadId { "lookahead" };
inline const juce::String gateId { "gate" };
inline const juce::String gateThresholdId { "gate_threshold" };
inline const juce::String gateRangeId { "gate_range" };
inline const juce::String gateAttackId { "gate_attack" };
inline const juce::String gateReleaseId { "gate_release" };
inline const juce::String gateHoldId { "gate_hold" };
inline const juce::String gatePositionId { "gate_position" };
inline const juce::String oversamplingId { "oversampling" };
inline constexpr const char* inputGainId = "input_gain";
inline constexpr const char* inputPanId = "input_pan";
inline constexpr const char* mixId = "mix";
inline const juce::String globalBypassId { "global_bypass" };

// Every host parameter, in the order hosts list them: Style first, then Detection Source, the Detection EQ, Stereo Placement and Stereo
// Link, then the Gate's, then the compressor's (Comp and Comp Follow first), then Saturation's, then Dry and Wet, then Output Gain and the Limiter's,
// as the signal meets them; then the whole plugin's, Processing Mode, Lookahead, Oversampling and Global Bypass.
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// What the control for the host parameter with ID id does, in a line, for the help strip (staple::setHelp): what it
// does and what turning it up does. Empty for an ID with none (Global Bypass and the Output popover's, which plugkit's
// controls explain themselves).
juce::String helpOf (const juce::String& id);

// The host parameter whose ID is id, one of those above: what every control and display that edits or reads one
// looks it up through.
juce::RangedAudioParameter& parameterOf (juce::AudioProcessorValueTreeState& parameters, const juce::String& id);

// Whether the Processing Mode is High Quality, read from any thread.
bool inHighQuality (juce::AudioProcessorValueTreeState& parameters);

// Whether an on/off host parameter, from its raw value, is on (or a two-way choice is at its second), read from any
// thread: the one rule every reader of a switch uses.
inline bool isOn (const std::atomic<float>& value) { return value.load (std::memory_order_relaxed) >= 0.5f; }

// Whether Global Bypass is on, read from any thread.
bool inGlobalBypass (juce::AudioProcessorValueTreeState& parameters);

// The Output section's IDs for plugkit's addOutputParameters and OutputParameterReader: eq1's, without Auto Gain, as
// comp1 adds its own (it compensates the Wet path alone, from the compressor's settings, and keeps its place); the
// output popover attaches to it under eq1's same ID.
inline plugkit::ui::OutputParameterIds outputParameterIds() { return plugkit::ui::OutputParameterIds::withoutAutoGain(); }

// The host parameters as Settings, each resolved once. Reads from any thread, with no allocation or lock.
class SettingsReader
{
public:
    explicit SettingsReader (juce::AudioProcessorValueTreeState& parameters);

    Settings read() const;

private:
    std::atomic<float>* style;
    std::atomic<float>* gate;
    std::atomic<float>* gateThreshold;
    std::atomic<float>* gateRange;
    std::atomic<float>* gateAttack;
    std::atomic<float>* gateRelease;
    std::atomic<float>* gateHold;
    std::atomic<float>* gatePosition;
    std::atomic<float>* comp;
    std::atomic<float>* compFollow;
    std::atomic<float>* autoThreshold;
    std::atomic<float>* threshold;
    std::atomic<float>* ratio;
    std::atomic<float>* knee;
    std::atomic<float>* attack;
    std::atomic<float>* release;
    std::atomic<float>* autoRelease;
    std::atomic<float>* hold;
    std::atomic<float>* range;
    std::atomic<float>* colour;
    std::atomic<float>* autoGain;
    std::atomic<float>* saturation;
    std::atomic<float>* drive;
    std::atomic<float>* saturationPosition;
    std::atomic<float>* dry;
    std::atomic<float>* wet;
    plugkit::ui::OutputParameterReader output;
    std::atomic<float>* limiter;
    std::atomic<float>* ceiling;
    std::atomic<float>* detectionSource;
    std::atomic<float>* highPassOn;
    std::atomic<float>* highPassFrequency;
    std::atomic<float>* highPassSlope;
    std::atomic<float>* lowPassOn;
    std::atomic<float>* lowPassFrequency;
    std::atomic<float>* lowPassSlope;
    std::atomic<float>* bandOn;
    std::atomic<float>* bandShape;
    std::atomic<float>* bandFrequency;
    std::atomic<float>* bandGain;
    std::atomic<float>* bandQ;
    std::atomic<float>* stereoPlacement;
    std::atomic<float>* stereoLink;
    std::atomic<float>* processingMode;
    std::atomic<float>* lookahead;
    std::atomic<float>* oversampling;
    std::atomic<float>* globalBypass;
    std::atomic<float>*inputGain, *inputPan, *mix;
};

} // namespace comp1::parameters
