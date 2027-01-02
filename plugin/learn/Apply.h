#pragma once

#include "../PluginProcessor.h"
#include "plugkit/ui/EditHistory.h"
#include "plugkit/ui/ValueText.h"

namespace comp1::learn
{
// Only the final private render sees the projection. The worker owns a copy
// of the linear range and the decoded settings, never any host parameters.
struct Proposal
{
    struct Change { juce::RangedAudioParameter* parameter; float before, after; };
    std::vector<Change> changes;
    Projection project;
    juce::String summary;

    Proposal (PluginProcessor& owner, const Settings& source, double requested)
    {
        using namespace parameters;
        if (source.processingMode != ProcessingMode::ZeroLatency || source.phaseInvert
            || source.panMode != Settings{}.panMode || source.inputGainDb != 0 || source.inputPan != 0
            || source.outputGainDb != 0 || source.outputPan != 0 || source.mix != 1)
        {
            summary = "Preview only. Use Zero Latency, unity input and output, centred L/R pan, normal polarity and 100% wet to apply.";
            return;
        }
        juce::StringArray names;
        auto& state = owner.parameterState();
        const auto change = [&] (const juce::String& id, float plain)
        {
            auto& p = parameterOf (state, id);
            // APVTS updates its raw value by reading the parameter back.
            const float before = p.getValue(), normalized = p.convertTo0to1 (plain);
            const auto after = p.convertTo0to1 (p.convertFrom0to1 (normalized));
            if (! juce::exactlyEqual (before, after))
            {
                changes.push_back ({ &p, before, after });
                names.add (p.getName (64));
            }
            else
                return state.getRawParameterValue (id)->load();
            return p.convertFrom0to1 (after);
        };
        Settings target = source;
        target.character = static_cast<Character> (static_cast<int> (change (characterId, 0)));
        target.thresholdDb = change (thresholdId, static_cast<float> (requested));
        target.autoThreshold = change (autoThresholdId, 0) > 0;
        target.ratio = change (ratioId, 4);
        target.kneeDb = change (kneeId, 6);
        target.attackMs = change (attackId, 10);
        target.holdMs = change (holdId, 0);
        target.releaseMs = change (releaseId, 100);
        target.autoRelease = change (autoReleaseId, 0) > 0;
        target.colour = change (colourId, 0);
        target.autoGain = change (autoGainId, 0) > 0;
        target.detectionEq.highPass.on = change (detectionHighPassOnId, 0) > 0;
        target.detectionEq.lowPass.on = change (detectionLowPassOnId, 0) > 0;
        target.detectionEq.freeBand.on = change (detectionBandOnId, 0) > 0;
        const auto range = parameterOf (state, thresholdId).getNormalisableRange();
        const auto currentThreshold = parameterOf (state, thresholdId).getValue();
        project = [target, range, currentThreshold, held = source.thresholdDb] (double db) mutable
        {
            const auto requestedValue = range.convertTo0to1 (static_cast<float> (db));
            const auto value = range.convertTo0to1 (range.convertFrom0to1 (requestedValue));
            target.thresholdDb = juce::exactlyEqual (currentThreshold, value) ? held : range.convertFrom0to1 (value);
            return target;
        };
        using plugkit::ui::valueText::signedDb;
        summary = "Clean 4:1   |   Manual threshold " + signedDb (target.thresholdDb, { .decimals = 6 })
            + "   |   Knee 6 dB\nAttack 10 ms   |   Hold 0 ms   |   Manual release 100 ms"
              "\nInternal key, detection EQ off, colour 0%, Auto Gain off"
              "\nZero Latency, unity I/O, centred L/R, normal polarity, 100% wet\n"
            + (names.isEmpty() ? juce::String ("Already set. No changes.") : "Changes: " + names.joinIntoString (", "));
    }
};
}
