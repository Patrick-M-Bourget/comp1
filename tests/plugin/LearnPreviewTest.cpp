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
        unchanged();
    }
    // Optional inspection in the existing desktop harness. No DAW or audio device.
    if (juce::SystemStats::getEnvironmentVariable ("COMP1_INSPECT_PREVIEW", {}) == "1")
        for (int second = 0; second < 20; ++second) h.settle (1000);
    REQUIRE (button.getDescription().contains ("out "));
    REQUIRE (button.getDescription().contains ("2.98/4s"));
    auto& param = host::parameter (p, "threshold");
    const auto notify = [&] { param.setValueNotifyingHost (param.getValue()); };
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
