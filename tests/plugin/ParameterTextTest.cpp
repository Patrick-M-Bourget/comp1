// Every host parameter's text reads back as itself, through plugkit's Parameter Table check (plugkit#92): what a host
// shows, typed back in, sets the same value.

#include "PluginProcessor.h"
#include "plugkit/ui/ParameterTable.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Every host parameter's text, typed back in, gives the same text")
{
    juce::ScopedJuceInitialiser_GUI gui;
    comp1::PluginProcessor processor;
    const auto failures = plugkit::ui::parameterTable::textRoundTripFailures (processor.getParameters(), 128);
    INFO (failures.joinIntoString ("\n"));
    CHECK (failures.isEmpty());
}
