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
      keySource (parameters::parameterOf (p.parameterState(), parameters::detectionSourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p)),
      processingModeItem (processingModeReading (p), p)
{
    staple::setHelp (keySource, "Choose this track or a sidechain. No bus? Enable the sidechain in your DAW or the detector hears silence.", "Key");
    addLeft (keySource);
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
    PluginFooter::layoutItems (row);
}

} // namespace comp1
