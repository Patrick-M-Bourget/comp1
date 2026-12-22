// Check the actual factory library through the plugin and the engine.

#include "Measure.h"
#include "ParametersOnly.h"
#include "SessionHost.h"
#include "plugkit/ui/PresetSettings.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace
{

using FactoryPreset = plugkit::ui::PresetLibrary::FactoryPreset;
namespace ids = comp1::parameters;

std::vector<FactoryPreset> factoryPresets()
{
    const host::SessionHost host;
    return host.session.presetLibrary().factoryPresets();
}

// The Factory library's names are "<Category> – <Name>", with an en dash (U+2013).
const juce::String dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
const juce::String sidechainSuffix { " (Sidechain)" };

juce::String named (const char* utf8) { return juce::String::fromUTF8 (utf8); }

// A Preset as a Factory file holds it: a comp1 root at the current state version, with a PARAM for each setting.
FactoryPreset preset (const char* nameUtf8, std::initializer_list<std::pair<const juce::String, float>> settings = {})
{
    juce::ValueTree tree ("comp1");
    tree.setProperty ("version", comp1::PluginProcessor::stateVersion, nullptr);
    for (const auto& [id, value] : settings)
        tree.appendChild (juce::ValueTree ("PARAM").setProperty ("id", id, nullptr).setProperty ("value", value, nullptr), nullptr);
    return { named (nameUtf8), tree };
}

// The value a PARAM holds, as written in the file: a number, or inf or -inf for Ratio ∞:1 and Off.
float fileValue (const juce::ValueTree& setting)
{
    const auto text = setting.getProperty ("value").toString().trim();
    if (text == "inf")
        return std::numeric_limits<float>::infinity();
    if (text == "-inf")
        return -std::numeric_limits<float>::infinity();
    return static_cast<float> (text.getDoubleValue());
}

// The PARAM the Preset holds for id, or an invalid tree.
juce::ValueTree heldSetting (const FactoryPreset& p, const juce::String& id) { return p.preset.getChildWithProperty ("id", id); }

// The Preset's settings as the Engine gets them: its PARAMs put on a fresh set of host parameters as a Preset load
// puts them, the rest at their defaults, read as the Plugin Shell reads them.
comp1::Settings settingsOf (const FactoryPreset& p)
{
    host::ParametersOnly processor;
    plugkit::ui::applyPresetSettings (processor.parameters, plugkit::ui::everyParameterButGlobalBypass, p.preset);
    return comp1::parameters::SettingsReader (processor.parameters).read();
}

juce::String categoryOf (const FactoryPreset& p) { return p.name.upToFirstOccurrenceOf (dash, false, false); }

// --- The rules -----------------------------------------------------------------------------------------------

// Rule: it loads through the Session, and restores exactly the values its file holds, every other Preset setting at
// its default.
juce::String loadingProblem (const FactoryPreset& p)
{
    host::SessionHost host;
    // Every Preset setting moved off its default first, so one the Preset leaves out has to come back to it.
    for (const auto& id : host::presetSettingIds (*host.processor))
    {
        auto& parameter = host::parameter (*host.processor, id);
        host.edit (id, parameter.convertFrom0to1 (parameter.getDefaultValue() < 0.5f ? 1.0f : 0.0f));
    }
    if (! host.session.loadPreset (p.preset, p.name))
        return "doesn't load";
    for (const auto& id : host::presetSettingIds (*host.processor))
    {
        auto& parameter = host::parameter (*host.processor, id);
        if (id == ids::inputGainId || id == ids::inputPanId || id == ids::outputGainId || id == ids::outputPanId
            || id == ids::panModeId || id == ids::phaseInvertId)
        {
            if (! juce::exactlyEqual (parameter.getValue(), parameter.getDefaultValue() < 0.5f ? 1.0f : 0.0f))
                return id + " changed while browsing";
            continue;
        }
        if (const auto setting = heldSetting (p, id); setting.isValid())
        {
            const auto expected = fileValue (setting);
            // As exactly as a host parameter's normalised value carries it, an infinity exactly.
            const auto restored = host.value (id);
            const bool same = std::isinf (expected) ? juce::exactlyEqual (restored, expected)
                                                    : std::abs (restored - expected) <= std::max (1.0e-4f, std::abs (expected) * 1.0e-6f);
            if (! same)
                return id + " is " + juce::String (restored) + ", not the " + juce::String (expected) + " its file holds";
        }
        else if (! juce::exactlyEqual (parameter.getValue(), parameter.getDefaultValue()))
        {
            return id + " isn't at its default";
        }
    }
    return {};
}

// Rule: it is at the current state version and holds only PARAMs, each a Preset setting away from its default: no
// unknown ID, no Global Bypass, no A/B Compare child.
juce::String formatProblem (const FactoryPreset& p)
{
    if (static_cast<int> (p.preset.getProperty ("version", 0)) != comp1::PluginProcessor::stateVersion)
        return "not at state version " + juce::String (comp1::PluginProcessor::stateVersion);
    host::SessionHost host;
    const auto settingIds = host::presetSettingIds (*host.processor);
    for (const auto& child : p.preset)
    {
        if (child.hasType (plugkit::ui::ABCompare::stateType))
            return "holds an A/B Compare child";
        if (! child.hasType ("PARAM"))
            return "holds a " + child.getType().toString();
        const auto id = child.getProperty ("id").toString();
        if (! settingIds.contains (id))
            return "holds " + id + ", not a Preset setting";
        auto& parameter = host::parameter (*host.processor, id);
        if (juce::exactlyEqual (parameter.convertFrom0to1 (parameter.getDefaultValue()), fileValue (child)))
            return id + " is at its default";
    }
    return {};
}

// Rule: no two Factory Presets share a name.
juce::String duplicateName (const std::vector<FactoryPreset>& library)
{
    std::set<juce::String> names;
    for (const auto& p : library)
        if (! names.insert (p.name).second)
            return "named twice: " + p.name;
    return {};
}

// Rule: but for Default, the name is "<Category> – <Name>", the Category one of these seven.
juce::String namingProblem (const FactoryPreset& p)
{
    static const juce::StringArray categories { "Vocals", "Drums", "Bass", "Guitar", "Keys", "Mix Bus", "Utility" };
    if (p.name == "Default")
        return {};
    if (! p.name.contains (dash))
        return "not named <Category>" + dash + "<Name>";
    const auto category = categoryOf (p);
    const auto name = p.name.fromFirstOccurrenceOf (dash, false, false);
    if (! categories.contains (category))
        return "no such Category: " + category;
    if (name.trim().isEmpty() || name != name.trim() || name.contains (dash))
        return "no single Name after the Category";
    return {};
}

bool isSidechainPreset (const FactoryPreset& p) { return p.name.endsWith (sidechainSuffix); }

// External key presets should leave audio alone without a sidechain.
juce::String sidechainProblem (const FactoryPreset& p)
{
    const auto settings = settingsOf (p);
    const bool external = settings.detectionSource == comp1::DetectionSource::External;
    if (external && ! isSidechainPreset (p))
        return "Detection Source External, without" + sidechainSuffix + " in its name";
    if (! external && isSidechainPreset (p))
        return "named" + sidechainSuffix + ", with Detection Source Internal";
    if (isSidechainPreset (p) && settings.autoGain)
        return "a Sidechain Preset with Auto Gain on";
    if (isSidechainPreset (p) && settings.colourEnabled && settings.colour > 0.0)
        return "a Sidechain Preset with Colour processing";
    return {};
}

// --- The audio rules --------------------------------------------------------------------------------------------

using comp1::test::Channels;
using comp1::test::pinkNoise;
using comp1::test::rmsDb;
constexpr double sampleRate = 48000.0;
constexpr int seconds = 2;

// What the plugin plays from a stereo input with the Preset loaded, at 48 kHz in blocks of 512, as a host plays it:
// with a stereo Sidechain connected, playing sidechainSamples (as long as input) when given and silent otherwise, or
// with none connected. Its latency comes back too.
struct Played
{
    Channels output;
    int latency = 0;
};

Played playedThroughPlugin (const FactoryPreset& p, const Channels& input, bool sidechainConnected, const Channels* sidechainSamples = nullptr)
{
    constexpr int blockSize = 512;
    host::SessionHost host;
    auto& processor = *host.processor;
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.inputBuses.add (sidechainConnected ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (processor.setBusesLayout (layout));
    processor.prepareToPlay (sampleRate, blockSize);
    REQUIRE (host.session.loadPreset (p.preset, p.name));
    const int numSamples = static_cast<int> (input.front().size());
    Played played { Channels (2, std::vector<float> (static_cast<std::size_t> (numSamples))), processor.getLatencySamples() };
    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), blockSize);
    juce::MidiBuffer midi;
    REQUIRE ((sidechainSamples == nullptr || sidechainConnected));
    for (int start = 0; start < numSamples; start += blockSize)
    {
        const int count = std::min (blockSize, numSamples - start);
        buffer.setSize (buffer.getNumChannels(), count, false, false, true);
        buffer.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            buffer.copyFrom (ch, 0, input[static_cast<std::size_t> (ch)].data() + start, count);
            if (sidechainSamples != nullptr)
                buffer.copyFrom (ch + 2, 0, (*sidechainSamples)[static_cast<std::size_t> (ch)].data() + start, count);
        }
        processor.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            std::copy_n (buffer.getReadPointer (ch), count, played.output[static_cast<std::size_t> (ch)].data() + start);
    }
    return played;
}

// Rule: 2 s of stereo pink noise at -18 dBFS RMS comes out finite, its peak no more than 12 dB above the input's.
juce::String loudnessProblem (const FactoryPreset& p)
{
    const auto input = pinkNoise (2, static_cast<int> (sampleRate) * seconds, -18.0, 7);
    const auto played = playedThroughPlugin (p, input, true);
    for (const auto& channel : played.output)
        if (! std::all_of (channel.begin(), channel.end(), [] (float x) { return std::isfinite (x); }))
            return "output not finite";
    if (const auto overDb = 20.0 * std::log10 (comp1::test::samplePeak (played.output) / comp1::test::samplePeak (input)); overDb > 12.0)
        return "peak " + juce::String (overDb, 1) + " dB above the input's";
    return {};
}

// Rule: a Sidechain Preset, with no Sidechain connected, plays 2 s of stereo pink noise at -18 dBFS RMS within
// 0.01 dB of its input, in every 100 ms of it on each channel, its latency allowed for.
juce::String unroutedSidechainProblem (const FactoryPreset& p)
{
    if (! isSidechainPreset (p))
        return {};
    const int numSamples = static_cast<int> (sampleRate) * seconds;
    const auto input = pinkNoise (2, numSamples, -18.0, 7);
    const auto played = playedThroughPlugin (p, input, false);
    constexpr int window = static_cast<int> (sampleRate / 10);
    for (std::size_t ch = 0; ch < 2; ++ch)
        for (int start = played.latency; start + window <= numSamples; start += window)
        {
            const auto differenceDb = rmsDb (played.output[ch].data() + start, window) - rmsDb (input[ch].data() + start - played.latency, window);
            if (! (std::abs (differenceDb) <= 0.01))
                return "with no Sidechain, its output is " + juce::String (differenceDb, 3) + " dB from its input";
        }
    return {};
}

// --- The Gain Reduction check -------------------------------------------------------------------------------

// The reference signals, synthetic and seeded, stereo at 48 kHz. The Factory Presets take material as gain-staged,
// since thresholds are absolute: tracks around -18 dBFS RMS, peaks around -6 dBFS.
constexpr int referenceSamples = static_cast<int> (sampleRate) * 8;

// A track's: pink noise in phrases, 1.5 s sung and 0.5 s silent, each phrase in syllables at 4 Hz that swing 12 dB,
// at -18 dBFS RMS over the phrases.
Channels phrasedPinkNoise()
{
    auto audio = pinkNoise (2, referenceSamples, 0.0, 11);
    double power = 0.0;
    int sung = 0;
    for (int n = 0; n < referenceSamples; ++n)
    {
        const double t = n / sampleRate;
        const bool inPhrase = std::fmod (t, 2.0) < 1.5;
        const double syllable = std::pow (10.0, -12.0 / 20.0 * std::pow (std::sin (std::numbers::pi * 4.0 * t), 2.0));
        for (auto& channel : audio)
        {
            auto& x = channel[static_cast<std::size_t> (n)];
            x = inPhrase ? static_cast<float> (x * syllable) : 0.0f;
            power += static_cast<double> (x) * x;
        }
        sung += inPhrase ? 2 : 0;
    }
    const auto gain = static_cast<float> (std::pow (10.0, -18.0 / 20.0) / std::sqrt (power / sung));
    for (auto& channel : audio)
        for (auto& x : channel)
            x *= gain;
    return audio;
}

// Drums': a train of decaying pink-noise bursts at 120 bpm, each falling 1/e every 40 ms, peaking at -6 dBFS.
Channels decayingBursts()
{
    auto audio = pinkNoise (2, referenceSamples, 0.0, 13);
    for (auto& channel : audio)
        for (int n = 0; n < referenceSamples; ++n)
            channel[static_cast<std::size_t> (n)] *= static_cast<float> (std::exp (-std::fmod (n / sampleRate, 0.5) / 0.040));
    const auto gain = static_cast<float> (std::pow (10.0, -6.0 / 20.0) / comp1::test::samplePeak (audio));
    for (auto& channel : audio)
        for (auto& x : channel)
            x *= gain;
    return audio;
}

// A Mix Bus's and a Master's: steady pink noise at -14 dBFS RMS.
Channels steadyPinkNoise() { return pinkNoise (2, referenceSamples, -14.0, 17); }

// A sum of 32 sines spread evenly in log frequency from lowHz to highHz, seeded phases, each channel its own, so it
// holds nothing outside that band; at rmsLevelDb while sounding (of the time in seconds) is true, silent otherwise.
template <typename Sounding>
Channels toneBand (double lowHz, double highHz, double rmsLevelDb, Sounding sounding, std::uint32_t seed)
{
    constexpr int tones = 32;
    std::uint32_t state = seed;
    Channels audio (2, std::vector<float> (static_cast<std::size_t> (referenceSamples)));
    double power = 0.0;
    int on = 0;
    for (auto& channel : audio)
    {
        std::vector<double> frequencies, phases;
        for (int k = 0; k < tones; ++k)
        {
            state = 1664525u * state + 1013904223u;
            frequencies.push_back (lowHz * std::pow (highHz / lowHz, static_cast<double> (k) / (tones - 1)));
            phases.push_back (std::numbers::pi * (state / 2147483648.0 - 1.0));
        }
        for (int n = 0; n < referenceSamples; ++n)
        {
            if (! sounding (n / sampleRate))
                continue;
            double sum = 0.0;
            for (std::size_t k = 0; k < frequencies.size(); ++k)
                sum += std::sin (2.0 * std::numbers::pi * frequencies[k] * n / sampleRate + phases[k]);
            channel[static_cast<std::size_t> (n)] = static_cast<float> (sum);
            power += sum * sum;
            ++on;
        }
    }
    const auto gain = static_cast<float> (std::pow (10.0, rmsLevelDb / 20.0) / std::sqrt (power / on));
    for (auto& channel : audio)
        for (auto& x : channel)
            x *= gain;
    return audio;
}

// The De-Esser's: sibilance, 5 to 10 kHz in 100 ms bursts four times a second at -20 dBFS RMS; and what it must leave
// alone, steady noise of 50 Hz to 2.8 kHz, all below 3 kHz, at -18 dBFS RMS.
Channels sibilantBursts()
{
    return toneBand (5000.0, 10000.0, -20.0, [] (double t) { return std::fmod (t, 0.25) < 0.1; }, 19);
}
Channels noiseBelow3kHz()
{
    return toneBand (50.0, 2800.0, -18.0, [] (double) { return true; }, 23);
}

// The compressor's median Gain Reduction in dB over the runs where the signal is present, the Preset's settings
// through a fresh Engine at 48 kHz. Present is an Input Level within 20 dB of the loudest run's: a phrase, or the
// body of a drum hit, not the gaps or a hit's fading tail.
double medianGainReductionDb (const FactoryPreset& p, const Channels& signal)
{
    constexpr double presentWithinDb = 20.0;
    const auto records = comp1::test::levelHistory (settingsOf (p), sampleRate, signal);
    const auto loudest = std::max_element (records.begin(), records.end(), [] (const auto& a, const auto& b) { return a.inputDb < b.inputDb; });
    REQUIRE (loudest != records.end());
    std::vector<double> reductions;
    for (const auto& record : records)
        if (record.inputDb > loudest->inputDb - presentWithinDb)
            reductions.push_back (record.gainReductionDb);
    REQUIRE_FALSE (reductions.empty());
    std::nth_element (reductions.begin(), reductions.begin() + static_cast<std::ptrdiff_t> (reductions.size() / 2), reductions.end());
    return reductions[reductions.size() / 2];
}

const juce::String deEsser = named ("Vocals \xe2\x80\x93 De-Esser");

// The Gain Reduction a Preset's Category gives on that Category's reference signal, in dB: a sanity range, not a
// tuning target. One row per Category, then the exceptions.
struct Band
{
    double lowDb, highDb;
    Channels (*signal)();
};

std::optional<Band> bandOf (const FactoryPreset& p)
{
    static const std::vector<std::pair<juce::String, Band>> categories {
        { "Vocals", { 1.0, 10.0, phrasedPinkNoise } }, { "Bass", { 1.0, 10.0, phrasedPinkNoise } },
        { "Guitar", { 1.0, 10.0, phrasedPinkNoise } }, { "Keys", { 1.0, 10.0, phrasedPinkNoise } },
        { "Drums", { 2.0, 15.0, decayingBursts } },    { "Mix Bus", { 0.5, 5.0, steadyPinkNoise } },
    };
    // The De-Esser has a dedicated sibilance check.
    const auto category = std::find_if (categories.begin(), categories.end(), [&p] (const auto& row) { return row.first == categoryOf (p); });
    if (category == categories.end() || p.name == deEsser)
        return std::nullopt;
    auto band = category->second;
    if (isSidechainPreset (p))
        band.lowDb = band.highDb = 0.0;
    return band;
}

// Rule: the compressor's median Gain Reduction on the Category's reference signal is within its band.
juce::String gainReductionProblem (const FactoryPreset& p)
{
    const auto band = bandOf (p);
    if (! band)
        return {};
    if (const auto reductionDb = medianGainReductionDb (p, band->signal()); reductionDb < band->lowDb || reductionDb > band->highDb)
        return "Gain Reduction " + juce::String (reductionDb, 2) + " dB, outside " + juce::String (band->lowDb, 1) + " to "
               + juce::String (band->highDb, 1) + " dB";
    return {};
}

// Rule: the De-Esser takes at least 3 dB off sibilant bursts, and under 1 dB off noise below 3 kHz.
juce::String deEsserProblem (const FactoryPreset& p)
{
    if (p.name != deEsser)
        return {};
    if (const auto onSibilance = medianGainReductionDb (p, sibilantBursts()); onSibilance < 3.0)
        return "only " + juce::String (onSibilance, 2) + " dB off sibilance";
    if (const auto belowSibilance = medianGainReductionDb (p, noiseBelow3kHz()); belowSibilance >= 1.0)
        return juce::String (belowSibilance, 2) + " dB off noise below 3 kHz";
    return {};
}

} // namespace

TEST_CASE ("Every file in the Factory folder is bundled as a Factory Preset, and nothing else is")
{
    // Compared by name: a Factory Preset is its file's name without the extension.
    juce::StringArray files;
    for (const auto& file : juce::File (juce::CharPointer_UTF8 (COMP1_FACTORY_PRESETS)).findChildFiles (juce::File::findFiles, false, "*.comp1preset"))
        files.add (file.getFileNameWithoutExtension());
    juce::StringArray bundled;
    for (const auto& p : factoryPresets())
        bundled.add (p.name);
    files.sort (false);
    bundled.sort (false);
    REQUIRE (files.contains ("Default"));
    CHECK (bundled == files);

    // And the browser lists each under Factory, or under its group there ("Factory/Vocals").
    const host::SessionHost host;
    juce::StringArray listed;
    for (const auto& entry : host.session.presetLibrary().listing())
        if (entry.folder == "Factory" || entry.folder.startsWith ("Factory/"))
            listed.add (entry.name);
    listed.sort (false);
    CHECK (listed == files);
}

TEST_CASE ("Default loads as a new instance's state: every Preset setting at its default")
{
    const auto factory = factoryPresets();
    const auto found = std::find_if (factory.begin(), factory.end(), [] (const auto& p) { return p.name == "Default"; });
    REQUIRE (found != factory.end());
    CHECK (found->preset.getNumChildren() == 0);
    CHECK (loadingProblem (*found) == "");
}

TEST_CASE ("Every Factory Preset loads and meets its audio targets")
{
    const auto factory = factoryPresets();
    REQUIRE_FALSE (factory.empty());
    CHECK (duplicateName (factory) == "");
    for (const auto& p : factory)
    {
        CAPTURE (p.name);
        CHECK (loadingProblem (p) == "");
        CHECK (formatProblem (p) == "");
        CHECK (namingProblem (p) == "");
        CHECK (sidechainProblem (p) == "");
        CHECK (loudnessProblem (p) == "");
        CHECK (unroutedSidechainProblem (p) == "");
        CHECK (gainReductionProblem (p) == "");
        CHECK (deEsserProblem (p) == "");
    }
}

TEST_CASE ("The Factory validation rejects a Preset that doesn't load, or doesn't restore what its file holds")
{
    CHECK (loadingProblem (preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -24.0f }, { ids::ratioId, std::numeric_limits<float>::infinity() } })) == "");
    CHECK (loadingProblem (preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -500.0f } })).isNotEmpty()); // beyond its range
    auto foreign = preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -24.0f } });
    foreign.preset = juce::ValueTree ("eq1");
    CHECK (loadingProblem (foreign).isNotEmpty());
}

TEST_CASE ("The Factory validation rejects a Preset at another version, holding a default, an unknown ID or an A/B Compare child")
{
    CHECK (formatProblem (preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -24.0f } })) == "");
    CHECK (formatProblem (preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -18.0f } })).isNotEmpty());
    CHECK (formatProblem (preset ("Vocals \xe2\x80\x93 Lead", { { "nonsense", 1.0f } })).isNotEmpty());
    CHECK (formatProblem (preset ("Vocals \xe2\x80\x93 Lead", { { ids::globalBypassId, 1.0f } })).isNotEmpty());
    auto older = preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -24.0f } });
    older.preset.setProperty ("version", comp1::PluginProcessor::stateVersion - 1, nullptr);
    CHECK (formatProblem (older).isNotEmpty());
    auto compared = preset ("Vocals \xe2\x80\x93 Lead", { { ids::thresholdId, -24.0f } });
    compared.preset.appendChild (juce::ValueTree (plugkit::ui::ABCompare::stateType), nullptr);
    CHECK (formatProblem (compared).isNotEmpty());
}

TEST_CASE ("The Factory validation rejects two Presets of one name")
{
    CHECK (duplicateName ({ preset ("Drums \xe2\x80\x93 Kick"), preset ("Drums \xe2\x80\x93 Snare") }) == "");
    CHECK (duplicateName ({ preset ("Drums \xe2\x80\x93 Kick"), preset ("Drums \xe2\x80\x93 Kick") }).isNotEmpty());
}

TEST_CASE ("The Factory validation rejects a name outside the Category scheme")
{
    for (const auto* good : { "Default", "Vocals \xe2\x80\x93 Gentle Levelling", "Drums \xe2\x80\x93 Kick", "Bass \xe2\x80\x93 DI", "Guitar \xe2\x80\x93 Strum",
                              "Keys \xe2\x80\x93 Piano", "Mix Bus \xe2\x80\x93 Glue", "Utility \xe2\x80\x93 Pump" })
    {
        CAPTURE (named (good));
        CHECK (namingProblem (preset (good)) == "");
    }
    for (const auto* bad : { "Kick Punch", "Drums - Kick", "Drums\xe2\x80\x93Kick", "Drum \xe2\x80\x93 Kick", "Synth \xe2\x80\x93 Lead",
                             "Drums \xe2\x80\x93  Kick", "Drums \xe2\x80\x93 ", "Drums \xe2\x80\x93 Kick \xe2\x80\x93 In" })
    {
        CAPTURE (named (bad));
        CHECK (namingProblem (preset (bad)).isNotEmpty());
    }
}

TEST_CASE ("The Factory validation rejects Detection Source External without (Sidechain) in the name, the reverse, and a Sidechain Preset that lifts or lowers")
{
    constexpr float external = 1.0f;
    CHECK (sidechainProblem (preset ("Bass \xe2\x80\x93 Duck (Sidechain)", { { ids::detectionSourceId, external }, { ids::thresholdId, -30.0f } })) == "");
    CHECK (sidechainProblem (preset ("Bass \xe2\x80\x93 Duck", { { ids::detectionSourceId, external } })).isNotEmpty());
    CHECK (sidechainProblem (preset ("Bass \xe2\x80\x93 Duck (Sidechain)")).isNotEmpty());
    CHECK (sidechainProblem (preset ("Bass \xe2\x80\x93 Duck (Sidechain)", { { ids::detectionSourceId, external }, { ids::autoGainId, 1.0f } })).isNotEmpty());
    CHECK (sidechainProblem (preset ("Bass \xe2\x80\x93 Duck (Sidechain)", { { ids::detectionSourceId, external }, { ids::colourId, 1.0f } })).isNotEmpty());
}

TEST_CASE ("The Factory validation rejects a De-Esser that misses sibilance, or compresses what's below it")
{
    const auto deEsserWith = [] (std::initializer_list<std::pair<const juce::String, float>> settings) {
        return preset ("Vocals \xe2\x80\x93 De-Esser", settings);
    };
    CHECK (deEsserProblem (deEsserWith ({ { ids::detectionHighPassOnId, 1.0f },
                                          { ids::detectionHighPassFrequencyId, 5000.0f },
                                          { ids::detectionHighPassSlopeId, 48.0f },
                                          { ids::thresholdId, -40.0f },
                                          { ids::attackId, 1.0f },
                                          { ids::releaseId, 50.0f } }))
           == "");
    CHECK (deEsserProblem (deEsserWith ({ { ids::detectionHighPassOnId, 1.0f },
                                          { ids::detectionHighPassFrequencyId, 5000.0f },
                                          { ids::detectionHighPassSlopeId, 48.0f },
                                          { ids::thresholdId, -40.0f },
                                          { ids::ratioId, 1.0f } }))
               .isNotEmpty());
    CHECK (deEsserProblem (deEsserWith ({ { ids::thresholdId, -40.0f } })).isNotEmpty());
    // Its own check, not the Vocals band.
    CHECK (gainReductionProblem (deEsserWith ({ { ids::thresholdId, -2.0f } })) == "");
}

TEST_CASE ("Every Sidechain Preset dips the signal by at least 3 dB under loud audio on the Sidechain")
{
    // The Utility Sidechain Presets, each of which must be in the library.
    const auto factory = factoryPresets();
    for (const auto* name : { "Utility \xe2\x80\x93 Duck Under Voice (Sidechain)", "Utility \xe2\x80\x93 Kick Pump (Sidechain)" })
    {
        CAPTURE (named (name));
        CHECK (std::any_of (factory.begin(), factory.end(), [name] (const auto& p) { return p.name == named (name); }));
    }
    // Pink noise on the main at -18 dBFS RMS, and on the Sidechain at -12 dBFS RMS: loud, and in band for any Detection
    // EQ, a kick's lows as much as a voice's middle. Measured over the second second, once the dip has settled.
    const int numSamples = static_cast<int> (sampleRate) * seconds;
    const auto input = pinkNoise (2, numSamples, -18.0, 29);
    const auto sidechainSamples = pinkNoise (2, numSamples, -12.0, 31);
    const int settled = static_cast<int> (sampleRate);
    for (const auto& p : factory)
    {
        if (! isSidechainPreset (p))
            continue;
        CAPTURE (p.name);
        const auto output = playedThroughPlugin (p, input, true, &sidechainSamples).output;
        for (std::size_t ch = 0; ch < 2; ++ch)
            CHECK (rmsDb (input[ch].data() + settled, numSamples - settled) - rmsDb (output[ch].data() + settled, numSamples - settled) >= 3.0);
    }
}

TEST_CASE ("Duck Under Kick, the Bass Sidechain Preset, leaves the bass alone unrouted, and dips it under a kick on the Sidechain")
{
    const auto factory = factoryPresets();
    const auto found = std::find_if (factory.begin(), factory.end(), [] (const auto& p) {
        return p.name == named ("Bass \xe2\x80\x93 Duck Under Kick (Sidechain)");
    });
    REQUIRE (found != factory.end());
    CHECK (unroutedSidechainProblem (*found) == "");

    // A bass line, 40 to 200 Hz at -18 dBFS RMS, and on the Sidechain a kick at 120 bpm: 40 to 120 Hz in 100 ms hits
    // at -10 dBFS RMS. Or hi-hats instead, 5 to 10 kHz in 30 ms hits between the kicks at -10 dBFS RMS, which its
    // Detection Low-pass keeps it from hearing.
    const auto onKick = [] (double t) { return std::fmod (t, 0.5) < 0.1; };
    const auto onHat = [] (double t) { return std::fmod (t + 0.25, 0.5) < 0.03; };
    const auto bass = toneBand (40.0, 200.0, -18.0, [] (double) { return true; }, 29);
    const auto kick = toneBand (40.0, 120.0, -10.0, onKick, 31);
    const auto hats = toneBand (5000.0, 10000.0, -10.0, onHat, 37);
    const auto settings = settingsOf (*found);
    // The output's level against the bass's, in dB, over the times when (t) holds, after the first second.
    const auto changeDb = [&bass] (const Channels& output, auto when) {
        double in = 0.0, out = 0.0;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (int n = static_cast<int> (sampleRate); n < referenceSamples; ++n)
                if (when (n / sampleRate))
                {
                    const auto i = static_cast<std::size_t> (n);
                    in += static_cast<double> (bass[ch][i]) * bass[ch][i];
                    out += static_cast<double> (output[ch][i]) * output[ch][i];
                }
        return 10.0 * std::log10 (out / in);
    };
    CHECK (changeDb (comp1::test::played (settings, sampleRate, bass, { 512 }, &kick), onKick) <= -3.0);
    CHECK (changeDb (comp1::test::played (settings, sampleRate, bass, { 512 }, &hats), onHat) > -0.5);
}
