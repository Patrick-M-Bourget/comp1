#pragma once

#include "plugkit/ui/PluginFooter.h"
#include "LevelHistory.h"
#include "PluginProcessor.h"
#include "plugkit/ui/OutputPopover.h"

namespace comp1
{

using OutputPopover = plugkit::ui::OutputPopover;

plugkit::ui::OutputPopover::Options outputPopoverOptions (LevelHistory& history);

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& processor, LevelHistory& history);

} // namespace comp1
