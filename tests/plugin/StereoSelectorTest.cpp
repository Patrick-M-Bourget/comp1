#include "EditorHost.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace parameters = comp1::parameters;

TEST_CASE ("Stereo Placement lives beside Character in both views and stays independent of Output")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    host.showView (compact);
    auto& display = host.expandedView().display();
    auto& chip = display.placementSelector().chip();
    REQUIRE (chip.isShowing());
    CHECK_FALSE (host.footer().isParentOf (&chip));
    CHECK (chip.getTitle() == "Stereo Placement");
    CHECK (host.inEditor (chip).getRight() <= host.inEditor (display.characterSelector().chip()).getX());
    CHECK (chip.getButtonText() == "Stereo");
    host.edit (parameters::panModeId, 1.0f);
    for (int mode : { 1, 2, 3, 0 })
    {
        host.edit (parameters::stereoPlacementId, static_cast<float> (mode));
        const auto name = juce::StringArray { "Stereo", "Mid", "Side", "Dual Mono" }[mode];
        CHECK (host.settleUntil ([&] { return chip.getButtonText() == name; }));
        CHECK (host.value (parameters::panModeId) == 1.0f);
    }
    chip.pick (3);
    CHECK (host.value (parameters::stereoPlacementId) == 3.0f);
    host.edit (parameters::panModeId, 0.0f);
    CHECK (host.value (parameters::stereoPlacementId) == 3.0f);
}

TEST_CASE ("Mono hides Stereo Placement and preserves the choice for stereo")
{
    host::EditorHost host;
    host.edit (parameters::stereoPlacementId, 2.0f);
    for (const auto& channels : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
    {
        host.editor.reset();
        harness::useLayout (host.processor, channels);
        host.reopen();
        auto& chip = host.expandedView().display().placementSelector().chip();
        CHECK (chip.isShowing() == (channels.size() == 2));
        CHECK (host.value (parameters::stereoPlacementId) == 2.0f);
        if (chip.isShowing()) CHECK (chip.getButtonText() == "Side");
    }
}
