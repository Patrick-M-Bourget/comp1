#include "plugkit/ui/staple/LookAndFeel.h"
#include "Section.h"

#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace
{
namespace colour = staple::tokens::colour;
} // namespace

Section::Section (const juce::String& title)
{
    setName (title);
}

void Section::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    if (captioned)
    {
        g.setFont (staple::captionFont());
        g.setColour (staple::LookAndFeel::accent (*this, colour::curveMain));
        g.drawText (getName().toUpperCase(), bounds.withHeight (titleHeight), juce::Justification::centredLeft, true);
        return;
    }
    g.setFont (staple::sectionTitleFont());
    g.setColour (colour::text2);
    g.drawText (getName().toUpperCase(), bounds.withHeight (titleHeight), juce::Justification::centredLeft, true);
    // Halfway down the gap under the title.
    g.setColour (colour::line1);
    g.fillRect (bounds.withY (titleHeight + dividerGap / 2).withHeight (1));
}

juce::Rectangle<int> Section::controlArea() const { return getLocalBounds().withTrimmedTop (titleHeight + dividerGap); }

int tallestOf (std::span<Section* const> row)
{
    int height = 0;
    for (const auto* section : row)
        height = std::max (height, section->idealHeight());
    return height;
}

int Section::titleWidth() const
{
    return staple::textWidth (captioned ? staple::captionFont() : staple::sectionTitleFont(), getName().toUpperCase());
}

} // namespace comp1
