#pragma once

// The editor's one reader of the level history (PluginProcessor::readLevels), and a level as a meter shows it:
// plugkit's (plugkit/ui/LevelHistory.h), the code comp1 lifted there, over comp1's LevelRecord.

#include "PluginProcessor.h"
#include "plugkit/ui/LevelHistory.h"

namespace comp1
{

using LevelHistory = plugkit::ui::LevelHistory<LevelRecord>;
using ShownLevel = plugkit::ui::ShownLevel<LevelRecord>;

} // namespace comp1
