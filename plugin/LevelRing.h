#pragma once

#include "LevelHistory.h"
#include "plugkit/ui/staple/controls/LevelRing.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace comp1
{

// A level from the editor's level history in a knob's ring: the knob's lane, outside its face, filled on the knob's
// own parameter's scale, so the level reads against the value the knob shows. Each tick it shows the loudest read since
// the last, rising at once and falling at 20 dB/s (ShownLevel), and repaints only while it moves. It is display only:
// a press or drag on the lane does nothing, it is no stop for Tab, and its tooltip lines are empty. comp1 has two
// (plugkit's Staple design-system README.md, "Knobs"); the Expanded View's Threshold fader shows the Detection Level in
// its own track (CompressorPanel):
//
// - The Detection Level ring on the Compact View's Comp (HeroComp, detectionLevel): filled in anSc from the bottom of
//   Threshold's range up to the Detection Level (LevelRecord::detectionLevelDb), placed
//   on Comp's sweep so the fill reaches Comp's pointer as the Detection Level reaches the Threshold the compressor
//   plays (aroundThreshold).
// - The Ceiling ring (limiterGainReduction): filled in dynRange from the top of Ceiling's range, 0 dBFS, down by the
//   Limiter's Gain Reduction (LevelRecord::limiterGainReductionDb) on Ceiling's dB scale, as the Gain Reduction meters
//   hang from their top, no further than the range's bottom.
//
// Staple's LevelRing (plugkit/ui/staple/controls/LevelRing.h), the code comp1 lifted there, fed a reading of comp1's
// level history. A knob takes it as its ring by handler().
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
    static Reading detectionLevel() { return { &LevelRecord::detectionLevelDb, false, staple::tokens::colour::anSc }; }
    static Reading limiterGainReduction() { return { &LevelRecord::limiterGainReductionDb, true, staple::tokens::colour::dynRange }; }

    using Placement = staple::LevelRing::Placement;
    static Placement aroundThreshold (staple::Knob& knob, const juce::RangedAudioParameter& scale, std::function<double()> thresholdDb)
    {
        return staple::LevelRing::aroundThreshold (knob, scale, std::move (thresholdDb));
    }

    LevelRing (staple::Knob& knob, const juce::RangedAudioParameter& scale, LevelHistory& history, Reading reading, Placement placement = {})
        : level (history,
                 reading.level,
                 staple::LevelRing::floorOf (scale, { reading.fromTop, reading.colour }),
                 staple::LevelRing::ceilingOf (scale, { reading.fromTop, reading.colour })),
          ring (knob, scale, [this] (double seconds) { return level.next (seconds); }, { reading.fromTop, reading.colour }, std::move (placement))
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
