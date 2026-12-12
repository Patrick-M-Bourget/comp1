#pragma once

#include "LevelHistory.h"
#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/LevelGraph.h"

namespace comp1
{

// The Level and Gain Reduction Graph, the Expanded View's Level tab: the Input Level, the Output Level and the
// compressor's Gain Reduction over the last spanSeconds, the newest audio at the right edge, older audio moving left.
// It takes every record of the editor's level history (LevelHistory) for its whole life, shown or not, so the Level
// tab shows the recent past when it is chosen again; it moves on audio time, as records arrive, and holds still (and
// repaints nothing) when they stop. Its span is spanSeconds at any width, a record being plugkit::runSamples at the
// processor's sample rate (or the assumed one); each pixel column shows the loudest Input and Output Level and the most
// Gain Reduction of the records it covers, so a one-run transient is never lost between columns.
//
// One dB scale: 0 dB at the top to scaleDb down at the bottom. The levels are dBFS, anything under the scale (the
// floor too) at the bottom; Gain Reduction hangs from the top, r dB of it reaching r dB down. Drawn with stock Staple
// tokens on plugkit-ui's grid layer: a line every second from the right edge and every 10 dB, the 0 dB one the zero
// line, with dB labels at the right; the Input Level as an an-fill area under an an-line trace, the Output Level as a
// curve-main line, and the Gain Reduction as a dyn-range line filled up to the top in the Gain Reduction meter's
// gradient; the edges dissolve into the window's background over the design system's display fades.
//
// Under Global Bypass the levels are the signal as it passes, so they stay; the Gain Reduction, which the compressor
// would apply but doesn't, dims, its line and fill at a share of their alphas (GlobalBypassFade), gliding on the
// editor's tick, the only repaint it asks for with no records arriving.
//
// A screen reader finds it as a read-only image titled "Level and Gain Reduction Graph", read with the latest record's
// levels ("Input Level −12.0 dBFS, Output Level −12.0 dBFS, Gain Reduction 0.0 dB"); it is no stop for Tab and takes no
// mouse input. Named "Level", as its tab, which a test finds it by.
//
// plugkit's (plugkit/ui/LevelGraph.h), the code comp1 lifted there, made with makeLevelGraph() from the editor's level
// history.
using LevelGraph = plugkit::ui::LevelGraph;

inline LevelGraph makeLevelGraph (LevelHistory& history, PluginProcessor& processor)
{
    return { history,
             &LevelRecord::inputDb,
             &LevelRecord::outputDb,
             &LevelRecord::gainReductionDb,
             processor,
             *processor.parameterState().getRawParameterValue (parameters::globalBypassId) };
}

} // namespace comp1
