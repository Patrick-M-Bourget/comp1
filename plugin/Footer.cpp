#include "Footer.h"

#include "Parameters.h"
#include "ShownAutoGain.h"
#include "comp1/Style.h"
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
    return { .offered =
                 [] {
                     std::vector<int> offered;
                     for (const auto style : PluginProcessor::offeredStyles())
                         offered.push_back (static_cast<int> (style));
                     return offered;
                 },
             .item = item,
             .choose = [&processor] (int choice) { processor.chooseStyle (static_cast<Style> (choice)); },
             .steps = false };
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
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      style (parameters::parameterOf (p.parameterState(), parameters::styleId),
             p.session().editHistory(),
             "Style",
             styleChip (p, parameters::parameterOf (p.parameterState(), parameters::styleId).getAllValueStrings())),
      saturationPosition (parameters::parameterOf (p.parameterState(), parameters::saturationPositionId), p.session().editHistory(), "Saturation"),
      gatePosition (parameters::parameterOf (p.parameterState(), parameters::gatePositionId), p.session().editHistory(), "Gate"),
      processingModeItem (processingModeReading (p), p), stereoItem (stereoReading (p), p), saturationItem (saturationReading (p), p),
      outputItem (outputReading (p), p, p.parameterState(), outputPopoverOptions (history)), uiScale (p.session())
{
    // "Bypassed" shows or hides beside the power button, so the selector moves.
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    // Left to right.
    int order = 0;
    for (juce::Component* child :
         std::initializer_list<juce::Component*> { &bypass, &style, &saturationPosition, &gatePosition, &advanced, &processingModeItem, &stereoItem, &saturationItem, &outputItem,
                                                   &uiScale })
    {
        addAndMakeVisible (*child);
        child->setExplicitFocusOrder (++order);
    }
    // Last, one of the two showing at a time, in the same place in Tab's order.
    ++order;
    for (auto* button : { &toCompact, &toExpanded })
    {
        button->setTitle (button->getName());
        button->setTooltip (button->getName());
        button->setExplicitFocusOrder (order);
        button->onClick = [this] {
            if (onSwitchView != nullptr)
                onSwitchView();
        };
        addChildComponent (*button);
    }
    showSwitchFor (p.view());

    addChildComponent (dot);
    outputItem.onTextChanged = [this] { resized(); };
    tick (0.0);
}

Footer::~Footer() = default;

void Footer::tick (double)
{
    const auto amount = shownAutoGain (processor);
    if (amount.has_value())
        if (const auto tooltip = "Auto Gain: " + *amount; tooltip != dot.getTooltip())
            dot.setTooltip (tooltip);
    if (const bool shown = amount.has_value(); shown != dot.isVisible())
        dot.setVisible (shown);
}

void Footer::showSwitchFor (View shown)
{
    // The Expanded View has Saturation's controls in its main panel (Drive and its switch) and its footer (Saturation
    // Position), so its readout is the Compact View's alone.
    // The Advanced toggle opens the Expanded View's advanced rows, so it is that view's alone, as are the Saturation and
    // Gate selectors: the Compact View's Saturation popover holds Saturation Position, and it has no Gate.
    if (const bool compact = shown == View::compact; saturationItem.isVisible() != compact || advanced.isVisible() == compact)
    {
        saturationItem.setVisible (compact);
        advanced.setVisible (! compact);
        saturationPosition.setVisible (! compact);
        gatePosition.setVisible (! compact);
        resized();
    }
    auto& showing = shown == View::compact ? toExpanded : toCompact;
    auto& hiding = &showing == &toCompact ? toExpanded : toCompact;
    if (showing.isVisible() && ! hiding.isVisible())
        return;
    const bool focused = hiding.hasKeyboardFocus (false);
    showing.setVisible (true);
    hiding.setVisible (false);
    if (focused)
        showing.grabKeyboardFocus();
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    // The pieces in a row centred down it, in from its sides, footer::gap apart: Global Bypass and the selector from the
    // left, the switch, the UI Scale menu and the readouts from the right.
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    const auto switchArea = row.removeFromRight (footer::itemHeight);
    toCompact.setBounds (switchArea);
    toExpanded.setBounds (switchArea);
    row.removeFromRight (footer::gap);
    uiScale.setBounds (row.removeFromRight (footer::itemHeight));
    // The gap left of the UI Scale menu holds the Auto Gain dot, so the readout doesn't move as it shows.
    dot.setBounds (row.removeFromRight (footer::gap));
    outputItem.setBounds (row.removeFromRight (std::max (footer::outputWidth, outputItem.idealWidth())));
    row.removeFromRight (footer::gap);
    style.setBounds (row.removeFromLeft (std::min (row.getWidth(), style.getIdealWidth())));
    row.removeFromLeft (footer::gap);
    for (auto* selector : { &saturationPosition, &gatePosition })
        if (selector->isVisible())
        {
            selector->setBounds (row.removeFromLeft (std::min (row.getWidth(), selector->getIdealWidth())));
            row.removeFromLeft (footer::gap);
        }
    // What the selector leaves holds, from the right, the Saturation readout, the Stereo readout, the Processing Mode
    // readout and, where it shows, Advanced, a gap apart: Saturation and Stereo at full length where they can, else
    // Stereo shrunk to its label, else both.
    const int advancedWidth = advanced.isVisible() ? advanced.getIdealWidth() + footer::gap : 0;
    const int processingModeWidth = processingModeItem.idealWidth();
    const int room = row.getWidth() - advancedWidth - processingModeWidth - footer::gap;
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
    if (advanced.isVisible())
    {
        row.removeFromRight (footer::gap);
        advanced.setBounds (row.removeFromRight (std::min (row.getWidth(), advanced.getIdealWidth()))
                                .withSizeKeepingCentre (advanced.getIdealWidth(), plugkit::ui::FooterAdvanced::height));
    }
}

} // namespace comp1
