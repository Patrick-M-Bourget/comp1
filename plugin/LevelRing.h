#pragma once

#include "LevelHistory.h"
#include "plugkit/ui/staple/controls/LevelRing.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace comp1
{

// Passive reduction meter in the Threshold wheel’s outer lane.
class LevelRing
{
public:
    // Which of LevelRecord's levels it shows, whether it fills down from the range's top (a Gain Reduction) or up from
    // its bottom (a level), and in what colour.
    struct Reading
    {
        double LevelRecord::* level;
        bool fromTop;
        juce::Colour colour;
    };
    static Reading gainReduction() { return { &LevelRecord::gainReductionDb, true, staple::tokens::colour::dynRange }; }

    LevelRing (staple::Knob& knob, const juce::RangedAudioParameter& scale, LevelHistory& history, Reading reading)
        : level (history,
                 reading.level,
                 staple::LevelRing::floorOf (scale, { reading.fromTop, reading.colour }),
                 staple::LevelRing::ceilingOf (scale, { reading.fromTop, reading.colour })),
          ring (knob, scale, [this] (double seconds) { return level.next (seconds); }, { reading.fromTop, reading.colour })
    {
    }

    // The level shown, in dB.
    double shownDb() const { return ring.shownDb(); }
    // Where the fill starts and ends along the knob's sweep, 0 to 1.
    double filledFrom() const { return ring.filledFrom(); }
    double filledTo() const { return ring.filledTo(); }
    // Its tooltip lines: empty, as it is display only.
    juce::String ringTitle() { return ring.ringTitle(); }
    juce::String ringValue() { return ring.ringValue(); }

    // The knob's ring handler.
    staple::Knob::RingHandler& handler() { return ring; }

private:
    ShownLevel level;
    staple::LevelRing ring;
};

} // namespace comp1
