#pragma once

// Global Bypass as a display shows it: plugkit's (plugkit/ui/GlobalBypassFade.h), the code comp1 lifted there, made
// from comp1's Global Bypass parameter.

#include "Parameters.h"
#include "plugkit/ui/GlobalBypassFade.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace comp1
{

class GlobalBypassFade : public plugkit::ui::GlobalBypassFade
{
public:
    explicit GlobalBypassFade (juce::AudioProcessorValueTreeState& parameters)
        : plugkit::ui::GlobalBypassFade (*parameters.getRawParameterValue (parameters::globalBypassId))
    {
    }
};

} // namespace comp1
