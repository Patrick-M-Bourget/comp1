#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "comp1", parameters::globalBypassId }), history (*this, p), displaySlot (p, history),
      outputMeter (p), compressor (p), shape (p, history), character (p), gate (p), compressorDetail (p), saturationDetail (p),
      gateDetail (p), detection (p), footer (p, history), compactBody (p, history)
{
    editorTick().add (history);
    sections.setName ("Sections");
    detection.useReadouts();
    // Behind the sections, painting only.
    sections.addAndMakeVisible (slab);
    // Tab's order within: the front row, the Show advanced pill, then the advanced rows.
    int sectionOrder = 0;
    for (Section* section : std::initializer_list<Section*> { &compressor, &shape, &character, &gate })
    {
        sections.addAndMakeVisible (*section);
        section->setExplicitFocusOrder (++sectionOrder);
    }
    showAdvanced.setTitle ("Show advanced");
    showAdvanced.setTooltip ("Show advanced: Knee, Hold, Range, the rest of the Gate, Saturation Position and Detection");
    showAdvanced.setClickingTogglesState (false);
    showAdvanced.onClick = [this, &p] {
        p.setAdvancedOpen (! p.advancedOpen());
        followAdvanced();
    };
    showAdvanced.setExplicitFocusOrder (++sectionOrder);
    sections.addAndMakeVisible (showAdvanced);
    for (Section* section : std::initializer_list<Section*> { &compressorDetail, &saturationDetail, &gateDetail, &detection })
    {
        sections.addChildComponent (*section);
        section->setExplicitFocusOrder (++sectionOrder);
    }
    content().addAndMakeVisible (gainReduction);
    for (auto& [meter, label] : labelledMeters())
        content().addAndMakeVisible (*label);
    // Tab's order, after the header: the display's tabs, the Output Meter, then the sections in signal order. The Gain
    // Reduction meters are read, not operated: they are no stops.
    int order = firstFocusOrder;
    for (juce::Component* child : std::initializer_list<juce::Component*> { &displaySlot, &outputMeter, &sections })
    {
        content().addAndMakeVisible (*child);
        child->setExplicitFocusOrder (order++);
    }
    // The Detection section's slide gives the display what it takes, or takes it back, the window keeping its size.
    detection.onHeightChange = [this] {
        if (! bodyArea.isEmpty())
            layOutBody (bodyArea);
        applyViewWindow();
    };
    footer.uiScaleMenu().onPicked = [this] (int) {
        applyUiScale();
        applyViewWindow();
    };
    content().addChildComponent (compactBody);
    compactBody.setExplicitFocusOrder (order);
    footer.onSwitchView = [this, &p] {
        p.setView (shown == View::expanded ? View::compact : View::expanded);
        followView();
    };
    // Along the bottom, last in Tab's order.
    open (footer);
    followView();
    followAdvanced();
}

void PluginEditor::followAdvanced()
{
    const bool open = static_cast<PluginProcessor&> (processor).advancedOpen();
    if (open == advancedShown && showAdvanced.getToggleState() == open)
        return;
    advancedShown = open;
    showAdvanced.setToggleState (open, juce::dontSendNotification);
    // Its words say what a click does, as delay1's and reverb1's do; its title stays Show advanced for screen readers.
    showAdvanced.setButtonText (open ? "Hide advanced" : "Show advanced");
    for (Section* section : std::initializer_list<Section*> { &compressorDetail, &saturationDetail, &gateDetail, &detection })
        section->setVisible (open);
    if (! open)
        detection.letGoOfDetectionAudition();
    if (! bodyArea.isEmpty())
        layOutBody (bodyArea);
    applyViewWindow();
}

void PluginEditor::followView()
{
    const auto view = static_cast<PluginProcessor&> (processor).view();
    if (view != shown || compactBody.isVisible() != (view == View::compact))
        show (view);
    applyViewWindow();
}

void PluginEditor::show (View view)
{
    shown = view;
    const bool expanded = view == View::expanded;
    for (juce::Component* part :
         std::initializer_list<juce::Component*> { &displaySlot, &gainReduction, &outputMeter, &sections })
        part->setVisible (expanded);
    for (auto& [meter, label] : labelledMeters())
        label->setVisible (expanded);
    compactBody.setVisible (! expanded);
    footer.showSwitchFor (view);
    if (! expanded)
        detection.letGoOfDetectionAudition();
}

void PluginEditor::applyViewWindow()
{
    const auto& [defaultSize, windowMinimum, maximum] = PluginProcessor::windowOf (shown);
    // With the advanced rows showing, tall enough for the display to keep its minimum.
    const juce::Point<int> minimum { windowMinimum.x, windowMinimum.y + (shown == View::expanded ? extraMinimumHeight() : 0) };
    auto& session = static_cast<PluginProcessor&> (processor).session();
    const float scale = static_cast<float> (session.uiScalePercent()) / 100.0f;
    const auto scaled = [scale] (int logical) { return juce::roundToInt (static_cast<float> (logical) * scale); };
    if (const auto* limits = getConstrainer();
        limits != nullptr && limits->getMinimumWidth() == scaled (minimum.x) && limits->getMinimumHeight() == scaled (minimum.y)
        && limits->getMaximumWidth() == scaled (maximum.x) && limits->getMaximumHeight() == scaled (maximum.y))
        return;
    // Taken before the new limits can resize the window on the way to its size.
    const auto stored = session.editorSize();
    const juce::Point<int> size { juce::jlimit (minimum.x, maximum.x, stored.x), juce::jlimit (minimum.y, maximum.y, stored.y) };
    setResizeLimits (scaled (minimum.x), scaled (minimum.y), scaled (maximum.x), scaled (maximum.y));
    // The resize writes the Session's size (EditorShell::resized), over whatever the new limits wrote on the way.
    setSize (scaled (size.x), scaled (size.y));
}

PluginEditor::~PluginEditor() = default;

std::array<std::pair<juce::Component*, MeterLabel*>, 2> PluginEditor::labelledMeters()
{
    return { { { &gainReduction, &compLabel }, { &outputMeter, &outputLabel } } };
}

std::vector<PluginEditor::GridRow> PluginEditor::sectionGrid()
{
    // The front row, a column each; while Show advanced is open, the details side by side and Detection under them,
    // each spanning all four.
    std::vector<GridRow> grid { { { 0, 0, { &compressor } }, { 1, 1, { &shape } }, { 2, 2, { &character } }, { 3, 3, { &gate } } } };
    if (advancedShown)
    {
        grid.push_back ({ { 0, gridColumns - 1, { &compressorDetail, &saturationDetail, &gateDetail } } });
        grid.push_back ({ { 0, gridColumns - 1, { &detection } } });
    }
    return grid;
}

std::vector<Section*> PluginEditor::sectionsOf (const GridRow& row)
{
    std::vector<Section*> sectionsInRow;
    for (const auto& cell : row)
        sectionsInRow.insert (sectionsInRow.end(), cell.sections.begin(), cell.sections.end());
    return sectionsInRow;
}

int PluginEditor::sectionRowsHeight()
{
    // The slab's padding round the rows; the advanced rows over the front row, a gap apart, and the hairline's gap
    // between them and the front row.
    const auto grid = sectionGrid();
    int height = staple::ControlSlab::paddingTop + staple::ControlSlab::paddingBottom;
    for (size_t row = 0; row < grid.size(); ++row)
        height += tallestOf (sectionsOf (grid[row])) + (row == 0 ? 0 : row == 1 ? advancedGap : sectionGap);
    return height;
}

void PluginEditor::spreadRow (const std::vector<Section*>& row, juce::Rectangle<int> area, std::vector<juce::Rectangle<int>>& dividers)
{
    // Each section its own width and a share of what's spare in proportion to it, a group gap apart with a hairline in
    // the middle of each gap, as delay1's and reverb1's groups sit on their slab.
    int natural = 0;
    for (const auto* section : row)
        natural += section->idealWidth();
    const int count = static_cast<int> (row.size());
    const int spare = std::max (0, area.getWidth() - (count - 1) * groupGap - natural);
    const int height = tallestOf (row);
    int x = area.getX(), given = 0, sum = 0;
    for (int i = 0; i < count; ++i)
    {
        auto* section = row[static_cast<size_t> (i)];
        sum += section->idealWidth();
        const int share = natural > 0 ? static_cast<int> ((static_cast<long long> (spare) * sum) / natural) - given : 0;
        given += share;
        const int width = section->idealWidth() + share;
        section->setBounds (x, area.getY(), width, section->idealHeight());
        x += width;
        if (i < count - 1)
        {
            dividers.push_back ({ x + groupGap / 2, area.getY() + 4, 1, height - 8 });
            x += groupGap;
        }
    }
}

int PluginEditor::extraMinimumHeight()
{
    if (! advancedShown || bodyArea.isEmpty())
        return 0;
    const int displayAtMinimum = PluginProcessor::expandedWindow.minimum.y - chromeHeight - layout::gap - sectionRowsHeight();
    // Rounded up to whole 4 px, so the window's height is whole at every UI Scale (75 %, 125 %, 150 %).
    const int extra = std::max (0, minimumDisplayHeight - displayAtMinimum);
    return (extra + 3) / 4 * 4;
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyArea = area;
    chromeHeight = std::max (0, content().getHeight() - area.getHeight());
    compactBody.setBounds (area);
    sections.setBounds (area.removeFromBottom (sectionRowsHeight()));
    area.removeFromBottom (layout::gap);
    const auto meters = labelledMeters();
    const int count = static_cast<int> (meters.size());
    auto meterArea = area.removeFromRight (count * layout::meterWidth + (count - 1) * layout::gap);
    area.removeFromRight (layout::gap);
    // Each meter's label on the line under it: the meters give up only that line.
    auto labelLine = meterArea.removeFromBottom (MeterLabel::lineHeight);
    for (auto& [meter, label] : meters)
    {
        meter->setBounds (meterArea.removeFromLeft (layout::meterWidth));
        label->setBounds (labelLine.removeFromLeft (layout::meterWidth));
        meterArea.removeFromLeft (layout::gap);
        labelLine.removeFromLeft (layout::gap);
    }
    displaySlot.setBounds (area);

    // The sections on one slab across the body's width: the advanced rows on top while they show, a hairline, then
    // the front row with the Show advanced pill in a column of its own at its right end, at the foot of the row, as
    // delay1 and reverb1 lay out theirs.
    slab.setBounds (sections.getLocalBounds());
    auto rows = sections.getLocalBounds()
                    .withTrimmedTop (staple::ControlSlab::paddingTop)
                    .withTrimmedBottom (staple::ControlSlab::paddingBottom)
                    .reduced (staple::ControlSlab::paddingSide, 0);
    std::vector<juce::Rectangle<int>> dividers;
    const auto grid = sectionGrid();
    for (size_t row = 1; row < grid.size(); ++row)
    {
        const auto inRow = sectionsOf (grid[row]);
        spreadRow (inRow, rows.removeFromTop (tallestOf (inRow)), dividers);
        rows.removeFromTop (row + 1 < grid.size() ? sectionGap : advancedGap);
        if (row + 1 == grid.size())
            dividers.push_back ({ rows.getX(), rows.getY() - advancedGap / 2, rows.getWidth(), 1 });
    }
    const auto front = sectionsOf (grid.front());
    auto frontRow = rows.withHeight (tallestOf (front));
    const auto side = frontRow.removeFromRight (std::max (sideColumn, showAdvanced.idealWidth()));
    frontRow.removeFromRight (groupGap);
    dividers.push_back ({ frontRow.getRight() + groupGap / 2, frontRow.getY() + 4, 1, frontRow.getHeight() - 8 });
    spreadRow (front, frontRow, dividers);
    showAdvanced.setBounds (side.withTop (side.getBottom() - staple::PillButton::height - 6).withHeight (staple::PillButton::height));
    slab.setDividers (std::move (dividers));
}

} // namespace comp1
