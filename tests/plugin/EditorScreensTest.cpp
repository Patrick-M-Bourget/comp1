#include "EditorHost.h"
#include "Playing.h"
#include "comp1/Style.h"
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

TEST_CASE ("Expanded View snapshots: default at 100% and 200%, on mono, with Comp Follow on and off, the Compressor's panel open, in High Quality, with signal playing, a lit Clip Light, and the Preset browser open", "[.screens]")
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
    // Comp Follow on (Opto, Comp at 80%), Threshold and Ratio showing the Comp Curve's and Auto Gain on; then off,
    // as the toggle turns it off.
    REQUIRE (host.processor.chooseStyle (comp1::Style::Opto));
    host.edit (comp1::parameters::compId, 80.0f);
    snapshot (host, "expanded-comp-follow-on");
    REQUIRE (host.processor.stopFollowingComp());
    snapshot (host, "expanded-comp-follow-off");
    // The Compressor's panel open beside Comp: Threshold, the icons, Follow, and Ratio with Knee on its ring.
    host.edit (comp1::parameters::kneeId, 12.0f);
    host.openCompressorPanel();
    snapshot (host, "expanded-compressor-panel-open");
    host.expandedView().mainPanel().showCompressorPanel (false, false);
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
    REQUIRE (host.processor.chooseStyle (comp1::Style::Clean));
    host.edit (comp1::parameters::compFollowId, 0.0f);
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
    // Clean at -30 dB and 4:1, its Comp Follow off, so the stored settings draw.
    REQUIRE (host.processor.chooseStyle (comp1::Style::Clean));
    host.edit (comp1::parameters::compFollowId, 0.0f);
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

TEST_CASE ("Expanded View snapshots: the Gain Reduction meter reading with the LIMIT light lit, then the state light reading Gating", "[.screens]")
{
    host::Playing host;
    // A loud passage the compressor takes 18 dB off (-30 dB at 4:1, a hard knee), which Output Gain then takes 12 dB
    // over Ceiling for the Limiter; then a quiet one under Gate Threshold, which the Gate closes on by all of Gate Range,
    // while the other two meters fall.
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::ratioId, 4.0f);
    host.edit (comp1::parameters::kneeId, 0.0f);
    host.edit (comp1::parameters::outputGainId, 36.0f);
    host.edit (comp1::parameters::limiterId, 1.0f);
    host.edit (comp1::parameters::ceilingId, 0.0f);
    host.edit (comp1::parameters::gateId, 1.0f);
    host.edit (comp1::parameters::gateThresholdId, -40.0f);
    host.edit (comp1::parameters::gateRangeId, 20.0f);
    host.edit (comp1::parameters::gateReleaseId, 20.0f);
    REQUIRE (host.keepPlayingUntil (host::steady (-6.0), [&] { return host.meter().shownDb() > 6.0 && host.display().isLimitLit(); }));
    CHECK (host.display().stateText() == "Compressing");
    harness::writeSnapshot (*host.editor, "expanded-gain-reduction-meters", {}, 1.0f);
    REQUIRE (host.keepPlayingUntil (host::steady (-60.0), [&] { return host.display().stateText() == "Gating"; }));
    harness::writeSnapshot (*host.editor, "expanded-gating", {}, 1.0f);
}

TEST_CASE ("Expanded View snapshot: the output popover open, its Ceiling ring filled with the Limiter's Gain Reduction", "[.screens]")
{
    host::Playing host;
    host.openOutputPopover();
    // A steady 0 dB level at 1:1 into the Limiter at -12 dBFS: 12 dB of Gain Reduction, the top two fifths of
    // Ceiling's lane.
    host.edit (comp1::parameters::ratioId, 1.0f);
    host.edit (comp1::parameters::limiterId, 1.0f);
    host.edit (comp1::parameters::ceilingId, -12.0f);
    host.playFor (0.5, host::steady (0.0));
    REQUIRE (host.keepPlayingUntil (host::steady (0.0), [&] { return std::abs (host.ceilingRing().shownDb() - 12.0) <= 0.5; }));
    harness::writeSnapshot (*host.editor, "expanded-ceiling-ring", {}, 1.0f);
}

TEST_CASE ("Compact View snapshots: default at 100% and 200%, with Comp Follow on and off, and with the Preset browser open", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    snapshot (host, "compact-default-100");

    host.showing<plugkit::ui::UiScaleMenu> ("UI Scale").pick (200);
    snapshot (host, "compact-default-200");
    host.showing<plugkit::ui::UiScaleMenu> ("UI Scale").pick (100);

    // Comp Follow on (Opto, Comp at 80%), then off as grabbing Threshold in the Expanded View turns it off: Comp stays.
    REQUIRE (host.processor.chooseStyle (comp1::Style::Opto));
    host.edit (comp1::parameters::compId, 80.0f);
    snapshot (host, "compact-comp-follow-on");
    REQUIRE (host.processor.stopFollowingComp());
    snapshot (host, "compact-comp-follow-off");
    for (int i = 0; i < 3; ++i)
        host.processor.session().editHistory().undo();

    auto& presets = host.showing<juce::Button> ("Presets");
    REQUIRE (presets.onClick != nullptr);
    presets.onClick();
    snapshot (host, "compact-preset-browser");
}

TEST_CASE ("Compact View snapshots: each Style's Compact Slots, at 100%", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    auto& style = host.parameter (comp1::parameters::styleId);
    for (const auto each : comp1::PluginProcessor::offeredStyles())
    {
        REQUIRE (host.processor.chooseStyle (each));
        host.settle();
        snapshot (host, "compact-style-" + style.getText (style.convertTo0to1 (static_cast<float> (each)), 100).toLowerCase());
    }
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

TEST_CASE ("Output popover snapshots: open in the Expanded View and the Compact View, with Auto Gain on, with Comp Follow on, and with Dry mixed in", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    // Auto Gain on at Threshold -30 dB, Output Gain +1 dB and the Limiter on at -1 dBFS.
    host.edit (comp1::parameters::compFollowId, 0.0f);
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::autoGainId, 1.0f);
    host.edit (comp1::parameters::outputGainId, 1.0f);
    host.edit (comp1::parameters::limiterId, 1.0f);
    host.edit (comp1::parameters::ceilingId, -1.0f);
    host.openOutputPopover();
    snapshot (host, "expanded-output-popover");

    // Comp Follow on (Opto, Comp at 80%), Auto Gain on as choosing the Style writes it.
    REQUIRE (host.processor.chooseStyle (comp1::Style::Opto));
    host.edit (comp1::parameters::compId, 80.0f);
    snapshot (host, "expanded-output-popover-comp-follow");

    host.outputPopover().close();
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    host.openOutputPopover();
    snapshot (host, "compact-output-popover-comp-follow");
    host.edit (comp1::parameters::compFollowId, 0.0f);
    snapshot (host, "compact-output-popover");

    // Parallel compression: Dry at -12 dB, Wet at -2 dB, the readout's mark showing.
    host.edit (comp1::parameters::dryId, -12.0f);
    host.edit (comp1::parameters::wetId, -2.0f);
    snapshot (host, "compact-output-popover-parallel");
    host.outputPopover().close();
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::expanded);
    host.openOutputPopover();
    snapshot (host, "expanded-output-popover-parallel");
}

TEST_CASE ("Footer snapshots: the Output readout with Auto Gain off, then on with its dot, in the Expanded View and close up", "[.screens]")
{
    host::EditorHost host;
    openOn (host, juce::AudioChannelSet::stereo());
    // Threshold -30 dB with Output Gain +1 dB: the readout reads +1.0 dB, then +8.9 dB with Auto Gain's estimate.
    host.edit (comp1::parameters::compFollowId, 0.0f);
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::outputGainId, 1.0f);
    for (const bool on : { false, true })
    {
        host.edit (comp1::parameters::autoGainId, on ? 1.0f : 0.0f);
        REQUIRE (host.settleUntil ([&] { return host.footer().autoGainDot().isVisible() == on; }));
        const juce::String name = on ? "auto-gain-on" : "auto-gain-off";
        snapshot (host, "expanded-" + name);
        // Close up, at 3x: the footer's right end, from just left of the readout, over the window's background.
        auto& footer = host.footer();
        const auto right = host.editor->getLocalArea (&footer, footer.getLocalBounds().withLeft (footer.outputReadout().getX() - 24));
        harness::writeSnapshot (*host.editor, "footer-" + name, right, 3.0f);
    }
}

TEST_CASE ("Compact View snapshot: with signal playing, so the Gain Reduction meter and Comp's Detection Level ring read", "[.screens]")
{
    host::Playing host;
    // -6 dB steady, 24 dB over a -30 dB Threshold at 4:1 with a hard knee: 18 dB of Gain Reduction.
    host.edit (comp1::parameters::thresholdId, -30.0f);
    host.edit (comp1::parameters::ratioId, 4.0f);
    host.edit (comp1::parameters::kneeId, 0.0f);
    host::EditorHost::click (host.expandedView().viewSwitch());
    auto& meter = host.expandedView().compactView().gainReductionMeter();
    host.playFor (0.5, host::steady (-6.0));
    REQUIRE (host.keepPlayingUntil (host::steady (-6.0), [&] { return meter.shownDb() > 17.0; }));
    harness::writeSnapshot (*host.editor, "compact-playing", {}, 1.0f);
}

TEST_CASE ("Expanded View snapshots: the Transfer Curve inset's handles with signal playing, the Ratio handle hovered and the Threshold handle dragged with its readout card, Alt over and Alt-dragging the Threshold handle with the knee region shaded, then under Global Bypass", "[.screens]")
{
    host::Playing host;
    REQUIRE (host.processor.chooseStyle (comp1::Style::Clean));
    host.edit (comp1::parameters::compFollowId, 0.0f);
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
    for (const auto style : { comp1::Style::Clean, comp1::Style::FET, comp1::Style::Opto })
    {
        REQUIRE (host.processor.chooseStyle (style));
        const juce::String name = style == comp1::Style::Clean ? "clean" : style == comp1::Style::FET ? "fet" : "opto";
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
    REQUIRE (host.processor.chooseStyle (comp1::Style::Clean));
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
    const auto showAdvanced = [&host] (bool advanced, bool detectionOpen) {
        host.processor.setAdvancedOpen (advanced);
        host.processor.setDetectionOpen (detectionOpen);
        REQUIRE (host.settleUntil ([&] {
            return host.expandedView().showsAdvanced() == advanced && host.expandedView().detectionSection().isOpen() == detectionOpen;
        }));
    };
    for (const auto& [size, name] : { std::pair { window.defaultSize, "default" }, std::pair { window.minimum, "minimum" } })
    {
        showAdvanced (false, false);
        host.editor->setSize (size.x, size.y);
        snapshot (host, juce::String ("layout-expanded-") + name);
        footerCloseUps (juce::String ("expanded-") + name);
        showAdvanced (true, false);
        snapshot (host, juce::String ("layout-expanded-") + name + "-advanced");
        // The window grows as far as keeps the display at its minimum.
        showAdvanced (true, true);
        snapshot (host, juce::String ("layout-expanded-") + name + "-advanced-detection-open");
    }
    showAdvanced (false, false);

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
    for (const auto* title : { "Output Meter", "Comp", "Release", "Colour", "Threshold", "Display", "Style" })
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
