#include "SessionHost.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Character only changes the compressor response, including under Auto")
{
    host::SessionHost host;
    auto& processor = *host.processor;
    auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&host::parameter (processor, "character"));
    REQUIRE (choice != nullptr);
    CHECK (choice->choices == juce::StringArray { "Clean", "VCA", "FET", "Opto" });
    CHECK (choice->getIndex() == 0);
    CHECK (choice->isAutomatable());
    host.edit ("threshold", -27.0f);
    host.edit ("ratio", 3.0f);
    host.edit ("attack", 20.0f);
    host.edit ("colour", 26.0f);
    host.edit ("mix", 65.0f);
    processor.setAutoThreshold (true);
    auto expected = processor.heldSettings();
    for (const auto character : { comp1::Character::VCA, comp1::Character::FET, comp1::Character::Opto, comp1::Character::Clean })
    {
        host.edit ("character", static_cast<float> (character));
        expected.character = character;
        CHECK (processor.heldSettings() == expected);
    }
    host.edit ("ratio", 2.0f);
    CHECK (processor.autoThresholdOn());
}

TEST_CASE ("The host only sees the simplified compressor parameters")
{
    host::SessionHost host;
    for (const auto* id : { "comp", "comp_follow", "style", "gate", "gate_position", "range", "saturation",
                            "saturation_position", "drive", "limiter", "ceiling", "dry", "wet" })
    {
        CAPTURE (id);
        CHECK (host.processor->parameterState().getParameter (id) == nullptr);
    }
}
