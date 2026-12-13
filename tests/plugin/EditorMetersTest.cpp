// The Expanded View's Gain Reduction meter and its display's State Light and Limit light, the Detection Level ring on
// Threshold and the Ceiling ring, which read the editor's level history.

#include "Measure.h"
#include "Playing.h"
#include "plugkit/ui/staple/Tokens.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using Catch::Matchers::WithinAbs;
namespace parameters = comp1::parameters;

namespace
{

using host::Playing;
using host::silence;
using host::sine;
using host::steady;
using host::checkFallsAt20DbPerSecond;

} // namespace

TEST_CASE ("The Gain Reduction meter reads 0 with no compression, and repaints only while it moves")
{
    Playing host;
    host.playFor (0.2, silence());
    CHECK (host.meter().shownDb() == 0.0);
    // Below Threshold: still nothing to show, and nothing repainted.
    auto& repaints = harness::countRepaintsOf (host.meter());
    host.playFor (0.3, sine (0.01));
    CHECK (host.meter().shownDb() == 0.0);
    CHECK (repaints.count == 0);
    host.meter().setCachedComponentImage (nullptr);
}

TEST_CASE ("The Gain Reduction meter's rail is the design system's meter track as the Output Meter's is")
{
    Playing host;
    host.playFor (0.2, silence());
    auto& meter = host.meter();
    REQUIRE (meter.shownDb() == 0.0);
    // Drawn alone, over nothing: the rail runs down the meter's right half, and its middle is its own colour, with no
    // bar over it.
    const auto snapshot = meter.createComponentSnapshot (meter.getLocalBounds(), false);
    const auto rail = snapshot.getPixelAt (meter.getWidth() * 3 / 4, meter.getHeight() / 2);
    const auto track = staple::tokens::colour::meterTrack;
    CHECK (static_cast<int> (rail.getRed()) == static_cast<int> (track.getRed()));
    CHECK (static_cast<int> (rail.getGreen()) == static_cast<int> (track.getGreen()));
    CHECK (static_cast<int> (rail.getBlue()) == static_cast<int> (track.getBlue()));
    CHECK (std::abs (static_cast<int> (rail.getAlpha()) - static_cast<int> (track.getAlpha())) <= 1);
}

TEST_CASE ("On a steady level above Threshold the Gain Reduction meter reads the Transfer Curve's Gain Reduction, and falls at 20 dB/s when the tone stops")
{
    Playing host;
    // -30 dB at 4:1 with a hard knee and a quick Release, so the compressor gives its gain back at once and the meter's
    // fall is its own.
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::ratioId, 4.0f);
    host.edit (parameters::kneeId, 0.0f);
    host.edit (parameters::releaseId, 5.0f);
    // A steady -6 dB reads -6 dB: 24 dB over Threshold, of which 4:1 takes off 18.
    auto& repaints = harness::countRepaintsOf (host.meter());
    host.playFor (0.5, steady (-6.0));
    // Read just after a tick that read records, as it rises at once: a busy machine's tick may fall a little first.
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return std::abs (host.meter().shownDb() - 18.0) <= 0.5; }));
    CHECK (repaints.count > 0);
    host.meter().setCachedComponentImage (nullptr);

    // Read as a meter, titled and valued, and no stop for Tab.
    auto* handler = host.meter().getAccessibilityHandler();
    REQUIRE (handler != nullptr);
    CHECK (handler->getRole() == juce::AccessibilityRole::progressBar);
    CHECK (handler->getTitle() == "Gain Reduction");
    CHECK (handler->getValueInterface()->isReadOnly());
    CHECK (handler->getValueInterface()->getCurrentValueAsString().endsWith (" dB"));
    CHECK_FALSE (host.meter().getWantsKeyboardFocus());

    checkFallsAt20DbPerSecond (host, [&] { return host.meter().shownDb(); }, 0.0);
}

TEST_CASE ("With the Gate closed on a quiet passage the display's State Light reads Gating, and the compressor's meter 0")
{
    Playing host;
    host.edit (parameters::gateId, 1.0f);
    host.edit (parameters::gateThresholdId, -20.0f);
    host.edit (parameters::gateRangeId, 20.0f);
    auto& display = host.display();
    // A steady -50 dB, 30 dB under Gate Threshold, closes the Gate by all of Gate Range. It is under the compressor's
    // Threshold, and the Limiter is off: only the Gate acts.
    host.playFor (0.5, steady (-50.0));
    CHECK (host.keepPlayingUntil (steady (-50.0), [&] { return display.stateText() == "Gating"; }));
    CHECK (host.meter().shownDb() == 0.0);
    CHECK_FALSE (display.showsLimitLight());

    // A steady -6 dB opens the Gate: the light stops reading Gating once it has been held.
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return display.stateText() != "Gating"; }));
}

TEST_CASE ("In Zero Latency the Limit light shows while the Limiter is on, and lights while it takes a level over Ceiling")
{
    Playing host;
    host.edit (parameters::processingModeId, 0.0f);
    // The compressor at 1:1, so that only the Limiter acts.
    host.edit (parameters::ratioId, 1.0f);
    host.edit (parameters::ceilingId, 0.0f);
    auto& display = host.display();
    host.playFor (0.3, steady (-6.0));
    CHECK_FALSE (display.showsLimitLight());
    host.edit (parameters::limiterId, 1.0f);
    host.edit (parameters::outputGainId, 6.0f);
    host.playFor (0.5, steady (-6.0));
    CHECK (display.showsLimitLight());
    // With +12 dB it is 6 dB over.
    host.edit (parameters::outputGainId, 12.0f);
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return display.isLimitLit(); }));
    CHECK (display.stateText() == "Listening");
    // Back under Ceiling, it goes dark once it has been held.
    host.edit (parameters::outputGainId, -12.0f);
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return ! display.isLimitLit(); }));
}

TEST_CASE ("With the compressor acting the State Light reads Compressing, over the Gate")
{
    Playing host;
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::ratioId, 4.0f);
    host.edit (parameters::kneeId, 0.0f);
    host.playFor (0.5, steady (-6.0));
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return std::abs (host.meter().shownDb() - 18.0) <= 0.5; }));
    CHECK (host.display().stateText() == "Compressing");
}

TEST_CASE ("With the Gate and the Limiter off, a level that would have them act lights neither")
{
    Playing host;
    host.edit (parameters::gateThresholdId, -20.0f);
    host.edit (parameters::gateRangeId, 20.0f);
    host.edit (parameters::ratioId, 1.0f);
    host.edit (parameters::ceilingId, 0.0f);
    // Under Gate Threshold.
    host.playFor (0.5, steady (-50.0));
    CHECK (host.display().stateText() == "Listening");
    // 6 dB over Ceiling.
    host.edit (parameters::outputGainId, 12.0f);
    host.playFor (0.5, steady (-6.0));
    CHECK_FALSE (host.display().showsLimitLight());
    CHECK_FALSE (host.display().isLimitLit());
}

TEST_CASE ("With no audio the State Light reads Listening, and under Global Bypass Bypassed")
{
    Playing host;
    host.playFor (0.3, silence());
    CHECK (host.display().stateText() == "Listening");
    host.edit (parameters::globalBypassId, 1.0f);
    host.playFor (0.1, silence());
    CHECK (host.display().stateText() == "Bypassed");
}

TEST_CASE ("The Detection Level ring fills Threshold's lane to the Detection Level on Threshold's scale, and falls at 20 dB/s after")
{
    Playing host;
    CHECK (host.ring().shownDb() == -60.0);
    host.playFor (0.3, sine (std::pow (10.0, -12.0 / 20.0)));
    CHECK (host.keepPlayingUntil (sine (std::pow (10.0, -12.0 / 20.0)), [&] { return std::abs (host.ring().shownDb() + 12.0) <= 0.5; }));
    checkFallsAt20DbPerSecond (host, [&] { return host.ring().shownDb(); }, -60.0);

    // Display only: a press on the lane leaves Threshold where it was, and its tooltip lines are empty.
    auto& knob = host.knob ("Threshold");
    const float threshold = host.value (parameters::thresholdId);
    const auto onLane = knob.getFaceCentre().translated (0.0f, -(knob.getFaceRadius() + staple::tokens::knob::ringOffset));
    REQUIRE (knob.isOnRing (onLane));
    const auto mods = juce::ModifierKeys::leftButtonModifier;
    knob.mouseDown (harness::mouseEvent (knob, onLane, mods));
    knob.mouseDrag (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), mods, onLane));
    knob.mouseUp (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), {}, onLane));
    CHECK (host.value (parameters::thresholdId) == threshold);
    CHECK (host.ring().ringTitle().isEmpty());
    CHECK (host.ring().ringValue().isEmpty());
}

TEST_CASE ("The Ceiling ring, in the output popover, fills Ceiling's lane down from its top by the Limiter's Gain Reduction, on Ceiling's scale, and falls at 20 dB/s after")
{
    Playing host;
    host.openOutputPopover();
    CHECK (host.ceilingRing().shownDb() == 0.0);
    // A steady 0 dB level at 1:1, so the compressor leaves it alone, into the Limiter at -6 dBFS: 6 dB of Gain Reduction.
    host.edit (parameters::ratioId, 1.0f);
    host.edit (parameters::limiterId, 1.0f);
    host.edit (parameters::ceilingId, -6.0f);
    host.playFor (0.3, steady (0.0));
    CHECK (host.keepPlayingUntil (steady (0.0), [&] { return std::abs (host.ceilingRing().shownDb() - 6.0) <= 0.5; }));
    // Filled from Ceiling's top, 0 dBFS, down to -6 dBFS: the top fifth of its -30 to 0 dBFS sweep.
    CHECK_THAT (host.ceilingRing().filledFrom(), WithinAbs (0.8, 0.02));
    checkFallsAt20DbPerSecond (host, [&] { return host.ceilingRing().shownDb(); }, 0.0);

    // Display only: a press on the lane leaves Ceiling where it was, and its tooltip lines are empty.
    auto& knob = host.knob ("Ceiling");
    const float ceiling = host.value (parameters::ceilingId);
    const auto onLane = knob.getFaceCentre().translated (0.0f, -(knob.getFaceRadius() + staple::tokens::knob::ringOffset));
    REQUIRE (knob.isOnRing (onLane));
    const auto mods = juce::ModifierKeys::leftButtonModifier;
    knob.mouseDown (harness::mouseEvent (knob, onLane, mods));
    knob.mouseDrag (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), mods, onLane));
    knob.mouseUp (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), {}, onLane));
    CHECK (host.value (parameters::ceilingId) == ceiling);
    CHECK (host.ceilingRing().ringTitle().isEmpty());
    CHECK (host.ceilingRing().ringValue().isEmpty());
}

TEST_CASE ("With the Limiter off the Ceiling ring stays empty and repaints nothing, on a level that would have it act")
{
    Playing host;
    host.openOutputPopover();
    host.edit (parameters::ratioId, 1.0f);
    host.edit (parameters::ceilingId, -6.0f);
    auto& repaints = harness::countRepaintsOf (host.knob ("Ceiling"));
    host.playFor (0.5, steady (0.0));
    CHECK (host.ceilingRing().shownDb() == 0.0);
    CHECK (repaints.count == 0);
    host.knob ("Ceiling").setCachedComponentImage (nullptr);
}

TEST_CASE ("With Detection Source External and no Sidechain, the Detection Level ring stays at the floor")
{
    Playing host;
    host.edit (parameters::detectionSourceId, 1.0f);
    host.playFor (0.3, sine (0.5));
    CHECK (host.ring().shownDb() == -60.0);
}
