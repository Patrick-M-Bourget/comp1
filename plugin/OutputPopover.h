#pragma once

#include "plugkit/ui/PluginFooter.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/OutputPopover.h"

namespace comp1
{

// The output popover the footer's Output readout opens: the suite's, plugkit's (eq1's, plugkit::ui::OutputPopover),
// with comp1's optional pieces (plugkit::ui::OutputExtras): Output Gain with a Pan ring and the Pan Mode chip,
// Ceiling with the Limiter's Gain Reduction ring, then Dry and Wet followed by Phase Invert, Auto Gain (A) and
// Limiter (L). Opened from the keys, focus moves to Output Gain.
using OutputPopover = plugkit::ui::OutputPopover;

// What comp1 chooses for it: eq1's IDs, Auto Gain's tooltip comp1's, the Ceiling's ring the Limiter's Gain Reduction
// from the editor's level history, as the Gain Reduction meters hang from their top.
plugkit::ui::OutputPopover::Options outputPopoverOptions (LevelHistory& history);

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& processor, LevelHistory& history);

} // namespace comp1
