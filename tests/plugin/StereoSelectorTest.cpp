#include "EditorHost.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace parameters = comp1::parameters;

TEST_CASE ("Stereo Placement lives beside Character in both views and stays independent of Output")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    host.showView (compact);
    auto& footer = host.footer();
    auto& chip = footer.placementSelector().chip();
    REQUIRE (chip.isShowing());
    CHECK (footer.isParentOf (&chip));
    CHECK (chip.getTitle() == "Stereo Placement");
    CHECK (host.inEditor (footer.characterSelector().chip()).getRight() <= host.inEditor (chip).getX());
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
        auto& chip = host.footer().placementSelector().chip();
        CHECK (chip.isShowing() == (channels.size() == 2));
        CHECK (host.value (parameters::stereoPlacementId) == 2.0f);
        if (chip.isShowing()) CHECK (chip.getButtonText() == "Side");
    }
}

TEST_CASE ("A delayed Stereo Placement pick cannot overwrite the saved placement on mono")
{
    host::EditorHost host;
    host.showView (GENERATE (false, true));
    auto& chip = host.footer().placementSelector().chip();
    host.edit (parameters::stereoPlacementId, 2.0f);
    REQUIRE (host.settleUntil ([&] { return chip.isShowing() && chip.getButtonText() == "Side"; }));
    auto pending = harness::actionOf (chip.menu(), "Mid");
    REQUIRE (pending != nullptr);
    const auto steps = host.processor.session().editHistory().undoSteps();
    harness::useLayout (host.processor, juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
    pending();
    CHECK (host.value (parameters::stereoPlacementId) == 2.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    REQUIRE (host.settleUntil ([&] { return ! chip.isShowing(); }));
    harness::useLayout (host.processor, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    REQUIRE (host.settleUntil ([&] { return chip.isShowing() && chip.isEnabled(); }));
    CHECK (chip.getButtonText() == "Side");
    chip.pick (1);
    CHECK (host.value (parameters::stereoPlacementId) == 1.0f);
}
