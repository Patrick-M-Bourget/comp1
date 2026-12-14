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

FooterReading outputReading (PluginProcessor& processor)
{
    return { .readout = std::make_unique<plugkit::ui::OutputReadout>(),
             .show =
                 [&processor] (plugkit::ui::FooterReadout& readout) {
                     auto& state = processor.parameterState();
                     // Silence at Output Gain's bottom, whatever Auto Gain adds.
                     const double gainDb = state.getRawParameterValue (parameters::outputGainId)->load (std::memory_order_relaxed);
                     const double db = gainDb <= plugkit::ui::outputGainSilentDb ? -std::numeric_limits<double>::infinity()
                                                                                   : gainDb + processor.appliedAutoGainDb();
                     const bool parallel = ! std::isinf (state.getRawParameterValue (parameters::dryId)->load (std::memory_order_relaxed));
                     // Two bars, as Manrope, the readout's font, has no U+2225 (parallel to).
                     static const juce::String mark = "|| ";
                     if (const auto text = (parallel ? mark : juce::String()) + plugkit::ui::outputReadoutText (db, plugkit::ui::outputGainSilentDb);
                         text != readout.getButtonText())
                         readout.setButtonText (text);
                     juce::StringArray description;
                     if (parallel)
                         description.add ("Parallel compression on: Dry is mixed in");
                     if (const auto amount = shownAutoGain (processor))
                         description.add ("Includes Auto Gain: " + *amount);
                     if (const auto said = description.joinIntoString (". "); said != readout.getDescription())
                         readout.setDescription (said);
                     if (const bool bypassed = parameters::isOn (*state.getRawParameterValue (parameters::globalBypassId)); bypassed != readout.isNotApplied())
                         readout.setNotApplied (bypassed);
                 },
             .widestTexts = [] (const plugkit::ui::FooterReadout& readout) -> juce::StringArray { return { readout.getButtonText() }; } };
}

} // namespace comp1
