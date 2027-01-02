#include "SessionHost.h"
#include <cmath>
#include <cstring>
#include <vector>

TEST_CASE ("Read-only main capture agrees with dormant processor", "[learn-preview]")
{
    host::SessionHost ref, live, maker;
    maker.edit ("threshold", -31.0f);
    const auto preset = maker.session.presetState();
    const auto saved = [] (host::SessionHost& h) {
        juce::MemoryBlock bytes;
        h.processor->getStateInformation (bytes);
        return bytes;
    };
    for (auto* h : { &ref, &live })
    {
        REQUIRE (h->processor->setBusesLayout (host::layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::disabled())));
        h->processor->prepareToPlay (48000, 256);
    }
    auto& p = *live.processor;
    const auto same = [&] {
        CHECK (saved (ref) == saved (live));
        CHECK (ref.history.undoSteps() == live.history.undoSteps());
        CHECK (ref.history.canRedo() == live.history.canRedo());
        CHECK (ref.session.compareSide() == live.session.compareSide());
        CHECK (ref.session.isLoadedPresetModified() == live.session.isLoadedPresetModified());
        CHECK (ref.processor->heldSettings() == p.heldSettings());
        CHECK (ref.processor->getLatencySamples() == p.getLatencySamples());
    };
    std::vector<float> raw (192000);
    for (size_t i = 48000; i < raw.size(); ++i)
        raw[i] = 0.33f * std::sin (0.08f * static_cast<float> (i));
    juce::AudioBuffer<float> a (1, 256), b (1, 256);
    juce::MidiBuffer midi;
    const auto play = [&] (int offset, bool bypass = false) {
        a.copyFrom (0, 0, raw.data() + offset, 256);
        b.copyFrom (0, 0, raw.data() + offset, 256);
        if (bypass)
        {
            ref.processor->processBlockBypassed (a, midi);
            p.processBlockBypassed (b, midi);
        }
        else
        {
            ref.processor->processBlock (a, midi);
            p.processBlock (b, midi);
        }
        REQUIRE (std::memcmp (a.getReadPointer (0), b.getReadPointer (0), 256 * sizeof (float)) == 0);
    };
    same();
    const auto initial = saved (live);
    const auto dormant = ref.processor->learnCapture.clock().value.load();
    const auto first = p.armLearnCapture();
    for (int i = 0; i < 192000; i += 256) play (i);
    auto* c = p.learnCapture.end();
    REQUIRE (c != nullptr);
    REQUIRE (p.learnCapture.clock().current (first));
    auto v = c->view (p.learnCapture.clock());
    REQUIRE (v.size() == raw.size());
    REQUIRE (std::memcmp (v.data(), raw.data(), v.size_bytes()) == 0);
    // Complete post-capture window exercises monitoring before DSP. Compare
    // every output sample to the untouched instance, at identical latency.
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < 192000; i += 256) play (i);
    same();
    CHECK (saved (live) == initial);
    CHECK (ref.processor->learnCapture.clock().value.load() == dormant);
    CHECK (p.learnCurrent (first));
    CHECK (p.learnListener.notifications.load() == ref.processor->learnListener.notifications.load());
    // After sealing, before any new callback, an A/B round trip must retire the result.
    for (auto* h : { &ref, &live })
    {
        h->session.selectCompareSide (plugkit::ui::CompareSide::B);
        h->session.selectCompareSide (plugkit::ui::CompareSide::A);
    }
    CHECK_FALSE (p.learnCurrent (first));
    for (auto* h : { &ref, &live })
        h->processor->setStateInformation (initial.getData(), static_cast<int> (initial.getSize()));
    same();
    // The fixture drives real host/session edits. The learnCapture never writes.
    for (int event = 0; event < 11; ++event)
    {
        CAPTURE (event);
        const auto t = p.armLearnCapture();
        play (64000);
        REQUIRE (p.learnCapture.clock().current (t));
        for (auto* h : { &ref, &live })
        {
            switch (event)
            {
                case 0: {
                    auto& param = host::parameter (*h->processor, "threshold");
                    param.setValueNotifyingHost (param.convertTo0to1 (-25.0f));
                    break;
                }
                case 1: h->session.selectCompareSide (plugkit::ui::CompareSide::B); break;
                case 2: REQUIRE (h->session.loadPreset (preset, "Probe")); break;
                case 3: REQUIRE (h->history.canUndo()); h->history.undo(); break;
                case 4: h->processor->setStateInformation (initial.getData(), static_cast<int> (initial.getSize())); break;
                case 5: break;
                case 6: {
                    auto& param = host::parameter (*h->processor, "threshold");
                    param.setValueNotifyingHost (param.getValue());
                    break;
                }
                case 7: {
                    auto& param = host::parameter (*h->processor, "threshold");
                    const float old = param.getValue();
                    param.setValueNotifyingHost (param.convertTo0to1 (-31.0f));
                    param.setValueNotifyingHost (old);
                    break;
                }
                case 8:
                    h->session.selectCompareSide (plugkit::ui::CompareSide::B);
                    h->session.selectCompareSide (plugkit::ui::CompareSide::A);
                    break;
                case 9: {
                    auto& param = host::parameter (*h->processor, plugkit::ui::globalBypassId);
                    param.setValueNotifyingHost (1.0f);
                    param.setValueNotifyingHost (0.0f);
                    break;
                }
                case 10: h->processor->setNonRealtime (true); break;
            }
        }
        if (event != 5 && event != 10)
            CHECK_FALSE (p.learnCurrent (t));
        const auto beforeBlock = p.learnListener.notifications.load();
        play (64256, event == 5);
        CHECK (p.learnListener.notifications.load() == beforeBlock);
        CHECK_FALSE (p.learnCapture.clock().current (t));
        CHECK (p.learnCapture.end() == nullptr);
        same();
    }
    p.releaseResources();
    ref.processor->releaseResources();
}

#include "Playing.h"
namespace comp1 {
struct PendingPreviewTest {
    static void hold (LevelHistory& h, std::promise<void>& release)
    {
        h.testRelease = release.get_future().share();
    }
    static Settings rendered (const LevelHistory& h) { return h.decision->rendered.value(); }
    static double high (const LevelHistory& h) { return h.observed.high; }
};
}
#include <iostream>
TEST_CASE ("Read-only Learn preview from editor control", "[learn-preview]")
{
    host::Playing h;
    auto& p = h.processor;
    h.editor.reset();
    harness::useLayout (p, juce::AudioChannelSet::mono(), juce::AudioChannelSet::disabled());
    p.setRateAndBufferSizeDetails (48000, 256);
    p.prepareToPlay (48000, 256);
    h.reopen();
    auto& levels = h.expandedView().levelHistory();
    auto& button = h.showing<staple::IconButton> ("Learn Threshold");
    auto click = [&] { host::EditorHost::click (button); };
    auto save = [&] { juce::MemoryBlock m; p.getStateInformation (m); return m; };
    const auto initial = save();
    const auto settings = p.heldSettings();
    const auto count = p.learnListener.notifications.load();
    const auto undo = p.session().editHistory().undoSteps();
    const auto side = p.session().compareSide();
    const auto dirty = p.session().isLoadedPresetModified();
    const auto latency = p.getLatencySamples();
    auto unchanged = [&] {
        CHECK (settings == p.heldSettings());
        CHECK (count == p.learnListener.notifications.load());
        CHECK (undo == p.session().editHistory().undoSteps());
        CHECK (dirty == p.session().isLoadedPresetModified());
        CHECK (side == p.session().compareSide());
        CHECK (latency == p.getLatencySamples());
        CHECK (initial == save());
    };
    juce::AudioBuffer<float> buffer (1, 256);
    juce::MidiBuffer midi;
    const auto play = [&] (int kind) {
        for (int i = 0; i < 192000; i += 256)
        {
            for (int j = 0; j < 256; ++j)
            {
                const int k = i+j;
                const float tone = static_cast<float> (0.35f * std::sin (k*0.061) *
                    std::clamp ((k-48000)/9600.f, 0.f, 1.f));
                buffer.setSample (0, j, kind == 0 ? 0.f : kind == 1 && k == 160000 ? 1.f : tone);
            }
            p.processBlock (buffer, midi);
        }
    };
    auto awaitText = [&] (const char* expected) {
        const auto ok = h.settleUntil ([&] { return button.getDescription().contains (expected); });
        std::cout << "Learn control " << button.getDescription().toStdString() << std::endl;
        REQUIRE (ok);
    };
    click();
    REQUIRE (levels.learning());
    click();
    CHECK_FALSE (levels.learning());
    unchanged();
    for (int kind = 0; kind < 3; ++kind)
    {
        click();
        REQUIRE (levels.learning());
        play (kind);
        awaitText (kind == 0 ? "Insufficient" : kind == 1 ? "Clipped" : "max GR");
        CHECK (levels.previewValue().isNotEmpty() == (kind == 2));
        if (kind != 2) levels.applyPreview();
        unchanged();
    }
    REQUIRE (button.getDescription().contains ("out "));
    REQUIRE (button.getDescription().contains ("2.98 s of 4 s"));
    auto& param = host::parameter (p, "threshold");
    const auto notify = [&] { param.setValueNotifyingHost (param.getValue()); };
    // A lower peak with sustained high RMS. The first 399 full frames plus
    // a partial frame cannot veto, the 400th complete frame must.
    auto sustain = [&] (int blocks) {
        for (int i = 0; i < blocks; ++i)
        {
            for (int j = 0; j < 256; ++j)
                buffer.setSample (0, j, ((i * 256 + j) / 24) % 2 ? 0.32f : -0.32f);
            p.processBlock (buffer, midi);
        }
        levels.tick (0.01);
    };
    sustain (1499);
    REQUIRE (levels.previewValue().isNotEmpty());
    sustain (1);
    REQUIRE (levels.previewValue().isEmpty());
    awaitText ("exceeds captured");
    unchanged();

    std::promise<void> sustainRelease;
    comp1::PendingPreviewTest::hold (levels, sustainRelease);
    click();
    play (2);
    levels.tick (0.01);
    REQUIRE (levels.computing());
    sustain (1500);
    REQUIRE (levels.computing());
    sustainRelease.set_value();
    awaitText ("exceeds captured");
    CHECK (levels.previewValue().isEmpty());
    unchanged();
    click();
    play (2);
    awaitText ("max GR");
    // Explicit stale after publication, no new audio callback.
    notify();
    CHECK (levels.previewValue().isEmpty());
    awaitText ("expired");
    // Explicit post-seal notification before the worker publishes.
    click();
    play (2);
    REQUIRE (p.learnCapture.end() != nullptr);
    levels.tick (0.01);
    REQUIRE (levels.computing());
    notify();
    REQUIRE (h.settleUntil ([&] { return ! levels.computing() && ! levels.learning(); }));
    CHECK (levels.previewValue().isEmpty());
    CHECK_FALSE (button.getDescription().contains ("max GR"));
    // Cancel invalidates the generation immediately. Wait for the bounded
    // processor slot to drain before this independent pending-peak case.
    REQUIRE (h.settleUntil ([&] { return ! p.learnPreview.busy(); }));
    REQUIRE_FALSE (levels.computing());
    // Force the real worker to remain pending while the sole history reader
    // drains the louder block. A broken promise also releases it on test unwind.
    std::promise<void> release;
    comp1::PendingPreviewTest::hold (levels, release);
    click();
    play (2);
    REQUIRE (p.learnCapture.end() != nullptr);
    levels.tick (0.01);
    REQUIRE (levels.computing());
    for (int i = 0; i < 256; ++i) buffer.setSample (0, i, 0.8f);
    p.processBlock (buffer, midi);
    levels.tick (0.01);
    REQUIRE (levels.computing());
    REQUIRE (comp1::PendingPreviewTest::high (levels) > -2.0);
    REQUIRE (levels.previewValue().isEmpty());
    release.set_value();
    awaitText ("exceeds captured");
    REQUIRE_FALSE (levels.computing());
    REQUIRE (levels.previewValue().isEmpty());
    REQUIRE_FALSE (button.getDescription().contains ("max GR"));
    // A loud prior backlog must not poison the next valid capture.
    for (int i = 0; i < 256; ++i) buffer.setSample (0, i, 0.8f);
    p.processBlock (buffer, midi);
    click();
    play (2);
    awaitText ("max GR");
    for (int i = 0; i < 256; ++i) buffer.setSample (0, i, 0.8f);
    p.processBlock (buffer, midi);
    awaitText ("exceeds captured");
    CHECK (levels.previewValue().isEmpty());
    CHECK (p.heldSettings() == settings);
    CHECK (p.session().editHistory().undoSteps() == undo);
    CHECK (save() == initial);
}

TEST_CASE ("Learn rate matrix uses native four-second mono and linked stereo capture", "[learn-rate412]")
{
    for (int channels : { 1, 2 })
    for (int hz : { 48000, 44100, 96000 })
    {
        INFO ("Hz " << hz << " channels " << channels);
        host::Playing h;
        auto& p = h.processor;
        host::SessionHost control;
        auto& reference = *control.processor;
        h.editor.reset();
        for (auto* processor : std::array<juce::AudioProcessor*, 2> { &p, &reference })
        {
            REQUIRE (processor->setBusesLayout (host::layout (channels == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono(), juce::AudioChannelSet::disabled())));
            processor->setRateAndBufferSizeDetails (hz, 512);
            processor->prepareToPlay (hz, 512);
        }
        h.reopen();
        auto& levels = h.expandedView().levelHistory();
        auto& button = h.showing<staple::IconButton> ("Learn Threshold");
        auto save = [&] { juce::MemoryBlock m; p.getStateInformation (m); return m; };
        const auto initial = save();
        const auto settings = p.heldSettings();
        const auto notifications = p.learnListener.notifications.load();
        const auto undo = p.session().editHistory().undoSteps();
        const auto side = p.session().compareSide();
        const auto dirty = p.session().isLoadedPresetModified();
        const auto latency = p.getLatencySamples();
        REQUIRE (reference.heldSettings() == settings);
        REQUIRE (reference.getLatencySamples() == latency);
        host::EditorHost::click (button);
        REQUIRE (levels.learning());
        juce::MidiBuffer midi;
        constexpr int sizes[] { 1, 15, 31, 509, 83, 7, 217 };
        auto render = [&] (int total, bool sustain) {
            for (int i = 0, j = 0; i < total; ++j)
            {
                const int n = std::min (total - i, sizes[j % 7]);
                juce::AudioBuffer<float> a (channels, n), b (channels, n);
                for (int k = 0; k < n; ++k)
                {
                    const int index = i + k;
                    const auto sample = sustain ? 0.34f : static_cast<float> (
                        0.35f * std::sin (static_cast<double> (index) * 48000 / hz * 0.061)
                        * std::clamp (static_cast<float> (index - hz) / (static_cast<float> (hz) / 5.f), 0.f, 1.f));
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        // Anti-phase capture. Only the right plane exceeds RMS later.
                        const float value = channels == 1 ? sample : ch == 1 ? -sample : sustain ? 0.f : sample;
                        a.setSample (ch, k, value);
                        b.setSample (ch, k, value);
                    }
                }
                reference.processBlock (a, midi);
                p.processBlock (b, midi);
                for (int ch = 0; ch < channels; ++ch)
                    REQUIRE (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), static_cast<size_t> (n) * sizeof (float)) == 0);
                i += n;
                if (! sustain)
                    REQUIRE (std::abs (levels.learnProgress() - i / (4.0 * hz)) < 1.e-9);
            }
        };
        render (4 * hz, false);
        REQUIRE (p.learnCapture.end() != nullptr);
        REQUIRE (h.settleUntil ([&] { return button.getDescription().contains ("max GR"); }));
        std::cout << "rate412 " << hz << " ch " << channels << " " << button.getDescription().toStdString() << std::endl;
        REQUIRE (levels.previewValue().contains ("15.1"));
        REQUIRE (button.getDescription().contains ("2.98 s"));
        render (8 * hz - 1, true);
        levels.tick (0.01);
        REQUIRE (levels.previewValue().isNotEmpty());
        render (1, true);
        levels.tick (0.01);
        REQUIRE (levels.previewValue().isEmpty());
        CHECK (settings == p.heldSettings());
        CHECK (notifications == p.learnListener.notifications.load());
        CHECK (undo == p.session().editHistory().undoSteps());
        CHECK (dirty == p.session().isLoadedPresetModified());
        CHECK (side == p.session().compareSide());
        CHECK (latency == p.getLatencySamples());
        CHECK (initial == save());
        host::EditorHost::click (button);
        REQUIRE (levels.learning());
        const auto old = p.learnCapture.request();
        p.releaseResources();
        const int changed = hz == 48000 ? 96000 : 48000;
        p.setRateAndBufferSizeDetails (changed, 512);
        p.prepareToPlay (changed, 512);
        levels.tick (0.01);
        CHECK_FALSE (p.learnCurrent (old));
        CHECK_FALSE (levels.learning());
        CHECK (levels.previewValue().isEmpty());
    }
}

TEST_CASE ("Learn rate matrix declines unsupported input before arming", "[learn-rate412]")
{
    for (int kind : { 0, 1, 2, 3, 4, 5 })
    {
        INFO ("refusal " << kind);
        host::Playing h;
        auto& p = h.processor;
        h.editor.reset();
        const int hz = kind == 0 ? 88200 : 48000;
        harness::useLayout (p, (kind == 1 || kind >= 3) ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono(),
                            (kind == 2 || kind == 5) ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::disabled());
        p.setRateAndBufferSizeDetails (hz, 256);
        p.prepareToPlay (hz, 256);
        if (kind == 1 || kind == 3 || kind == 4)
        {
            auto& param = host::parameter (p, "stereo_placement");
            const int index = kind == 1 ? 3 : kind - 2;
            param.setValueNotifyingHost (param.convertTo0to1 (static_cast<float> (index)));
            REQUIRE (static_cast<int> (p.heldSettings().stereoPlacement) == index);
        }
        if (kind == 2 || kind == 5)
        {
            host::parameter (p, "detection_source").setValueNotifyingHost (1.f);
            REQUIRE (p.heldSettings().detectionSource == comp1::DetectionSource::External);
        }
        h.reopen();
        const auto token = p.learnCapture.request();
        const auto settings = p.heldSettings();
        host::EditorHost::click (h.showing<staple::IconButton> ("Learn Threshold"));
        CHECK_FALSE (h.expandedView().levelHistory().learning());
        CHECK (p.learnCapture.request() == token);
        CHECK (settings == p.heldSettings());
    }
}

// Real Learn and Apply controls, the processor's host parameter callbacks and Session history.
namespace
{
struct ApplyRecorder final : juce::AudioProcessorListener
{
    explicit ApplyRecorder (comp1::PluginProcessor& source) : p (source) { p.addListener (this); }
    ~ApplyRecorder() override { p.removeListener (this); }
    comp1::PluginProcessor& p;
    std::multiset<int> starts, changes, ends;
    std::set<int> open;
    bool balanced = true;
    std::function<void()> afterFirst, afterFirstEnd;
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override
    {
        starts.insert (i);
        if (! open.insert (i).second) balanced = false;
    }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override
    {
        changes.insert (i);
        if (! open.contains (i)) balanced = false;
        if (changes.size() == 1 && afterFirst) afterFirst();
    }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int i) override
    {
        ends.insert (i);
        if (! open.erase (i)) balanced = false;
        if (ends.size() == 1 && afterFirstEnd) afterFirstEnd();
    }
};

void learnPassage (host::Playing& h, int hz, int channels)
{
    auto& p = h.processor;
    host::EditorHost::click (h.showing<staple::IconButton> ("Learn Threshold"));
    REQUIRE (h.expandedView().levelHistory().learning());
    juce::MidiBuffer midi;
    for (int offset = 0; offset < hz * 4; offset += 251)
    {
        const auto n = std::min (251, hz * 4 - offset);
        juce::AudioBuffer<float> block (channels, n);
        for (int i = 0; i < n; ++i)
        {
            // Nonzero quiet pre-roll, then a strong signal. Never use the
            // old first-window threshold writer, even during the first second.
            const int at = offset + i;
            const auto sample = at < hz ? 0.00001f : static_cast<float> (
                0.35 * std::sin (at * 48000.0 / hz * 0.061)
                * std::clamp (static_cast<double> (at - hz) / (hz * 0.2), 0.0, 1.0));
            block.setSample (0, i, sample);
            if (channels == 2) block.setSample (1, i, -sample);
        }
        p.processBlock (block, midi);
    }
    REQUIRE (h.settleUntil ([&] { return h.expandedView().levelHistory().canApply(); }));
    h.settle();
}

void prepareLearn (host::Playing& h, int hz, int channels)
{
    h.editor.reset();
    harness::useLayout (h.processor, channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(),
                        juce::AudioChannelSet::disabled());
    h.processor.setRateAndBufferSizeDetails (hz, 256);
    h.processor.prepareToPlay (hz, 256);
    h.reopen();
}
}

TEST_CASE ("Learn Apply commits only the reviewed tuple in one reversible edit", "[learn-apply]")
{
    for (const int hz : { 44100, 48000, 96000 })
    for (const int channels : { 1, 2 })
    {
        INFO ("rate " << hz << " channels " << channels);
        host::Playing h;
        prepareLearn (h, hz, channels);
        auto& p = h.processor;
        auto& session = p.session();
        auto& history = session.editHistory();
        auto& levels = h.expandedView().levelHistory();
        const auto other = p.heldSettings();
        session.selectCompareSide (plugkit::ui::CompareSide::B);
        host::set (p, "threshold", -29);
        host::set (p, "ratio", 2);
        host::set (p, "attack", 45);
        host::set (p, "auto_release", 1);
        host::set (p, "auto_threshold", 1);
        host::set (p, "detection_band_frequency", 1234); // inactive, must survive
        const auto prior = p.heldSettings();
        const auto saved = host::saved (p);
        const int depth = history.undoSteps();
        const auto notifications = p.learnListener.notifications.load();
        learnPassage (h, hz, channels);
        REQUIRE (p.heldSettings() == prior);
        REQUIRE (host::saved (p) == saved);
        REQUIRE (history.undoSteps() == depth);
        REQUIRE (p.learnListener.notifications.load() == notifications);
        REQUIRE (levels.review() != nullptr);
        CHECK (levels.review()->summary.contains ("Changes"));
        CHECK (levels.review()->summary.contains ("Threshold"));
        const auto target = comp1::PendingPreviewTest::rendered (levels);
        REQUIRE (target.thresholdDb > -16);
        REQUIRE (target.thresholdDb < -14);
        REQUIRE_FALSE (target.autoThreshold);
        REQUIRE_FALSE (target.autoRelease);
        REQUIRE (target.ratio == 4);
        REQUIRE (target.detectionEq == prior.detectionEq);
        std::multiset<int> expected;
        for (const auto& c : levels.review()->changes) expected.insert (c.parameter->getParameterIndex());
        REQUIRE (expected.size() >= 5);
        {
            ApplyRecorder recorder (p);
            host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
            levels.applyPreview(); // a duplicate dispatch cannot repeat the transaction
            CHECK (recorder.balanced);
            CHECK (recorder.open.empty());
            CHECK (recorder.starts == expected);
            CHECK (recorder.changes == expected);
            CHECK (recorder.ends == expected);
        }
        REQUIRE (p.heldSettings() == target);
        REQUIRE (history.undoSteps() == depth + 1);
        CHECK (session.compareSide() == plugkit::ui::CompareSide::B);
        CHECK_FALSE (levels.canApply());
        const auto applied = host::saved (p);
        history.undo();
        CHECK (p.heldSettings() == prior);
        CHECK (history.undoSteps() == depth);
        history.redo();
        CHECK (p.heldSettings() == target);
        session.selectCompareSide (plugkit::ui::CompareSide::A);
        CHECK (p.heldSettings() == other);
        session.selectCompareSide (plugkit::ui::CompareSide::B);
        CHECK (p.heldSettings() == target);
        host::SessionHost restored;
        host::restore (*restored.processor, applied);
        CHECK (restored.processor->heldSettings() == target);
        CHECK_FALSE (restored.history.canUndo());
        h.reopen();
        CHECK_FALSE (h.expandedView().levelHistory().canApply());
    }
}

TEST_CASE ("Learn Apply rechecks edits and pending input before the next tick", "[learn-apply]")
{
    for (int event = 0; event < 9; ++event)
    {
        INFO ("event " << event);
        host::Playing h;
        prepareLearn (h, 48000, 1);
        auto& p = h.processor;
        auto& levels = h.expandedView().levelHistory();
        auto& history = p.session().editHistory();
        auto& parameter = host::parameter (p, "threshold");
        if (event == 0) parameter.beginChangeGesture();
        learnPassage (h, 48000, 1);
        auto& button = h.showing<juce::TextButton> ("Apply Learn");
        switch (event)
        {
            case 0: break; // already gesturing before capture
            case 1: parameter.setValueNotifyingHost (parameter.getValue()); break;
            case 2: host::set (p, "threshold", -33); break;
            case 3:
                p.session().selectCompareSide (plugkit::ui::CompareSide::B);
                p.session().selectCompareSide (plugkit::ui::CompareSide::A);
                break;
            case 4: host::restore (p, host::saved (p)); break;
            case 5: host::EditorHost::click (h.showing<juce::TextButton> ("Discard Learn")); break;
            case 6: host::set (p, "detection_source", 1); break;
            case 7:
            {
                juce::AudioBuffer<float> block (1, 64);
                block.clear();
                block.setSample (0, 0, 0.85f);
                juce::MidiBuffer midi;
                p.processBlock (block, midi);
                break;
            }
            case 8: history.beginTransaction(); break;
        }
        const auto before = host::saved (p);
        const auto prior = p.heldSettings();
        const int depth = history.undoSteps();
        const auto notifications = p.learnListener.notifications.load();
        host::EditorHost::click (button);
        CHECK (p.heldSettings() == prior);
        CHECK (history.undoSteps() == depth);
        CHECK (host::saved (p) == before);
        CHECK (p.learnListener.notifications.load() == notifications);
        CHECK_FALSE (levels.canApply());
        if (event == 0) parameter.endChangeGesture();
        if (event == 8) history.endTransaction();
    }
}

TEST_CASE ("Learn Apply yields to a host edit between two writes", "[learn-apply]")
{
    host::Playing h;
    prepareLearn (h, 48000, 1);
    auto& p = h.processor;
    host::set (p, "ratio", 2);
    const auto before = p.heldSettings();
    auto& history = p.session().editHistory();
    const auto depth = history.undoSteps();
    learnPassage (h, 48000, 1);
    ApplyRecorder recorder (p);
    // A host notification on an unrelated, inactive band is still an edit.
    // Our first write must be retracted and no remaining change may land.
    recorder.afterFirst = [&] { host::set (p, "detection_band_frequency", 2345); };
    host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
    auto expected = before;
    expected.detectionEq.freeBand.filter.frequency = p.parameterState().getRawParameterValue ("detection_band_frequency")->load();
    REQUIRE (expected.detectionEq != before.detectionEq);
    CHECK (p.heldSettings() == expected);
    CHECK (history.undoSteps() == depth);
    CHECK (recorder.open.empty());
    CHECK (recorder.starts == recorder.ends);
    CHECK_FALSE (h.expandedView().levelHistory().canApply());
}

TEST_CASE ("Review reentrant automation on changed parameter", "[review414][learn-apply]")
{
    for (int mode : { 0, 1, 2 })
    {
        INFO ("Reentrant host mode " << mode);
        host::Playing h;
        prepareLearn (h, 48000, 1);
        auto& p = h.processor;
        host::set (p, "ratio", 2);
        host::set (p, "threshold", -29);
        auto& hist = p.session().editHistory();
        const auto depth = hist.undoSteps();
        learnPassage (h, 48000, 1);
        auto& levels = h.expandedView().levelHistory();
        const auto c = levels.review()->changes.front();
        REQUIRE (c.parameter == &host::parameter (p, "threshold"));

        ApplyRecorder r (p);
        float written = 0;
        r.afterFirst = [&] {
            if (mode == 0) host::set (p, "threshold", -33);
            if (mode == 1) c.parameter->setValueNotifyingHost (c.parameter->getValue());
            if (mode == 2) host::set (p, "ratio", 3);
            written = c.parameter->getValue();
        };
        host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
        if (mode != 2)
            CHECK (c.parameter->getValue() == written);
        else
            CHECK (c.parameter->getValue() == c.before);
        CHECK (p.heldSettings().ratio == (mode == 2 ? 3 : 2));
        CHECK (hist.undoSteps() == depth);
        CHECK (r.open.empty());
        CHECK (r.starts == r.ends);
        CHECK_FALSE (levels.canApply());
    }
}

TEST_CASE ("Review save during Apply", "[save414][learn-apply]")
{
    host::Playing h;
    prepareLearn (h, 48000, 1);
    auto& p = h.processor;
    host::set (p, "ratio", 2);
    host::set (p, "threshold", -29);
    const auto original = p.heldSettings();
    learnPassage (h, 48000, 1);
    const auto target = comp1::PendingPreviewTest::rendered (h.expandedView().levelHistory());
    juce::MemoryBlock saved;
    ApplyRecorder r (p);
    r.afterFirst = [&] { saved = host::saved (p); };
    host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
    REQUIRE (p.heldSettings() == target);
    REQUIRE (saved.getSize() > 0);
    host::SessionHost fresh;
    host::restore (*fresh.processor, saved);
    const auto restored = fresh.processor->heldSettings();
    const bool coherent = restored == target || restored == original;
    CHECK (coherent);
    CHECK (restored == original);
    host::restore (*fresh.processor, host::saved (p));
    CHECK (fresh.processor->heldSettings() == target);
}

TEST_CASE ("Learn keeps the old audio block during notifications and preserves prior history on conflict",
           "[review414][learn-apply]")
{
    host::Playing h, control;
    for (auto* instance : { &h, &control })
    {
        prepareLearn (*instance, 48000, 1);
        instance->edit ("ratio", 2);
        instance->edit ("threshold", -29);
        instance->edit ("threshold", -30);
        instance->processor.session().editHistory().undo();
        learnPassage (*instance, 48000, 1);
    }
    auto& p = h.processor;
    auto& history = p.session().editHistory();
    const auto depth = history.undoSteps();
    REQUIRE (depth > 0);
    REQUIRE (history.canRedo());
    juce::AudioBuffer<float> a (1, 256), b (1, 256);
    for (int i = 0; i < 256; ++i)
    {
        a.setSample (0, i, 0.31f);
        b.setSample (0, i, 0.31f);
    }
    juce::MidiBuffer midi;
    control.processor.processBlock (a, midi);
    ApplyRecorder r (p);
    bool called = false;
    r.afterFirst = [&] {
        called = true;
        p.processBlock (b, midi);
        host::set (p, "ratio", 3);
    };
    host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
    REQUIRE (called);
    CHECK (std::memcmp (a.getReadPointer (0), b.getReadPointer (0), 256 * sizeof (float)) == 0);
    CHECK (history.undoSteps() == depth);
    CHECK (history.canRedo());
    CHECK (p.heldSettings().ratio == 3);
    CHECK (p.heldSettings().thresholdDb == control.processor.heldSettings().thresholdDb);
}

TEST_CASE ("Host takes ownership during first gesture end", "[late][learn-apply]")
{
    for (int phase : { 0, 1, 2 })
        for (bool same : { false, true })
        {
            INFO ("Apply/Undo/Redo " << phase << " same-value " << same);
            host::Playing h;
            prepareLearn (h, 48000, 1);
            auto& p = h.processor;
            host::set (p, "threshold", -29);
            host::set (p, "ratio", 2);
            learnPassage (h, 48000, 1);
            auto& hist = p.session().editHistory();
            const auto run = [&] (int i)
            {
                if (i == 0) host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
                if (i == 1) hist.undo();
                if (i == 2) hist.redo();
            };
            for (int i = 0; i < phase; ++i) run (i);
            bool fired = false;
            const auto expected = same ? (phase == 1 ? 2 : 4) : 3;
            {
                ApplyRecorder r (p);
                r.afterFirstEnd = [&] {
                    fired = true;
                    auto& ratio = host::parameter (p, "ratio");
                    if (same) ratio.setValueNotifyingHost (ratio.getValue());
                    else host::set (p, "ratio", 3);
                };
                run (phase);
                REQUIRE (fired);
                CHECK (r.starts == r.ends);
                CHECK (r.open.empty());
            }
            REQUIRE (p.heldSettings().ratio == expected);
            if (phase == 1)
            {
                REQUIRE (hist.canRedo());
                hist.redo();
                CHECK (p.heldSettings().ratio == expected);
            }
            REQUIRE (hist.canUndo());
            hist.undo();
            CHECK (p.heldSettings().ratio == expected);
            CHECK (p.heldSettings().thresholdDb == -29);
            REQUIRE (hist.canRedo());
            hist.redo();
            CHECK (p.heldSettings().ratio == expected);
        }
}

TEST_CASE ("Host saves during Undo and Redo", "[late][learn-apply]")
{
    host::Playing h, control;
    for (auto* instance : { &h, &control })
    {
        prepareLearn (*instance, 48000, 1);
        host::set (instance->processor, "threshold", -29);
        host::set (instance->processor, "ratio", 2);
        learnPassage (*instance, 48000, 1);
    }
    auto& p = h.processor;
    const auto original = p.heldSettings();
    auto& hist = p.session().editHistory();
    const auto target = comp1::PendingPreviewTest::rendered (h.expandedView().levelHistory());
    for (auto* instance : { &h, &control })
        host::EditorHost::click (instance->showing<juce::TextButton> ("Apply Learn"));
    REQUIRE (p.heldSettings() == target);
    h.reopen(); // history owns no editor references
    juce::MidiBuffer midi;
    for (int i : { 0, 1 })
    {
        juce::AudioBuffer<float> a (1, 256), b (1, 256);
        const auto fill = [&] {
            for (int n = 0; n < 256; ++n)
            {
                a.setSample (0, n, 0.31f);
                b.setSample (0, n, 0.31f);
            }
        };
        fill();
        control.processor.processBlock (a, midi);
        p.processBlock (b, midi);
        fill();
        control.processor.processBlock (a, midi);
        juce::MemoryBlock data;
        ApplyRecorder r (p);
        r.afterFirst = [&] {
            data = host::saved (p);
            p.processBlock (b, midi);
            hist.undo(); // nested dispatch must be ignored
            hist.redo();
        };
        if (i) hist.redo();
        else hist.undo();
        REQUIRE (data.getSize() > 0);
        CHECK (r.balanced);
        CHECK (r.starts == r.ends);
        CHECK (std::memcmp (a.getReadPointer (0), b.getReadPointer (0), 256 * sizeof (float)) == 0);
        host::SessionHost fresh;
        host::restore (*fresh.processor, data);
        const auto got = fresh.processor->heldSettings();
        const bool coherent = got == original || got == target;
        CHECK (coherent);
        CHECK (got == (i ? original : target));
        CHECK (p.heldSettings() == (i ? target : original));
        if (i) control.processor.session().editHistory().redo();
        else control.processor.session().editHistory().undo();
    }
}

TEST_CASE ("Same-value takeover inside history replay retires the guarded action", "[late][learn-apply]")
{
    for (bool redo : { false, true })
    {
        host::Playing h;
        prepareLearn (h, 48000, 1);
        auto& p = h.processor;
        host::set (p, "threshold", -29);
        host::set (p, "ratio", 2);
        learnPassage (h, 48000, 1);
        auto& hist = p.session().editHistory();
        const int depth = hist.undoSteps();
        host::EditorHost::click (h.showing<juce::TextButton> ("Apply Learn"));
        REQUIRE (hist.undoSteps() == depth + 1);
        if (redo) hist.undo();
        auto& threshold = host::parameter (p, "threshold");
        const auto ratio = p.heldSettings().ratio;
        ApplyRecorder recorder (p);
        float written = -1;
        recorder.afterFirst = [&] {
            written = threshold.getValue();
            threshold.setValueNotifyingHost (written);
        };
        if (redo) hist.redo();
        else hist.undo();
        REQUIRE (written >= 0);
        CHECK (threshold.getValue() == written);
        CHECK (p.heldSettings().ratio == ratio);
        CHECK (hist.undoSteps() == depth);
        CHECK_FALSE (hist.canRedo());
        CHECK (recorder.starts == recorder.ends);
    }
}
