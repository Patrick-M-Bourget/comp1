#include "ReadoutPopover.h"

namespace comp1
{

ReadoutPopover::ReadoutPopover (plugkit::ui::FooterReadout& readout, plugkit::ui::FooterPopoverFrame& p, juce::Component& home) : popover (p)
{
    p.attachTo (readout, home);
}

ReadoutPopover::~ReadoutPopover()
{
    popover.onClose = nullptr;
    popover.close();
}

} // namespace comp1
