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
    int height = 0;
    for (auto& row : sectionGrid())
        height += tallestOf (sectionsOf (row)) + sectionGap;
    return height - sectionGap;
}

int PluginEditor::extraMinimumHeight()
{
    if (! advancedShown || bodyArea.isEmpty())
        return 0;
    const int displayAtMinimum = PluginProcessor::expandedWindow.minimum.y - chromeHeight - layout::gap - sectionRowsHeight();
    return std::max (0, minimumDisplayHeight - displayAtMinimum);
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

    // The front row's columns, each as wide as its section needs, a gap apart from the left edge.
    const auto grid = sectionGrid();
    std::array<int, gridColumns> columnX {}, columnWidth {};
    for (int column = 0; column < gridColumns; ++column)
    {
        const auto at = static_cast<size_t> (column);
        if (column > 0)
            columnX[at] = columnX[at - 1] + columnWidth[at - 1] + sectionGap;
        for (const auto& cell : grid.front())
            if (cell.last == column)
                for (const auto* section : cell.sections)
                    columnWidth[at] = std::max (columnWidth[at], section->idealWidth());
    }
    // Each section from its row's top at its own height (the Detection section collapsed is a strip), at its own width
    // in its cell but for the cell's last, which reaches the cell's last column's right (or further, if it needs it).
    // The advanced rows don't widen the front row's columns: they reach past them as far as they need.
    int top = 0;
    for (const auto& row : grid)
    {
        for (const auto& cell : row)
        {
            int x = columnX[static_cast<size_t> (cell.first)];
            const int right = columnX[static_cast<size_t> (cell.last)] + columnWidth[static_cast<size_t> (cell.last)];
            for (auto* section : cell.sections)
            {
                const int width = section == cell.sections.back() ? std::max (right - x, section->idealWidth()) : section->idealWidth();
                section->setBounds (x, top, width, section->idealHeight());
                x += width + sectionGap;
            }
        }
        top += tallestOf (sectionsOf (row)) + sectionGap;
    }
    // At the front row's right end, level with its captions.
    const int pillWidth = showAdvanced.idealWidth();
    showAdvanced.setBounds (sections.getWidth() - pillWidth, 0, pillWidth, ControlSection::toggleHeight);
}

} // namespace comp1
