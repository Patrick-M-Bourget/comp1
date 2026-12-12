#pragma once

// The Gate: a hard gate, as dyn-lab models it (tools/dyn-lab/USAGE.md, "Gate"), with its figures (python3
// tools/dyn-lab/dynlab.py gate), at its Gate Position: Pre, on the main input ahead of the Dry/Wet split, so it lowers
// the Dry and the Wet path alike; or Post, on the Wet path directly after the compressor, so the Dry path is never
// gated.
//
// It listens to the Detection Source after the Detection EQ, from a detection stage of its own, fed the audio it gates
// as the Internal signal (the main input at Pre, the compressed signal at Post) and the Sidechain, with the
// compressor's Detection Source and Detection EQ settings. So it never listens to its own output or any feedback
// path. One Gate gain goes on every main channel, from the louder channel's Detection Level, whatever Stereo Placement
// and Stereo Link are.
//
// The held level is the loudest Detection Level over the sample and the level hold before it. The Gate opens
// when the held level reaches Gate Threshold and closes once it is the hysteresis under it. Gate Hold keeps it open for
// Gate Hold after it would close, before Gate Release begins; a held level back above the closing level restarts the
// count. Open, it asks for no Gain Reduction; closed, exactly Gate Range. Gate Attack is how fast it opens and Gate
// Release how fast it closes, each one pole in dB. With External and no Sidechain connected it is open.
//
// plugkit's Gate (plugkit/Gate.h), the code comp1 lifted there, at its defaults: a hard gate with no knee, dyn-lab's
// level hold and hysteresis, and no Gate Lookahead. comp1 keeps Gate Position: the stage fades out, moves, and fades
// back in.

#include "LevelTaps.h"
#include "comp1/Engine.h"

#include <plugkit/Gate.h>

namespace comp1
{

class GateStage
{
public:
    // Allocates for up to numChannels channels of up to a run a piece, and a stereo Sidechain.
    void prepare (double sampleRate, int numChannels) { stage.prepare (sampleRate, numChannels); }

    // With snap, the settings take effect at once instead of gliding.
    void setSettings (const Settings& settings, bool snap)
    {
        const auto& gate = settings.gate;
        gateOn = gate.on;
        wantedPosition = settings.gatePosition;
        if (snap)
            position = wantedPosition;
        stage.setSettings ({ .on = aimedOn(),
                             .thresholdDb = gate.thresholdDb,
                             .rangeDb = gate.rangeDb,
                             .attackMs = gate.attackMs,
                             .releaseMs = gate.releaseMs,
                             .holdMs = gate.holdMs },
                           settings.detectionSource,
                           settings.detectionEq,
                           snap);
    }

    // At the start of each run: a stage faded out moves to its new position, and the settings move on by a run.
    void startRun()
    {
        if (position != wantedPosition && stage.isOff())
            position = wantedPosition;
        stage.setOn (aimedOn());
        stage.startRun();
    }

    // Gates main, a piece of at most a run, in place, when the stage is at, listening to it and the Sidechain's piece
    // (or none), which meets main as the input meets the Sidechain; and otherwise leaves it alone. It is fed every
    // piece in order at one position, on or off, so its Detection EQ stays on the run grid. It notes the gain it
    // applies at each sample, its on/off share included, in levels.
    void process (GatePosition at, AudioBlock main, const ConstAudioBlock* sidechain, RunLevels& levels)
    {
        if (at == position)
            stage.process (main, sidechain, [&levels] (double gain) { levels.noteGateGain (gain); });
    }

private:
    // On while on and where it is wanted; off, fading out, otherwise.
    bool aimedOn() const { return gateOn && position == wantedPosition; }

    plugkit::dynamics::GateStage stage;
    bool gateOn = false;
    GatePosition position = GatePosition::Pre, wantedPosition = GatePosition::Pre;
};

} // namespace comp1
