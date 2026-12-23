#include "EditorHost.h"
#include "Playing.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{

// The editor as drawn, one pixel per pixel of its window, into the snapshot folder (check.sh screens).
void snapshot (host::EditorHost& host, const juce::String& name)
{
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, name, {}, 1.0f);
}

void openOn (host::EditorHost& host, const juce::AudioChannelSet& channels)
{
    host.editor.reset();
    harness::useLayout (host.processor, channels);
    host.reopen();
}

// A 1 kHz sine at 48 kHz, at amplitude.
auto sine (double amplitude)
{
    return [amplitude] (int n) { return amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * n / 48000.0); };
}

} // namespace

TEST_CASE ("Expanded View snapshots: default at 100% and 200%, on mono, with Colour, in High Quality, with signal playing, a lit Clip Light, and the Preset browser open", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    snapshot (host, "expanded-default-100");

    host.showing<plugkit::ui::UiScaleMenu> ("UI Scale").pick (200);
    snapshot (host, "expanded-default-200");
    host.showing<plugkit::ui::UiScaleMenu> ("UI Scale").pick (100);

    openOn (host, juce::AudioChannelSet::mono());
    snapshot (host, "expanded-mono");

    openOn (host, juce::AudioChannelSet::stereo());
    host.edit (comp1::parameters::characterId, 3.0f);
    host.edit (comp1::parameters::colourId, 60.0f);
    snapshot (host, "expanded-opto-colour");
    host.edit (comp1::parameters::kneeId, 12.0f);
    snapshot (host, "expanded-ratio-knee");
    host.processor.session().editHistory().undo();
    host.processor.session().editHistory().undo();
    host.processor.session().editHistory().undo();

    // High Quality: the Processing Mode readout reads it.
    host.edit (comp1::parameters::processingModeId, 1.0f);
    snapshot (host, "expanded-high-quality");
    host.processor.session().editHistory().undo();

    // Playing: the Output Meter's bars, the Gain Reduction meter and the Detection Level ring up, as the editor's tick
    // reads them between blocks.
    for (int i = 0; i < 12; ++i)
    {
        host.play (4, 512, sine (0.5));
        host.settle (20);
    }
    harness::writeSnapshot (*host.editor, "expanded-playing", {}, 1.0f);

    // An over, well above whatever Gain Reduction the sine left.
    host.play (1, 512, [] (int n) { return n == 100 ? 8.0 : 0.0; });
    REQUIRE (host.settleUntil ([&] { return host.processor.isClipLit (0); }));
    snapshot (host, "expanded-clip-light");
    host.processor.clearClipLights();

    auto& presets = host.showing<juce::Button> ("Presets");
    REQUIRE (presets.onClick != nullptr);
    presets.onClick();
    snapshot (host, "expanded-preset-browser");
}

TEST_CASE ("Expanded View snapshots: the Level tab's Level and Gain Reduction Graph with a compressed tone stepping up and down, then a burst train, and under Global Bypass", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    // Clean at -30 dB, 4:1, a hard knee, a 10 ms Attack and a 100 ms Release: Attack and Release show at the tone's
    // steps, and pumping on a burst train of a 50 ms period.
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::ratioId, 4.0f);
    host.edit (comp1::parameters::kneeId, 0.0f);
    host.edit (comp1::parameters::attackId, 10.0f);
    host.edit (comp1::parameters::releaseId, 100.0f);
    const auto loud = sine (std::pow (10.0, -10.0 / 20.0)), quiet = sine (std::pow (10.0, -50.0 / 20.0));
    constexpr int period = 2400; // 50 ms at 48 kHz
    const auto burst = [&] (int n) { return n % period < period / 2 ? loud (n) : quiet (n); };
    // Seconds of signal, a few blocks between the editor's ticks.
    const auto playFor = [&host] (double seconds, auto&& signal) {
        for (int n = 0; n < static_cast<int> (seconds * 48000.0); n += 4 * 512)
        {
            host.play (4, 512, [&signal, n] (int i) { return signal (n + i); });
            host.settle (20);
        }
    };
    playFor (0.4, quiet);
    playFor (1.6, loud);
    playFor (0.6, quiet);
    playFor (2.4, burst);
    REQUIRE (host.expandedView().display().shownTab() == comp1::DisplayTab::level);
    harness::writeSnapshot (*host.editor, "expanded-level-graph", {}, 1.0f);

    // With no more audio the graph holds still while it and the Transfer Curve inset fade into Global Bypass.
    auto& display = host.expandedView().display();
    host.edit (comp1::parameters::globalBypassId, 1.0f);
    REQUIRE (host.settleUntil ([&] {
        return juce::exactlyEqual (display.levelGraph().globalBypassFade(), 1.0f) && juce::exactlyEqual (display.transferCurveInset().graph().globalBypassFade(), 1.0f)
               && juce::exactlyEqual (display.transferCurveInset().lookOf (comp1::InsetHandle::ratio).alpha, comp1::GlobalBypassFade::scale);
    }));
    harness::writeSnapshot (*host.editor, "expanded-level-graph-global-bypass", {}, 1.0f);
}

TEST_CASE ("Snapshots: the Transfer Curve inset with a hard and a wide Knee (with signal playing and under Global Bypass in the inset handles' snapshots)", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::ratioId, 4.0f);
    host.processor.setDisplayTab (comp1::DisplayTab::curve);
    auto& inset = host.expandedView().display().transferCurveInset();
    auto& graph = inset.graph();
    REQUIRE (host.settleUntil ([&] { return inset.isShowing(); }));

    host.edit (comp1::parameters::kneeId, 0.0f);
    REQUIRE (host.settleUntil ([&] { return juce::exactlyEqual (graph.curve().kneeDb, 0.0); }));
    host.settleAnimations();
    harness::writeSnapshot (inset, "inset-transfer-curve-hard-knee", {}, 2.0f);

    host.edit (comp1::parameters::kneeId, 24.0f);
    REQUIRE (host.settleUntil ([&] { return juce::exactlyEqual (graph.curve().kneeDb, 24.0); }));
    host.settleAnimations();
    harness::writeSnapshot (inset, "inset-transfer-curve-wide-knee", {}, 2.0f);
}

TEST_CASE ("Compact View snapshots: default at 100% and 200%, with Auto Threshold, and with the Preset browser open", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    snapshot (host, "compact-default-100");

    host.showing<plugkit::ui::UiScaleMenu> ("UI Scale").pick (200);
    snapshot (host, "compact-default-200");
    host.showing<plugkit::ui::UiScaleMenu> ("UI Scale").pick (100);

    host.processor.setAutoThreshold (true);
    snapshot (host, "compact-auto");
    host.processor.setAutoThreshold (false);

    auto& presets = host.showing<juce::Button> ("Presets");
    REQUIRE (presets.onClick != nullptr);
    presets.onClick();
    snapshot (host, "compact-preset-browser");
}

TEST_CASE ("Processing Mode popover snapshots: open in the Expanded View and the Compact View, in High Quality and in Zero Latency", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host.edit (comp1::parameters::processingModeId, 1.0f);
    host.edit (comp1::parameters::oversamplingId, 2.0f);
    host.edit (comp1::parameters::lookaheadId, 2.0f);
    host.openProcessingModePopover();
    snapshot (host, "expanded-processing-mode-popover");
    host.edit (comp1::parameters::processingModeId, 0.0f);
    snapshot (host, "expanded-processing-mode-popover-zero-latency");

    host.processingModePopover().close();
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    host.edit (comp1::parameters::processingModeId, 1.0f);
    host.openProcessingModePopover();
    snapshot (host, "compact-processing-mode-popover");
    host.processingModePopover().close();
    host::EditorHost::click (host.expandedView().viewSwitch());
}

TEST_CASE ("Output popover snapshots: open in the Expanded View and the Compact View, with Auto Gain on, and with parallel compression", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::autoGainId, 1.0f);
    host.edit (comp1::parameters::outputGainId, 1.0f);
    host.openOutputPopover();
    snapshot (host, "expanded-output-popover");

    host.outputPopover().close();
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    host.openOutputPopover();
    snapshot (host, "compact-output-popover");

    host.edit (comp1::parameters::mixId, 50.0f);
    snapshot (host, "compact-output-popover-parallel");
    host.outputPopover().close();
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::expanded);
    host.openOutputPopover();
    snapshot (host, "expanded-output-popover-parallel");
}

TEST_CASE ("Footer snapshots: the Output readout with Auto Gain off, then on, in the Expanded View and close up", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    // Threshold -30 dB with Output Gain +1 dB: the readout stays at +1.0 dB as Auto Gain engages.
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::outputGainId, 1.0f);
    for (const bool on : { false, true })
    {
        host.edit (comp1::parameters::autoGainId, on ? 1.0f : 0.0f);
        REQUIRE (host.settleUntil ([&] { return host.outputReadout().getDescription().contains ("Auto Gain") == on; }));
        const juce::String name = on ? "auto-gain-on" : "auto-gain-off";
        snapshot (host, "expanded-" + name);
        // Close up, at 3x: the footer's right end, from just left of the readout, over the window's background.
        auto& footer = host.footer();
        const auto right = host.editor->getLocalArea (&footer, footer.getLocalBounds().withLeft (footer.outputReadout().getX() - 24));
        harness::writeSnapshot (*host.editor, "footer-" + name, right, 3.0f);
    }
}

TEST_CASE ("Compact View snapshot: with signal playing, so the Gain Reduction meter and Threshold's reduction ring read", "[.screens]")
{
    host::Playing host;
    // -6 dB steady, 24 dB over a -30 dB Threshold at 4:1 with a hard knee: 18 dB of Gain Reduction.
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::ratioId, 4.0f);
    host.edit (comp1::parameters::kneeId, 0.0f);
    host::EditorHost::click (host.expandedView().viewSwitch());
    auto& meter = host.expandedView().gainReductionMeter();
    host.playFor (0.5, host::steady (-6.0));
    REQUIRE (host.keepPlayingUntil (host::steady (-6.0), [&] { return meter.shownDb() > 17.0; }));
    harness::writeSnapshot (*host.editor, "compact-playing", {}, 1.0f);
}

TEST_CASE ("Expanded View snapshots: the Transfer Curve inset's handles with signal playing, the Ratio handle hovered and the Threshold handle dragged with its readout card, Alt over and Alt-dragging the Threshold handle with the knee region shaded, then under Global Bypass", "[.screens]")
{
    host::Playing host;
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::ratioId, 4.0f);
    host.edit (comp1::parameters::kneeId, 6.0f);
    REQUIRE (host.expandedView().display().shownTab() == comp1::DisplayTab::level);
    host.playFor (1.0, sine (0.5));
    auto& inset = host.expandedView().display().transferCurveInset();
    harness::writeSnapshot (*host.editor, "expanded-inset-handles-playing", {}, 1.0f);

    // The pointer's events through the handles' own handlers: a test window isn't in front.
    auto& ratio = inset.handle (comp1::InsetHandle::ratio);
    const auto ratioCentre = inset.handleCentre (comp1::InsetHandle::ratio) - ratio.getPosition().toFloat();
    ratio.mouseEnter (harness::mouseEvent (ratio, ratioCentre));
    auto& threshold = inset.handle (comp1::InsetHandle::threshold);
    const auto thresholdCentre = inset.handleCentre (comp1::InsetHandle::threshold) - threshold.getPosition().toFloat();
    const auto held = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    threshold.mouseDown (harness::mouseEvent (threshold, thresholdCentre, held));
    threshold.mouseDrag (harness::mouseEvent (threshold, thresholdCentre + juce::Point<float> { 12.0f, 0.0f }, held, thresholdCentre));
    host.playFor (0.3, sine (0.5));
    harness::writeSnapshot (inset, "inset-handles-hovered-and-dragged", {}, 2.0f);
    threshold.mouseUp (harness::mouseEvent (threshold, thresholdCentre + juce::Point<float> { 12.0f, 0.0f }, {}, thresholdCentre));
    ratio.mouseExit (harness::mouseEvent (ratio, ratioCentre + juce::Point<float> { 30.0f, 0.0f }));

    // Alt over the Threshold handle: the knee region shaded and the Knee card; then an Alt-drag widening Knee.
    const auto alt = juce::ModifierKeys (juce::ModifierKeys::altModifier);
    // Where the drag above left it.
    const auto thresholdCentreNow = inset.handleCentre (comp1::InsetHandle::threshold) - threshold.getPosition().toFloat();
    threshold.mouseEnter (harness::mouseEvent (threshold, thresholdCentreNow, alt));
    host.playFor (0.3, sine (0.5));
    harness::writeSnapshot (inset, "inset-knee-alt-hovered", {}, 2.0f);
    const auto altHeld = alt.withFlags (juce::ModifierKeys::leftButtonModifier);
    threshold.mouseDown (harness::mouseEvent (threshold, thresholdCentreNow, altHeld));
    threshold.mouseDrag (harness::mouseEvent (threshold, thresholdCentreNow + juce::Point<float> { 0.0f, -30.0f }, altHeld, thresholdCentreNow));
    host.playFor (0.3, sine (0.5));
    harness::writeSnapshot (inset, "inset-knee-alt-dragged", {}, 2.0f);
    threshold.mouseUp (harness::mouseEvent (threshold, thresholdCentreNow + juce::Point<float> { 0.0f, -30.0f }, {}, thresholdCentreNow));
    threshold.mouseExit (harness::mouseEvent (threshold, thresholdCentreNow + juce::Point<float> { 30.0f, 0.0f }));
    host.edit (comp1::parameters::kneeId, 12.0f);
    host.playFor (0.3, sine (0.5));

    // A soft knee's two marks on the curve, the high one hovered: the knee region and the Knee card.
    auto& mark = inset.handle (comp1::InsetHandle::kneeHigh);
    REQUIRE (host.settleUntil ([&] { return mark.isVisible(); }));
    const auto markCentre = inset.handleCentre (comp1::InsetHandle::kneeHigh) - mark.getPosition().toFloat();
    mark.mouseEnter (harness::mouseEvent (mark, markCentre));
    host.playFor (0.3, sine (0.5));
    harness::writeSnapshot (inset, "inset-knee-marks-hovered", {}, 2.0f);
    mark.mouseExit (harness::mouseEvent (mark, markCentre + juce::Point<float> { 30.0f, 0.0f }));
    host.edit (comp1::parameters::kneeId, 6.0f);

    // Under Global Bypass, still playing so the dot stays up: the inset's curve, dot and handles dimmed.
    host.edit (comp1::parameters::globalBypassId, 1.0f);
    REQUIRE (host.keepPlayingUntil (sine (0.5), [&] {
        return juce::exactlyEqual (inset.graph().globalBypassFade(), 1.0f)
               && juce::exactlyEqual (inset.lookOf (comp1::InsetHandle::ratio).alpha, comp1::GlobalBypassFade::scale);
    }));
    harness::writeSnapshot (inset, "inset-handles-global-bypass", {}, 2.0f);
}

TEST_CASE ("Snapshots: the Timing Response inset on Clean, FET and Opto (its attack band and slow part), the Attack handle dragged with its readout card, Auto Release on (its band), and the Expanded View with both insets while signal plays", "[.screens]")
{
    host::Playing host;
    host.processor.setDisplayTab (comp1::DisplayTab::curve);
    auto& inset = host.expandedView().display().timingResponseInset();
    const auto drawsWhatIsHeld = [&] {
        return host.settleUntil ([&] {
            return inset.drawn().has_value() && inset.drawn()->request.settings == comp1::timingResponseShaping (host.processor.heldSettings());
        });
    };
    for (const auto style : { comp1::Character::Clean, comp1::Character::FET, comp1::Character::Opto })
    {
        host.edit (comp1::parameters::characterId, static_cast<float> (style));
        const juce::String name = style == comp1::Character::Clean ? "clean" : style == comp1::Character::FET ? "fet" : "opto";
        REQUIRE (drawsWhatIsHeld());
        host.settleAnimations();
        harness::writeSnapshot (inset, "inset-timing-response-" + name, {}, 2.0f);

        auto& attack = inset.handle (comp1::TimingHandle::attack);
        const auto centre = inset.handleCentre (comp1::TimingHandle::attack) - attack.getPosition().toFloat();
        const auto held = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
        attack.mouseDown (harness::mouseEvent (attack, centre, held));
        attack.mouseDrag (harness::mouseEvent (attack, centre + juce::Point<float> { 15.0f, 0.0f }, held, centre));
        REQUIRE (drawsWhatIsHeld());
        harness::writeSnapshot (inset, "inset-timing-response-" + name + "-attack-dragged", {}, 2.0f);
        attack.mouseUp (harness::mouseEvent (attack, centre + juce::Point<float> { 15.0f, 0.0f }, {}, centre));

        host.edit (comp1::parameters::autoReleaseId, 1.0f);
        REQUIRE (drawsWhatIsHeld());
        host.settleAnimations();
        harness::writeSnapshot (inset, "inset-timing-response-" + name + "-auto-release", {}, 2.0f);
        host.edit (comp1::parameters::autoReleaseId, 0.0f);
    }
    REQUIRE (drawsWhatIsHeld());
    host.playFor (1.0, sine (0.5));
    harness::writeSnapshot (*host.editor, "expanded-timing-response-inset-playing", {}, 1.0f);

    host.edit (comp1::parameters::globalBypassId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return juce::exactlyEqual (inset.curveAlpha(), comp1::GlobalBypassFade::scale); }));
    harness::writeSnapshot (inset, "inset-timing-response-global-bypass", {}, 2.0f);
}

TEST_CASE ("Layout snapshots: the Expanded View at its default and minimum sizes, the Detection section collapsed and open, and the Compact View at its one size, in High Quality at 4x, with each footer close up in High Quality and in Zero Latency", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    // High Quality at 4x: the Processing Mode readout reads "High Quality 4x".
    host.edit (comp1::parameters::processingModeId, 1.0f);
    host.edit (comp1::parameters::oversamplingId, 2.0f);
    REQUIRE (host.settleUntil ([&] { return host.processingModeReadout().getButtonText() == "High Quality 4x"; }));
    // Close up, at 2x: the whole footer, in High Quality, then in Zero Latency.
    const auto footerCloseUps = [&host] (const juce::String& name) {
        auto& footer = host.footer();
        const auto area = host.editor->getLocalArea (&footer, footer.getLocalBounds());
        host.settleAnimations();
        harness::writeSnapshot (*host.editor, "footer-" + name + "-high-quality", area, 2.0f);
        host.edit (comp1::parameters::processingModeId, 0.0f);
        host.settleAnimations();
        harness::writeSnapshot (*host.editor, "footer-" + name + "-zero-latency", area, 2.0f);
        host.edit (comp1::parameters::processingModeId, 1.0f);
    };
    const auto& window = comp1::PluginProcessor::expandedWindow;
    const auto showDetection = [&host] (bool detectionOpen) {

        host.processor.setDisplayTab (detectionOpen ? comp1::DisplayTab::spectrum : comp1::DisplayTab::level);
        REQUIRE (host.settleUntil ([&] {
            return host.expandedView().display().spectrumDisplay().isShowing() == detectionOpen;
        }));
    };
    for (const auto& [size, name] : { std::pair { window.defaultSize, "default" }, std::pair { window.minimum, "minimum" } })
    {
        showDetection (false);
        host.editor->setSize (size.x, size.y);
        snapshot (host, juce::String ("layout-expanded-") + name);
        footerCloseUps (juce::String ("expanded-") + name);

        // The window grows as far as keeps the display at its minimum.
        showDetection (true);
        snapshot (host, juce::String ("layout-expanded-") + name + "-detection-open");
    }
    showDetection (false);

    // The Compact View opens at its minimum, which is its default too.
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    snapshot (host, "layout-compact");
    footerCloseUps ("compact");
}

TEST_CASE ("Snapshots: the help strip under the pointer on controls that gained or changed a line", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host.settleAnimations();
    auto* strip = harness::findChild<plugkit::ui::HelpStrip> (*host.editor);
    REQUIRE (strip != nullptr);
    for (const auto* title : { "Output Meter", "Release", "Colour", "Threshold", "Display", "Character" })
    {
        // The showing control whose own line has that title, as the pointer over it shows.
        auto* control = harness::findChild<juce::Component> (*host.editor, [title] (juce::Component& c) {
            return c.isShowing() && staple::helpTextOf (c).isNotEmpty() && staple::helpAt (&c).title == title;
        });
        REQUIRE (control != nullptr);
        strip->showHelpOf (control);
        if (juce::String (title) == "Output Meter")
            CHECK (strip->shown().text.endsWith ("dBFS"));
        host.settle();
        harness::writeSnapshot (*host.editor, juce::String ("help-") + juce::String (title).toLowerCase().replace (" ", "-"), {}, 2.0f);
    }
}
