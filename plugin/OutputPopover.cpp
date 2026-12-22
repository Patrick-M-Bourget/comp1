#include "OutputPopover.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "plugkit/ui/OutputReadout.h"

#include <cmath>
#include <limits>
#include <memory>

namespace comp1
{

plugkit::ui::OutputPopover::Options outputPopoverOptions (LevelHistory&)
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: compensates the output level, estimated from the settings, so compression is heard without a loudness bias";
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& processor, LevelHistory& history)
{
    plugkit::ui::PluginFooter::Config config;
    config.outputGainId = parameters::outputGainId;
    config.viewSwitch = true;
    config.popover = outputPopoverOptions (history);
    config.read = [&processor] {
        auto& state = processor.parameterState();
        const double gain = state.getRawParameterValue (parameters::outputGainId)->load (std::memory_order_relaxed);
        const double db = gain <= plugkit::ui::outputGainSilentDb ? -std::numeric_limits<double>::infinity()
                                                                  : gain;
        const bool bypassed = parameters::isOn (*state.getRawParameterValue (parameters::globalBypassId));
        return plugkit::ui::PluginFooter::Reading { db, bypassed, false, processor.appliedAutoGainDb() };
    };
    return config;
}

} // namespace comp1
