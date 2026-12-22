#pragma once

#include "MainPanel.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"

namespace comp1
{

class CompactView final : public juce::Component
{
public:
    CompactView (PluginProcessor& processor, LevelHistory& history);
    staple::ControlStrip& controlSlab() { return slab; }
    MainPanel& panel() { return row; }
    void resized() override;

private:
    staple::ControlStrip slab;
    MainPanel row;
};

} // namespace comp1
