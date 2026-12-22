#include "CompactView.h"

namespace comp1
{

CompactView::CompactView (PluginProcessor& processor, LevelHistory& history)
    : row (processor, history, true)
{
    addAndMakeVisible (slab);
    addAndMakeVisible (row);
}

void CompactView::resized()
{
    slab.setBounds (getLocalBounds());
    auto area = getLocalBounds().withTrimmedBottom (staple::tokens::layout::gap);
    auto controls = area.removeFromBottom (row.idealHeight());
    row.setBounds (controls.withSizeKeepingCentre (std::min (row.idealWidth(), controls.getWidth()), controls.getHeight()));
    slab.setBulge (static_cast<float> (row.getX() + row.wheelCentreX()), staple::tokens::knob::refined::wheelCompact);
}

} // namespace comp1
