#include "OutputPopover.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "plugkit/ui/OutputReadout.h"

#include <cmath>
#include <limits>
#include <memory>

namespace comp1
{

plugkit::ui::OutputPopover::Options outputPopoverOptions (LevelHistory& history)
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: compensates the output level, estimated from the settings, so compression is heard without a loudness bias";
    auto& extras = options.extras;
    extras.ceiling = parameters::ceilingId;
    // Shown as the Gain Reduction meters show theirs: from 0 dB up to the Ceiling range's span.
    const double span = parameterRanges::ceiling.high - parameterRanges::ceiling.low;
    auto shown = std::make_shared<ShownLevel> (history, &LevelRecord::limiterGainReductionDb, 0.0, span);
    extras.limiterGainReduction = [shown] (double seconds) { return shown->next (seconds); };
    extras.dry = parameters::dryId;
    extras.wet = parameters::wetId;
    extras.dryTooltip = "Dry: the unprocessed signal's level, summed with Wet for parallel compression. Double-click for Off";
    extras.wetTooltip = "Wet: the compressed signal's level. Double-click for 0 dB";
    extras.limiter = parameters::limiterId;
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& processor, LevelHistory& history)
{
    plugkit::ui::PluginFooter::Config config;
    config.globalBypassId = parameters::globalBypassId;
    config.outputGainId = parameters::outputGainId;
    config.viewSwitch = true;
    config.popover = outputPopoverOptions (history);
    config.read = [&processor] {
        auto& state = processor.parameterState();
        const double gain = state.getRawParameterValue (parameters::outputGainId)->load (std::memory_order_relaxed);
        const double db = gain <= plugkit::ui::outputGainSilentDb ? -std::numeric_limits<double>::infinity()
                                                                  : gain + processor.appliedAutoGainDb();
        const bool parallel = ! std::isinf (state.getRawParameterValue (parameters::dryId)->load (std::memory_order_relaxed));
        const bool bypassed = parameters::isOn (*state.getRawParameterValue (parameters::globalBypassId));
        return plugkit::ui::PluginFooter::Reading { db, bypassed, parallel };
    };
    return config;
}

} // namespace comp1
