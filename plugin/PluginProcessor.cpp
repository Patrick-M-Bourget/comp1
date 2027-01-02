#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "comp1/AutoGain.h"
#include "comp1/Latency.h"
#include "plugkit/ui/EditHistory.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace comp1
{

namespace
{
// The display tab, a view property the session saves, by its name in displayTabs, and restore takes off. The property's
// name is permanent once released: sessions keep it.
const juce::Identifier displayTabProperty { "display_tab" };

// A display tab as the session saves it, and back: anything else, a session saved without one included, is Level. So
// is each retired name (DisplayTabRow), a tab older sessions hold that the display no longer has.
juce::String savedTab (DisplayTab tab)
{
    return displayTabs[rowOf (tab)].savedName;
}

DisplayTab tabSaved (const juce::String& saved)
{
    for (const auto& row : displayTabs)
        if (saved == row.savedName)
            return row.tab;
    return DisplayTab::level;
}

plugkit::ui::Session::View sessionView (View view) { return view == View::compact ? plugkit::ui::Session::View::compact : plugkit::ui::Session::View::full; }

// Keep threshold and tracking changes in the same undo step.
void setAsOneEdit (juce::AudioProcessorValueTreeState& parameters,
                   plugkit::ui::EditHistory& history,
                   const std::vector<std::pair<juce::String, float>>& writes)
{
    std::vector<plugkit::ui::NewValue> values;
    for (const auto& [id, plain] : writes)
    {
        auto* parameter = parameters.getParameter (id);
        // Avoid an automation gesture when Learn leaves a fixed threshold in place.
        if (id == comp1::parameters::autoThresholdId && plain < 0.5f && parameter->getValue() < 0.5f)
            continue;
        values.push_back ({ parameter, parameter->convertTo0to1 (plain) });
    }
    history.setAsOneEdit (values);
}

// Each Factory Preset's group in the Preset browser (Factory/Group) and its one-line Try note, shown under the
// browser's list while it is highlighted, in the order the browser lists them: Default, then the groups by job.
struct FactoryPresetInfo
{
    const char* name; // the file's name without the extension, UTF-8
    const char* group;
    const char* hint;
};

const std::vector<FactoryPresetInfo>& factoryPresetInfo()
{
    static const std::vector<FactoryPresetInfo> info {
        { "Default", "", "Play four representative seconds. Learn previews Clean peak control. Apply only after review." },
        { "Vocals \u2013 Gentle Levelling", "Vocals", "Lower Threshold until the loudest words sit back." },
        { "Vocals \u2013 Vocal Control", "Vocals", "Learn previews Clean 4:1 peak control. Review the changes before you apply." },
        { "Vocals \u2013 Upfront", "Vocals", "Increase Attack to bring consonants forward." },
        { "Vocals \u2013 De-Esser", "Vocals", "Listen to the detector and tune Low Cut to the sibilance." },
        { "Drums \u2013 Kick Punch", "Drums", "Slow Attack for more impact." },
        { "Drums \u2013 Snare Snap", "Drums", "Raise Ratio to bring the body closer to the attack." },
        { "Drums \u2013 Parallel Crush", "Drums", "Blend the compressed sound with Mix in Output." },
        { "Bass \u2013 Smooth Bass", "Bass", "Adjust Release so the next note starts clearly." },
        { "Bass \u2013 Tight Bass", "Bass", "Shorten Attack to tame the pick." },
        { "Bass \u2013 Duck Under Kick (Sidechain)", "Bass", "Route the kick to the sidechain and adjust Release to the groove." },
        { "Guitar \u2013 Acoustic Even", "Guitar", "Lengthen Attack for more string definition." },
        { "Keys \u2013 Piano Natural", "Keys", "Adjust Release to follow the sustain." },
        { "Mix Bus \u2013 Gentle Glue", "Mix Bus", "Use Ratio for subtle control of loud sections." },
        { "Mix Bus \u2013 Transparent Control", "Mix Bus", "Aim for gentle gain reduction on peaks." },
        { "Utility \u2013 Duck Under Voice (Sidechain)", "Utility", "Send the voice to the sidechain and set Threshold to dip the music." },
        { "Utility \u2013 Kick Pump (Sidechain)", "Utility", "Send the kick to the sidechain and time Release to the beat." },
    };
    return info;
}

// The Factory Presets the plugin bundles (presets/factory), each named by its file's name without the extension, in
// factoryPresetInfo()'s order and with its group and Try note (plugkit's PresetLibrary::bundledFactoryPresets). The
// names are UTF-8, as they hold an en dash ("Vocals \u2013 Gentle Levelling"). A file the table leaves out comes last, in
// no group.
std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> factoryPresets (const juce::String& fileExtension)
{
    std::vector<plugkit::ui::PresetLibrary::FactoryPresetInfo> table;
    for (const auto& [name, group, hint] : factoryPresetInfo())
        table.push_back ({ group, name, hint, name });
    return plugkit::ui::PresetLibrary::bundledFactoryPresets (
        { FactoryPresets::namedResourceListSize, FactoryPresets::namedResourceList, FactoryPresets::originalFilenames, FactoryPresets::getNamedResource },
        fileExtension,
        table);
}

plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder)
{
    plugkit::ui::Session::Config config;
    config.productName = "comp1";
    // The root type is the saved state's, comp1. The extension and the type are permanent once released: a
    // Preset file keeps both.
    config.presetFileExtension = ".comp1preset";
    config.factoryPresets = factoryPresets (config.presetFileExtension);
    config.stateVersion = PluginProcessor::stateVersion;
    // Each view's window: the Session sizes the editor to the one it shows (Session::View).
    config.window = PluginProcessor::expandedWindow;
    config.compactWindow = PluginProcessor::compactWindow;
    config.sharedViewSize = false;
    config.userSettingsFile = std::move (userSettingsFile);
    config.presetFolder = std::move (presetFolder);
    return config;
}
} // namespace

PluginProcessor::PluginProcessor() : PluginProcessor (plugkit::ui::UserSettings::defaultFile ("comp1"), {}) {}

PluginProcessor::PluginProcessor (juce::File userSettingsFile, juce::File presetFolder)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "comp1", parameters::createLayout()),
      sessionState (*this, parameters, sessionConfig (std::move (userSettingsFile), std::move (presetFolder)))
{
    learnListener.prepare (getParameters().size());
    addListener (&learnListener);
    parameters.addParameterListener (parameters::processingModeId, &processingModeListener);
}

PluginProcessor::~PluginProcessor()
{
    removeListener (&learnListener);
    parameters.removeParameterListener (parameters::processingModeId, &processingModeListener);
}

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    learnCapture.invalidate();
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, getMainBusNumOutputChannels());
    // Undo may arrive before the first block after a new prepare.
    if ((learnEdit.load() & 1u) == 0) publishedSettings = reader.read();
    publishedSincePrepare = false;
    learnCapture.prepare (sampleRate);
    preparedSampleRate = sampleRate;
    reportLatency();
}

void PluginProcessor::reportLatency()
{
    // Before the first prepareToPlay() there is no sample rate to report a latency at; prepareToPlay() reports it.
    if (const double sampleRate = preparedSampleRate; sampleRate > 0.0)
        setLatencySamples (comp1::latencySamples (reader.read().processingMode, sampleRate));
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono and stereo tracks, the same in and out, with a stereo, mono or no Sidechain.
    const auto& main = layouts.getMainOutputChannelSet();
    const auto sidechain = layouts.getChannelSet (true, 1);
    return layouts.getMainInputChannelSet() == main
           && (main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo())
           && (sidechain.isDisabled() || sidechain == juce::AudioChannelSet::mono() || sidechain == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, false);
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, true);
}

void PluginProcessor::play (juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    // Host Automation arrives on the audio thread, so the Settings are read here, once per block, and handed over
    // only when it differs from the last one. Detection Audition, held by the editor, rides along, and so does the
    // host's bypass, as Global Bypass.
    // An Apply may notify several host parameters across one audio block.
    // Use the last whole snapshot on overlap. Never spin or wait for the editor.
    const auto before = learnEdit.load();
    auto settings = reader.read();
    if ((before & 1u) != 0 || before != learnEdit.load())
        settings = publishedSettings;
    settings.detectionAudition = detectionAudition();
    settings.globalBypass = settings.globalBypass || hostBypassed;
    // Release on the audio block that loses the key, even before the editor refreshes.
    if (settings.detectionAudition && (settings.globalBypass
        || (settings.detectionSource == plugkit::dynamics::DetectionSource::External && getChannelCountOfBus (true, 1) == 0)))
    {
        setDetectionAudition (false);
        settings.detectionAudition = false;
    }
    // Suppress the audition and any fade still in flight from live playback.
    if (isNonRealtime())
    {
        settings.detectionAudition = false;
        engine.clearAuditionFade();
    }
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
    }

    auto main = getBusBuffer (buffer, false, 0);
    const auto sidechainBuffer = getBusBuffer (buffer, true, 1);
    const ConstAudioBlock sidechain { sidechainBuffer.getArrayOfReadPointers(), sidechainBuffer.getNumChannels(), sidechainBuffer.getNumSamples() };
    const auto request = learnCapture.request();
    if (learnCapture.clock().current (request) && ! learnCurrent (request))
        learnCapture.reject (request);
    learnCapture.before (request, settings, preparedSampleRate, main.getNumChannels(),
                  main.getNumSamples() > 0 ? main.getReadPointer (0) : nullptr,
                  main.getNumSamples(), isNonRealtime(),
                         main.getNumChannels() == 2 && main.getNumSamples() > 0 ? main.getReadPointer (1) : nullptr);
    engine.process ({ main.getArrayOfWritePointers(), main.getNumChannels(), main.getNumSamples() },
                    sidechain.numChannels > 0 ? &sidechain : nullptr);
}

Settings PluginProcessor::heldSettings() const { return reader.read(); }

clean::Curve PluginProcessor::playedCurve() const
{
    const auto settings = reader.read();
    auto curve = clean::playedCurveOf (settings);
    if (settings.autoThreshold)
        if (const double live = engine.effectiveThresholdDb(); std::isfinite (live))
            curve.thresholdDb = live;
    return curve;
}

bool PluginProcessor::autoThresholdOn() const
{
    return parameters::isOn (*parameters.getRawParameterValue (parameters::autoThresholdId));
}

double PluginProcessor::effectiveThresholdDb() const { return playedCurve().thresholdDb; }

void PluginProcessor::setAutoThreshold (bool enable)
{
    if (autoThresholdOn() == enable)
        return;
    if (enable)
        setAsOneEdit (parameters, sessionState.editHistory(), { { parameters::autoThresholdId, 1.0f } });
    else
        setAsOneEdit (parameters, sessionState.editHistory(),
                      { { parameters::thresholdId, static_cast<float> (effectiveThresholdDb()) },
                        { parameters::autoThresholdId, 0.0f } });
}

double PluginProcessor::appliedAutoGainDb() const
{
    const auto settings = reader.read();
    if (! settings.autoGain)
        return 0.0;
    return autogain::estimateDb (clean::playedCurveOf (settings),
                                 { .attackMs = settings.attackMs,
                                   .releaseMs = settings.releaseMs,
                                   .holdMs = settings.holdMs,
                                   .autoRelease = settings.autoRelease,
                                   .character = settings.character });
}

View PluginProcessor::view() const
{
    return sessionState.view() == plugkit::ui::Session::View::compact ? View::compact : View::expanded;
}

void PluginProcessor::setView (View shown) { sessionState.setView (sessionView (shown)); }

juce::Point<int> PluginProcessor::hiddenViewSize() const
{
    return sessionState.editorSize (sessionView (view() == View::compact ? View::expanded : View::compact));
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // The host can save synchronously inside a parameter notification. Do
    // not wait for Apply to finish or snapshot a half-applied parameter tree.
    // Never hold saveLock across Session/APVTS calls or host notifications.
    for (;;)
    {
        const auto serial = learnEdit.load();
        if ((serial & 1u) != 0)
        {
            const juce::ScopedLock lock (saveLock);
            if (serial != learnEdit.load()) continue;
            destData = beforeLearn;
            return;
        }
        auto state = sessionState.saved();
        state.setProperty (displayTabProperty, savedTab (displayTab()), nullptr);
        if (serial != learnEdit.load()) continue;
        if (const auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
        return;
    }
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    learnCapture.invalidate();
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    setDetectionAudition (false);
    clearClipLights();
    sessionState.restore (juce::ValueTree::fromXml (*xml), [this] (juce::ValueTree& state) {
        setDisplayTab (tabSaved (state.getProperty (displayTabProperty).toString()));
        state.removeProperty (displayTabProperty, nullptr);
    });
    reportLatency();
}

} // namespace comp1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new comp1::PluginProcessor();
}
