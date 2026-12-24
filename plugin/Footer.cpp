#include "Footer.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"

namespace comp1
{

Footer::Footer (PluginProcessor& p, LevelHistory& history)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p, history)), processor (p),
      keySource (parameters::parameterOf (p.parameterState(), parameters::detectionSourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p)),
      placement (parameters::parameterOf (p.parameterState(), parameters::stereoPlacementId), p.session().editHistory(), "Mode",
                 { .available = [&p] { return p.isStereoPlacementAvailable(); },
                   .text = [this, names = parameters::parameterOf (p.parameterState(), parameters::stereoPlacementId).getAllValueStrings()] (int i) {
                       return shortForms && i == static_cast<int> (StereoPlacement::DualMono) ? juce::String ("Dual") : names[i];
                   } }),
      character (parameters::parameterOf (p.parameterState(), parameters::characterId), p.session().editHistory(), "Style"),
      qualityPanel (p)
{
    staple::setHelp (keySource, "Choose this track or a sidechain. No bus? Enable the sidechain in your DAW or the detector hears silence.", "Key");
    addLeft (keySource);
    staple::setHelp (character, "Character in the host. " + parameters::helpOf (parameters::characterId), "Style");
    staple::setHelp (placement, "Stereo Placement in the host. Choose which channels to compress. Pan is in Out.", "Mode");
    addRight (character);
    addRight (placement);
    quality.setInlineLabel ("Quality");
    staple::setHelp (quality, "Choose Processing Mode, Lookahead and Oversampling. High Quality shows the active factor.", "Quality");
    qualityPanel.attachTo (quality, *this);
    addRight (quality, [this] { return quality.widestIdealWidth ({ "Zero Latency", "High Quality 8x" }); },
              [this] { return quality.widestIdealWidth ({ shortForms ? "Zero" : "Zero Lat.", juce::String::fromUTF8 ("HQ · 8×") }); });
    refresh();
}

Footer::~Footer()
{
    qualityPanel.onClose = nullptr;
    qualityPanel.close();
}

void Footer::layoutItems (juce::Rectangle<int> row)
{
    // Try the normal labels with PlugKit's spacing first. Reserve the shortest
    // names for widths where even the compact Quality text would crowd Key.
    shortForms = false;
    PluginFooter::layoutItems (row);
    const int gap = keySource.getX() - inputReadout().getRight();
    if (isNarrow() && keySource.getRight() + gap > character.getX())
    {
        shortForms = true;
        PluginFooter::layoutItems (row);
    }
    placement.chip().refresh();
    updateProcessingMode (processor, quality, shortForms);
}

bool Footer::tickItems (const Reading& reading)
{
    updateProcessingMode (processor, quality, shortForms);
    if (quality.isNotApplied() != reading.notApplied)
        quality.setNotApplied (reading.notApplied);
    const bool available = processor.isStereoPlacementAvailable();
    if (placement.isVisible() == available) return false;
    if (! available && placement.hasKeyboardFocus (true)) character.chip().grabKeyboardFocus();
    placement.setVisible (available);
    return true;
}

} // namespace comp1
