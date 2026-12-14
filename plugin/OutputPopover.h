#pragma once

#include "FooterItem.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/OutputPopover.h"

namespace comp1
{

// The output popover the footer's Output readout opens: the suite's, plugkit's (eq1's, plugkit::ui::OutputPopover),
// with comp1's optional pieces (plugkit::ui::OutputExtras): Output Gain with Pan Mode, and Ceiling beside it with the
// Limiter's Gain Reduction in its ring; Output Pan, then Dry and Wet; then Phase Invert, Auto Gain (A) and the
// Limiter (L). Opened from the keys, focus moves to Output Gain.
using OutputPopover = plugkit::ui::OutputPopover;

// What comp1 chooses for it: eq1's IDs, Auto Gain's tooltip comp1's, the Ceiling's ring the Limiter's Gain Reduction
// from the editor's level history, as the Gain Reduction meters hang from their top.
plugkit::ui::OutputPopover::Options outputPopoverOptions (LevelHistory& history);

// The footer's Output readout and the output popover it opens: one footer item (FooterItem), in both views.
using OutputItem = FooterItem<OutputPopover>;

// The Output readout (plugkit::ui::OutputReadout, titled "Output", shrinking to "OUT"): Output Gain plus Auto Gain's
// estimate while Auto Gain is on (PluginProcessor::appliedAutoGainDb), signed to one decimal, "-inf" at Output Gain's
// silent bottom. While Dry is above Off (parallel compression) a "||" mark leads it, in its ink, and a screen reader is
// told so by its description. It is drawn in text4, not applied, while Global Bypass is on. While there is an Auto Gain
// amount to show (shownAutoGain), its description says so, "Includes Auto Gain: -4.2 dB", after the parallel mark's.
// The footer gives it room for what it reads now.
FooterReading outputReading (PluginProcessor& processor);

} // namespace comp1
