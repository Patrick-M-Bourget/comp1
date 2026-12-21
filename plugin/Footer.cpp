#include "Footer.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "comp1/Style.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace
{
// The Style selector's box: the offered Styles' choices, its menu items and its pick (Footer). Its text is the choice's
// name, as every footer selector's is.
staple::ChoiceChip::Config styleChip (PluginProcessor& processor, const juce::StringArray& names)
{
    // The Characters are Style's first four, in its order (comp1/Settings.h), so each is named as its Style is.
    const auto item = [names] (int choice) {
        const int character = static_cast<int> (characterOf (static_cast<Style> (choice)));
        return character == choice ? names[choice] : names[choice] + " (" + names[character] + ")";
    };
    return plugkit::ui::FooterSelector::presetChoice ({ .offered =
                 [] {
                     std::vector<int> offered;
                     for (const auto style : PluginProcessor::offeredStyles())
                         offered.push_back (static_cast<int> (style));
                     return offered;
                 },
             .item = item,
             .choose = [&processor] (int choice) { processor.chooseStyle (static_cast<Style> (choice)); } });
}
} // namespace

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
      style (parameters::parameterOf (p.parameterState(), parameters::styleId),
             p.session().editHistory(),
             "Style",
             styleChip (p, parameters::parameterOf (p.parameterState(), parameters::styleId).getAllValueStrings())),
      control ("Comp", { "Threshold", "Follow", "Auto" },
               [&p] { return parameters::isOn (*p.parameterState().getRawParameterValue (parameters::compFollowId)) ? 1 : p.autoThresholdOn() ? 2 : 0; },
               [&p, &history] (int choice) {
                   if (history.learning()) history.toggleLearn();
                   if (choice == 1) p.followComp();
                   else if (choice == 2) p.setAutoThreshold (true);
                   else p.stopFollowingComp();
               }, nullptr, "Comp Control"),
      keySource (parameters::parameterOf (p.parameterState(), parameters::detectionSourceId), p.session().editHistory(), "Key"),
      saturationPosition (parameters::parameterOf (p.parameterState(), parameters::saturationPositionId), p.session().editHistory(), "Saturation"),
      processingModeItem (processingModeReading (p), p), stereoItem (stereoReading (p), p), saturationItem (saturationReading (p), p)
{
    addLeft (style);
    addLeft (control);
    staple::setHelp (control, "Threshold adjusts dB directly. Follow links threshold and ratio. Auto tracks the key.", "Comp Control");
    addLeft (keySource);
    addLeft (saturationPosition);
    addRight (processingModeItem, [this] { return processingModeItem.idealWidth(); });
    addRight (stereoItem, [this] { return stereoItem.idealWidth(); });
    addRight (saturationItem, [this] { return saturationItem.idealWidth(); });
    staple::setHelp (style, parameters::helpOf (parameters::styleId), "Style");
    staple::setHelp (saturationPosition, parameters::helpOf (parameters::saturationPositionId), "Saturation Position");
    staple::setHelp (keySource, parameters::helpOf (parameters::detectionSourceId), "Key");
    showPartsFor (p.view());

    addChildComponent (dot);
    refresh();
}

Footer::~Footer() = default;

bool Footer::tickItems (const Reading& reading)
{
    const auto amount = shownAutoGain (processor);
    if (amount.has_value())
        if (const auto tooltip = "Auto Gain: " + *amount; tooltip != dot.getTooltip())
            dot.setTooltip (tooltip);
    if (const bool shown = amount.has_value(); shown != dot.isVisible())
        dot.setVisible (shown);
    juce::StringArray description;
    if (reading.parallel)
        description.add ("Parallel compression on: Dry is mixed in");
    if (amount)
        description.add ("Includes Auto Gain: " + *amount);
    if (const auto text = description.joinIntoString (". "); text != outputReadout().getDescription())
        outputReadout().setDescription (text);
    return false;
}

void Footer::showPartsFor (View shown)
{
    // The Expanded View has Saturation's controls in its main panel (Drive and its switch) and its footer (Saturation
    // Position), so its readout is the Compact View's alone.
    if (const bool compact = shown == View::compact; saturationItem.isVisible() != compact || keySource.isVisible() == compact)
    {
        saturationItem.setVisible (compact);
        saturationPosition.setVisible (! compact);
        keySource.setVisible (! compact);
        resized();
    }
}

void Footer::layoutItems (juce::Rectangle<int> row)
{
    namespace footer = staple::tokens::footer;
    dot.setBounds (outputReadout().getRight(), row.getY(), footer::gap, row.getHeight());
    row.removeFromRight (footer::gap);
    style.setBounds (row.removeFromLeft (std::min (row.getWidth(), style.getIdealWidth())));
    row.removeFromLeft (footer::gap);
    for (auto* selector : { &control, &keySource, &saturationPosition })
        if (selector->isVisible())
        {
            selector->setBounds (row.removeFromLeft (std::min (row.getWidth(), selector->getIdealWidth())));
            row.removeFromLeft (footer::gap);
        }
    // What the selector leaves holds, from the right, the Saturation readout, the Stereo readout, the Processing Mode
    // readout, a gap apart: Saturation and Stereo at full length where they can, else
    // Stereo shrunk to its label, else both.
    const int processingModeWidth = processingModeItem.idealWidth();
    const int room = row.getWidth() - processingModeWidth - footer::gap;
    const int fullStereo = stereoItem.idealWidth(), fullSaturation = saturationItem.isVisible() ? saturationItem.idealWidth() : -footer::gap;
    const int stereoWidth = room >= fullStereo + footer::gap + fullSaturation ? fullStereo : stereoItem.shrunkWidth();
    if (saturationItem.isVisible())
    {
        const int saturationWidth = room >= stereoWidth + footer::gap + fullSaturation ? fullSaturation : saturationItem.shrunkWidth();
        saturationItem.setBounds (row.removeFromRight (saturationWidth));
        row.removeFromRight (footer::gap);
    }
    stereoItem.setBounds (row.removeFromRight (stereoWidth));
    row.removeFromRight (footer::gap);
    processingModeItem.setBounds (row.removeFromRight (std::min (row.getWidth(), processingModeWidth)));

}

} // namespace comp1
