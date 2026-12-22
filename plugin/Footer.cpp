#include "Footer.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

AutoGainDot::AutoGainDot()
{
    setWantsKeyboardFocus (false);
    setAccessible (false);
}

void AutoGainDot::paint (juce::Graphics& g)
{
    g.setColour (staple::tokens::colour::text1);
    g.fillEllipse (getLocalBounds().toFloat().withSizeKeepingCentre (diameter, diameter));
}

Footer::Footer (PluginProcessor& p, LevelHistory& history)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p, history)), processor (p),
      processingModeItem (processingModeReading (p), p)
{
    addRight (processingModeItem, [this] { return processingModeItem.idealWidth(); });
    addChildComponent (dot);
    refresh();
}

Footer::~Footer() = default;

bool Footer::tickItems (const Reading&)
{
    const auto amount = shownAutoGain (processor);
    if (amount.has_value())
        if (const auto tooltip = "Auto Gain: " + *amount; tooltip != dot.getTooltip())
            dot.setTooltip (tooltip);
    if (const bool shown = amount.has_value(); shown != dot.isVisible())
        dot.setVisible (shown);
    return false;
}

void Footer::layoutItems (juce::Rectangle<int> row)
{
    namespace footer = staple::tokens::footer;
    dot.setBounds (outputReadout().getRight(), row.getY(), footer::gap, row.getHeight());
    row.removeFromRight (footer::gap);
    const int processingModeWidth = processingModeItem.idealWidth();
    processingModeItem.setBounds (row.removeFromRight (std::min (row.getWidth(), processingModeWidth)));

}

} // namespace comp1
