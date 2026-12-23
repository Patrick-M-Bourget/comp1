#include "Footer.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Icons.h"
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
      placement (parameters::parameterOf (p.parameterState(), parameters::stereoPlacementId), p.session().editHistory(), "",
                 { .available = [&p] { return p.isStereoPlacementAvailable(); } }),
      character (parameters::parameterOf (p.parameterState(), parameters::characterId), p.session().editHistory(), ""),
      processingModeItem (processingModeReading (p), p)
{
    staple::setHelp (keySource, "Choose this track or a sidechain. No bus? Enable the sidechain in your DAW or the detector hears silence.", "Key");
    addLeft (keySource);
    addRight (processingModeItem, [this] { return processingModeItem.idealWidth(); },
              [this] { return processingModeItem.readout().widestIdealWidth ({ "Zero Lat.", "HQ 16x" }); });
    staple::setHelp (character, parameters::helpOf (parameters::characterId), "Character");
    placement.reserveIcon (18.0f);
    staple::setHelp (placement, parameters::helpOf (parameters::stereoPlacementId), "Stereo Placement");
    addRight (character);
    addRight (placement);
    addChildComponent (dot);
    refresh();
}

Footer::~Footer() = default;

void Footer::paintOverChildren (juce::Graphics& g)
{
    if (! placement.isVisible()) return;
    using staple::Icon;
    auto& chip = placement.chip();
    const auto box = getLocalArea (&chip, chip.getLocalBounds()).toFloat();
    const auto glyph = box.withSizeKeepingCentre (18.0f, 18.0f).withX (box.getX() + 5.0f);
    const auto ink = staple::tokens::colour::text1;
    const auto mode = static_cast<StereoPlacement> (staple::choiceOf (parameters::parameterOf (processor.parameterState(), parameters::stereoPlacementId)));
    if (mode == StereoPlacement::DualMono)
    {
        staple::drawIcon (g, Icon::placementLeft, glyph.translated (-3.0f, 0.0f), ink);
        staple::drawIcon (g, Icon::placementRight, glyph.translated (3.0f, 0.0f), ink);
        return;
    }
    staple::drawIcon (g, Icon::placementStereo, glyph, ink.withMultipliedAlpha (mode == StereoPlacement::Stereo ? 1.0f : 0.3f));
    if (mode != StereoPlacement::Stereo)
        staple::drawIcon (g, mode == StereoPlacement::Mid ? Icon::placementMid : Icon::placementSide, glyph, ink);
}

bool Footer::tickItems (const Reading&)
{
    const auto amount = shownAutoGain (processor);
    if (amount.has_value())
        if (const auto tooltip = "Auto Gain: " + *amount; tooltip != dot.getTooltip())
            dot.setTooltip (tooltip);
    if (const bool shown = amount.has_value(); shown != dot.isVisible())
        dot.setVisible (shown);
    const bool available = processor.isStereoPlacementAvailable();
    if (placement.isVisible() == available) return false;
    if (! available && placement.hasKeyboardFocus (true)) character.chip().grabKeyboardFocus();
    placement.setVisible (available);
    return true;
}

void Footer::layoutItems (juce::Rectangle<int> row)
{
    const int start = outputReadout().getRight();
    dot.setBounds (start, row.getY(), views().getX() - start, row.getHeight());
    PluginFooter::layoutItems (row);
}

} // namespace comp1
