// GR bar, passive Threshold ring and detector levels share the live editor history.
#include "Measure.h"
#include "Playing.h"
#include "plugkit/OutputLevel.h"
#include "plugkit/Units.h"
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

TEST_CASE ("The meter shows compression on a steady tone")
{
    Playing host;
    host.edit (parameters::thresholdId, -30.0f);
    host.edit (parameters::ratioId, 4.0f);
    host.edit (parameters::kneeId, 0.0f);
    host.playFor (0.5, steady (-6.0));
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return std::abs (host.meter().shownDb() - 18.0) <= 0.5; }));
    auto& ring = host.expandedView().mainPanel().gainReductionRing();
    CHECK (host.keepPlayingUntil (steady (-6.0), [&] { return std::abs (ring.shownDb() - 18.0) <= 0.5; }));
    CHECK (std::abs (ring.filledFrom() - 0.25) < 0.025);
    CHECK_FALSE (ring.handler().isInteractive());
}

TEST_CASE ("Silence leaves the meter at zero through Global Bypass")
{
    Playing host;
    host.playFor (0.3, silence());
    host.edit (parameters::globalBypassId, 1.0f);
    host.playFor (0.1, silence());
    CHECK (host.meter().shownDb() == 0.0);
}

TEST_CASE ("KEY shows the Detection Level, and falls at 20 dB/s after")
{
    Playing host;
    host.processor.setDisplayTab (comp1::DisplayTab::spectrum);
    CHECK (host.detectionLevelShown() == plugkit::levelFloorDb);
    host.playFor (0.3, sine (std::pow (10.0, -12.0 / 20.0)));
    CHECK (host.keepPlayingUntil (sine (std::pow (10.0, -12.0 / 20.0)), [&] { return std::abs (host.detectionLevelShown() + 12.0) <= 0.5; }));
    checkFallsAt20DbPerSecond (host, [&] { return host.detectionLevelShown(); }, plugkit::levelFloorDb);
}

TEST_CASE ("With Detection Source External and no Sidechain, KEY shows no Detection Level")
{
    Playing host;
    host.edit (parameters::detectionSourceId, 1.0f);
    host.processor.setDisplayTab (comp1::DisplayTab::spectrum);
    host.playFor (0.3, sine (0.5));
    CHECK (host.detectionLevelShown() == plugkit::levelFloorDb);
    CHECK (host.display().keySelector().chip().getButtonText() == "No bus");
}
