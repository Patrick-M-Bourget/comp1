// The detector spectrum follows the filtered key, independently of the gain computer.
#include "Playing.h"
#include "SpectrumDisplay.h"
#include <catch2/catch_test_macros.hpp>

namespace parameters = comp1::parameters;
using Tap = plugkit::ui::eq::Tap;

namespace
{
struct SpectrumHost : host::Playing
{
    SpectrumHost() : host::Playing (48000, juce::AudioChannelSet::stereo())
    {
        processor.setDisplayTab (comp1::DisplayTab::spectrum);
        REQUIRE (settleUntil ([this] { return graph().isShowing(); }));
    }
    plugkit::ui::eq::EqDisplay& graph() { return expandedView().display().spectrumDisplay().detectorDisplay(); }
    double keyDb() { return graph().spectrum (Tap::postEq).levelDb (1000.0, 0.0); }
};
}

TEST_CASE ("Detector shows the key before compression and responds to the key filters")
{
    SpectrumHost host;
    host.edit (parameters::thresholdId, -50.0f);
    host.edit (parameters::ratioId, 10.0f);
    const auto tone = host::sine (0.5);
    REQUIRE (host.keepPlayingUntil (tone, [&] { return host.keyDb() > -9; }));
    host.edit (parameters::detectionHighPassFrequencyId, 4000.0f);
    host.edit (parameters::detectionHighPassSlopeId, 48.0f);
    host.edit (parameters::detectionHighPassOnId, 1.0f);
    REQUIRE (host.keepPlayingUntil (tone, [&] { return host.keyDb() < -30; }));
    host.edit (parameters::detectionHighPassOnId, 0.0f);
    CHECK (host.keepPlayingUntil (tone, [&] { return host.keyDb() > -9; }));
}

TEST_CASE ("Detector follows the external bus even when the main input is silent")
{
    SpectrumHost host;
    host.edit (parameters::detectionSourceId, 1.0f);
    REQUIRE (host.settleUntil ([&] {
        host.play (4, 480, host::silence(), host::sine (0.5));
        return host.keyDb() > -10;
    }));
    host.edit (parameters::detectionSourceId, 0.0f);
    CHECK (host.keepPlayingUntil (host::silence(), [&] { return host.keyDb() < -30; }));
}
