#pragma once

#include "Parameters.h"
#include "learn/Observe.h"
#include "learn/PreviewJob.h"
#include "comp1/Engine.h"
#include "comp1/TransferCurve.h"
#include "plugkit/ui/ClipLights.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/OutputLevelSource.h"
#include "plugkit/ui/Session.h"
#include "plugkit/ui/staple/Tokens.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <iterator>
#include <memory>
#include <vector>

namespace comp1
{

// The Expanded View's three display tabs: the scrolling level and Gain Reduction graph with the Threshold line on it,
// the Curve (the Transfer Curve and the Timing Response side by side, each with its handles), and the Spectrum. count
// isn't a tab: it is how many there are, for the tables' checks, and no list the user sees has it.
enum class DisplayTab
{
    level,
    curve,
    spectrum,
    count,
};

// A display tab's row in displayTabs: the tab, and the name the session saves it under. A saved name is permanent once
// released: sessions keep it. Retired names, of tabs the display no longer has, which a session may still hold and no
// tab may take again: "detection_eq" and "transfer_curve". Restore reads them as Level.
struct DisplayTabRow
{
    DisplayTab tab;
    const char* savedName;
};

// Every display tab, a row each, in DisplayTab's order, which is the display's left to right. The display's own table
// (Display::tabs) has a row for each of these. Restore reads any other name, a session saved without one included, as
// Level.
inline constexpr DisplayTabRow displayTabs[] {
    { DisplayTab::level, "level" },
    { DisplayTab::curve, "curve" },
    { DisplayTab::spectrum, "spectrum" },
};

// A display tab's row in displayTabs.
constexpr std::size_t rowOf (DisplayTab tab) { return static_cast<std::size_t> (tab); }

static_assert (
    [] {
        for (std::size_t row = 0; row < std::size (displayTabs); ++row)
            if (rowOf (displayTabs[row].tab) != row)
                return false;
        return true;
    }(),
    "displayTabs lists every DisplayTab once, in DisplayTab's order");
static_assert (std::size (displayTabs) == rowOf (DisplayTab::count), "displayTabs has a row for every DisplayTab");

// The editor's views: the Compact View, and the Expanded View with the display and every section.
enum class View
{
    expanded,
    compact,
};

// The Plugin Shell: the JUCE processor around the Engine. It turns the host parameters into Settings once a
// block, and saves, restores and edits them through its Session: User Presets, A/B Compare and undo and redo. Not final:
// a test's processor derives from it only to keep its per-user settings and User Presets in a folder of its own.
class PluginProcessor : public juce::AudioProcessor, public plugkit::ui::OutputLevelSource, public plugkit::ui::LevelHistorySource<LevelRecord>
{
public:
    // Single editor owner. Capture observes main input, never the sidechain or host parameters.
    static_assert (std::atomic<unsigned>::is_always_lock_free);
    // Only state serialization copies this snapshot. The audio thread reads
    // the serial alone and keeps its last complete settings while it is odd.
    std::atomic<unsigned> learnEdit { 0 };
    void beginLearnEdit (juce::MemoryBlock& before)
    {
        const juce::ScopedLock lock (saveLock);
        beforeLearn.swapWith (before);
        ++learnEdit;
    }
    void endLearnEdit() noexcept { ++learnEdit; }
    comp1::learn::Observe learnCapture;
    comp1::learn::PreviewJob learnPreview;
    struct LearnListener final : juce::AudioProcessorListener
    {
        explicit LearnListener (comp1::learn::Observe& o) : observer (o) {}
        comp1::learn::Observe& observer;
       #if defined (COMP1_LEARN_TESTS)
        std::atomic<comp1::learn::Token> notifications { 0 };
       #endif
        void retire() noexcept
        {
           #if defined (COMP1_LEARN_TESTS)
            ++notifications;
           #endif
            observer.invalidate();
        }
        // Sized once before listener registration. Count notifications, not
        // numerical differences: another writer can reassert the same value.
        using Revision = std::atomic<comp1::learn::Token>;
        std::unique_ptr<Revision[]> revisions;
        int count = 0;
        void prepare (int n)
        {
            count = n;
            revisions = std::make_unique<Revision[]> (static_cast<size_t> (n));
        }
        void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
        {
            if (index >= 0 && index < count)
                ++revisions[static_cast<size_t> (index)];
            retire();
        }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { retire(); }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { retire(); }
    } learnListener { learnCapture };
    std::atomic<int> captureRevision { 0 };
    comp1::learn::Token armLearnCapture()
    {
        learnCapture.invalidate();
        captureRevision.store (sessionState.compareRevision());
        return learnCapture.begin();
    }
    bool learnCurrent (comp1::learn::Token t) const noexcept
    {
        return learnCapture.clock().current (t) && captureRevision.load() == sessionState.compareRevision();
    }
    // As it ships: the per-user settings in UserSettings::defaultFile ("comp1"), and User Presets in
    // Documents/comp1/Presets.
    PluginProcessor();
    // With the per-user settings file and the User Preset folder given, so a test keeps both in a folder of its own.
    PluginProcessor (juce::File userSettingsFile, juce::File presetFolder);
    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override { learnCapture.prepare (0); }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlock;
    // The host's own bypass: played as processBlock() plays, with Global Bypass forced on, so it is delayed by the
    // reported latency in each Processing Mode and crossfades in and out click-free. The Global Bypass host parameter
    // isn't written.
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlockBypassed;

    // The editor, in the view the processor holds (PluginEditor.h).
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // Session and factory preset format after the compressor redesign.
    static constexpr int stateVersion = 3;

    // Each view remembers its own logical size.
    static constexpr plugkit::ui::Session::Window expandedWindow { { staple::tokens::layout::editorMediumWidth, staple::tokens::layout::editorMediumHeight },
                                                       { 1060, 680 }, { 2560, 1600 } };
    static constexpr plugkit::ui::Session::Window compactWindow { { 760, 584 }, { 680, 560 }, { 2560, 1600 } };

    static const plugkit::ui::Session::Window& windowOf (View view) { return view == View::compact ? compactWindow : expandedWindow; }

    void getStateInformation (juce::MemoryBlock& destData) override;
    // Restoring a state of comp1's lets go of Detection Audition and puts out the Clip Lights, then restores through
    // the Session and reports the restored Processing Mode's latency. Anything else changes nothing.
    void setStateInformation (const void* data, int sizeInBytes) override;

    // The session state the editor edits through: the undo history, A/B Compare and the Preset Library. A Preset
    // load, an A/B switch or Copy, and their undo and redo may change Processing Mode, and the reported latency
    // follows it.
    plugkit::ui::Session& session() { return sessionState; }
    // The host parameters, which the editor's controls attach to.
    juce::AudioProcessorValueTreeState& parameterState() { return parameters; }

    // Only the mode is automated. The engine tracks the detector without writing
    // Threshold back to the host. Leaving Auto from the editor captures its value.
    bool autoThresholdOn() const;
    double effectiveThresholdDb() const;
    void setAutoThreshold (bool enable);

    // The live transfer curve includes the tracked threshold while Auto is on.
    clean::Curve playedCurve() const;
    // The Settings the host parameters hold, as the Plugin Shell hands them to the Engine. Any thread.
    Settings heldSettings() const;
    // A silent but connected send can still be auditioned and measured.
    bool missingExternalKey (const Settings& settings) const
    {
        return settings.detectionSource == DetectionSource::External && getChannelCountOfBus (true, 1) == 0;
    }
    // Auto Gain's estimate in dB (comp1/AutoGain.h, ADR 0010) for the settings the host parameters hold, from the
    // played Transfer Curve, the timing and the Character, while Auto Gain is on, else 0.
    // What the Engine glides its Auto Gain to. Any thread.
    double appliedAutoGainDb() const;

    // On mono the stored placement is preserved and processing uses Stereo.
    bool isStereoPlacementAvailable() const { return getMainBusNumOutputChannels() == 2; }

    // The sample rate prepareToPlay() was last given, in Hz, or 0 before the first: the rate the Engine plays at, so the
    // one the editor offers Oversampling at (comp1/Latency.h's maxOversampling). Any thread.
    double preparedSampleRateHz() const { return preparedSampleRate.load (std::memory_order_relaxed); }

    // The Output Meter's source, from the Engine's Output Level, from the message thread: one bar per main channel.
    // A peak above 0 dBFS lights its channel's Clip Light, which stays lit until cleared, whether or not the editor is
    // open. Restoring a session puts them out; they aren't saved.
    int outputLevelChannels() const override { return engine.outputLevelChannels(); }
    plugkit::OutputLevel readOutputLevel (int channel) override { return clipLights.note (channel, engine.readOutputLevel (channel)); }
    bool isClipLit (int channel) const override { return clipLights.isLit (channel); }
    void clearClipLights() override { clipLights.clear(); }

    // The Engine's level history, for the editor's one reader (LevelHistory.h), from the message thread: a record per
    // 16-sample run played since the last read, oldest first (Engine::readLevels, skipLevels, levelHistoryCapacity).
    int readLevels (LevelRecord* destination, int maxRecords) override { return engine.readLevels (destination, maxRecords); }
    void skipLevels() override { engine.skipLevels(); }
    int levelHistoryCapacity() const override { return engine.levelHistoryCapacity(); }

    // Tap::key is the filtered, routed detector signal. The editor reads it on the message thread.
    // Each tap supplies a mono sample per sample played, oldest first (Engine::read, skip and capacity).
    int read (Tap tap, float* destination, int maxSamples) { return engine.read (tap, destination, maxSamples); }
    void skip (Tap tap) { engine.skip (tap); }
    int capacity (Tap tap) const { return engine.capacity (tap); }

    // The display tab the Expanded View shows: saved with the session, read back on restore (Level for a session saved
    // without it, or with a tab there no longer is), and in no Preset; not an undo step, and it makes no side Modified. Any thread.
    DisplayTab displayTab() const { return chosenDisplayTab.load (std::memory_order_relaxed); }
    void setDisplayTab (DisplayTab tab) { chosenDisplayTab.store (tab, std::memory_order_relaxed); }

    // The view the editor shows: the Session's (plugkit's Session::View, the suite's Full and Compact views, the
    // Expanded View being comp1's Full). Expanded for a new instance; saved with the session, read back on restore
    // (Expanded for a session saved without it), and in no Preset; not an undo step, and it makes no side Modified.
    // Both layouts share the UI scale.
    View view() const;
    void setView (View view);
    // The hidden view's logical size (as at 100% UI Scale), within its limits: its default until it has been shown.
    juce::Point<int> hiddenViewSize() const;

    // Detection Audition, while the editor holds it: not a host parameter, and never saved. Any thread.
    void setDetectionAudition (bool held) { heldDetectionAudition.store (held, std::memory_order_relaxed); }
    bool detectionAudition() const { return heldDetectionAudition.load (std::memory_order_relaxed); }

private:
    // processBlock(), with Global Bypass forced on while the host bypasses.
    void play (juce::AudioBuffer<float>& buffer, bool hostBypassed);

    juce::AudioProcessorValueTreeState parameters;
    plugkit::ui::Session sessionState; // built after the parameters it holds
    parameters::SettingsReader reader { parameters }; // read on the audio thread
    Engine engine;
    // The last Settings handed to the Engine, kept on the audio thread; the first block after prepareToPlay()
    // hands over whatever it reads.
    juce::CriticalSection saveLock;
    juce::MemoryBlock beforeLearn;
    Settings publishedSettings;
    bool publishedSincePrepare = false;
    std::atomic<bool> heldDetectionAudition { false };
    plugkit::ui::ClipLights clipLights;
    std::atomic<DisplayTab> chosenDisplayTab { DisplayTab::level };

    // Reports to the host the latency of the Processing Mode the host parameter holds (comp1/Latency.h), at the
    // sample rate last prepared: at prepareToPlay(), whenever Processing Mode changes (from the editor, or a host that
    // sets it anyway), and after a state restore. Any thread may call it: setLatencySamples() is safe from any, as
    // JUCE's wrappers pass the change to the host on the message thread.
    void reportLatency();
    std::atomic<double> preparedSampleRate { 0.0 };
    struct ProcessingModeListener final : juce::AudioProcessorValueTreeState::Listener
    {
        explicit ProcessingModeListener (PluginProcessor& p) : processor (p) {}
        void parameterChanged (const juce::String&, float) override { processor.reportLatency(); }
        PluginProcessor& processor;
    } processingModeListener { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace comp1
