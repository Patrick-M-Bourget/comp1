#pragma once

#include "Controls.h"
#include "LevelHistory.h"
#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/TransferCurveGraph.h"
#include "plugkit/ui/ValueText.h"

#include <limits>

namespace comp1
{

// The Transfer Curve Graph, which the Transfer Curve inset (TransferCurveInset) draws: the Transfer Curve the Engine
// plays, as output level over input level, with the Detection Level as a dot moving along it.
//
// Both axes run from scaleDb (-60 dB, the bottom of Threshold's range) to 0 dB: input (the Detection Level) left to
// right, output bottom to top. The curve is output = input less the Transfer Curve's Gain Reduction there
// (clean::gainReduction, the Engine's own function), from the Threshold and Ratio the Engine plays (the Comp Curve's at
// Comp while Comp Follow is on, else the stored ones: PluginProcessor::playedCurve) and the
// stored Knee and Range. So it ignores Host Automation of the stored Threshold and Ratio while Comp Follow is on, as
// the knobs do. The dot sits on the curve at the Detection Level (LevelRecord::detectionLevelDb): each tick the
// loudest read since the last, rising at once and falling at 20 dB/s (LevelBallistics), as the Detection Level ring
// shows it; above 0 dB at the right edge, and not drawn at or under the bottom of the scale. It takes every record of
// the editor's level history for its whole life, shown or not.
//
// It follows the processor on the editor's tick, so a Style, an edit, Host Automation, undo, an A/B switch and a
// restored session all show, and repaints only when the curve's settings change, the dot moves or the Global Bypass
// fade moves.
//
// Under Global Bypass the curve and the dot, which show the compressor's work, dim to a share of their alphas
// (GlobalBypassFade), gliding on the tick, so they read as not applied; the grid and labels stay.
//
// Drawn with stock Staple tokens on plugkit-ui's grid layer, thinned to fit the inset: a line every 20 dB on both axes,
// the 0 dB ones the zero lines, with dB labels; the curve as Staple's main curve (its outer halo, its halo, then its
// line) and the dot filled in anSc. It paints no background and no fades, as it sits on the inset's slab (provisional).
// It is no stop for Tab and takes no mouse input: the inset, which hides it from the screen reader, is the control, and
// reads settingsText(). Named "Transfer Curve".
//
// plugkit's (plugkit/ui/TransferCurveGraph.h), the code comp1 lifted there, made with makeTransferCurveGraph(): the curve
// the compressor plays, the Detection Level from the editor's level history, and the settings read as comp1 speaks
// them.
using TransferCurveGraph = plugkit::ui::TransferCurveGraph;

inline TransferCurveGraph makeTransferCurveGraph (PluginProcessor& processor, LevelHistory& history)
{
    auto& parameters = processor.parameterState();
    return { [&processor] { return processor.playedCurve(); },
             history,
             &LevelRecord::detectionLevelDb,
             *parameters.getRawParameterValue (parameters::globalBypassId),
             [&parameters] (const clean::Curve& drawn) {
                 const auto spoken = [&] (const juce::String& id, double plain) {
                     return controls::spokenValue (*parameters.getParameter (id), plain);
                 };
                 return "Threshold " + spoken (parameters::thresholdId, drawn.thresholdDb) + ", Ratio "
                        + spoken (parameters::ratioId, drawn.inverseRatio <= 0.0 ? std::numeric_limits<double>::infinity() : 1.0 / drawn.inverseRatio)
                        + ", Knee " + plugkit::ui::valueText::signedDb (drawn.kneeDb, { .decimals = 1, .plus = false });
             } };
}

} // namespace comp1
