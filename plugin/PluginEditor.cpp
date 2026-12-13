#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "comp1", parameters::globalBypassId }), history (*this, p), displaySlot (p, history),
      outputMeter (p), compressor (p, history), shape (p, history), character (p), gate (p), compressorDetail (p), saturationDetail (p),
      gateDetail (p), detection (p), footer (p, history), compactBody (p, history)
{
    editorTick().add (history);
    sections.setName ("Sections");
    detection.useReadouts();
    // Behind the sections, painting only.
    sections.addAndMakeVisible (slab);
    // Tab's order within: the front row, then the advanced rows.
    int sectionOrder = 0;
    for (Section* section : std::initializer_list<Section*> { &compressor, &character, &gate })
    {
        sections.addAndMakeVisible (*section);
        section->setExplicitFocusOrder (++sectionOrder);
    }
    // Threshold and Ratio are in the Compressor's panel now; the Shape section stays out of view, its Detection Level
    // ring read by what still asks for it.
    sections.addChildComponent (shape);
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
    // The Compressor's panel slides open within the front row: the row is laid out again each frame.
    compressor.onWidthChange = [this] {
        if (! bodyArea.isEmpty())
            layOutBody (bodyArea);
    };
    footer.uiScaleMenu().onPicked = [this] (int) {
        applyUiScale();
        applyViewWindow();
    };
    content().addChildComponent (compactBody);
    compactBody.setExplicitFocusOrder (order);
    // The footer's Advanced toggle (plugkit-ui's FooterAdvanced) opens and closes the advanced rows, as in every plugin.
    footer.advancedToggle().onToggle = [this, &p] (bool open) {
        p.setAdvancedOpen (open);
        followAdvanced();
    };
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
    if (open == advancedShown && footer.advancedToggle().isOpen() == open)
        return;
    advancedShown = open;
    footer.advancedToggle().setOpen (open);
    for (Section* section : std::initializer_list<Section*> { &compressorDetail, &saturationDetail, &gateDetail, &detection })
        section->setVisible (open);
    if (! open)
    {
        detection.letGoOfDetectionAudition();
        compressor.panel().letGoOfDetectionAudition();
    }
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
    {
        detection.letGoOfDetectionAudition();
        compressor.panel().letGoOfDetectionAudition();
    }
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
    // The front row, Compressor across the first two columns (its panel slides open within it), then a column each; while the advanced rows are open, the details side by side and Detection under them,
    // each spanning all four.
    std::vector<GridRow> grid { { { 0, 1, { &compressor } }, { 2, 2, { &character } }, { 3, 3, { &gate } } } };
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
        height += tallestOf (sectionsOf (grid[row])) + (row == 0 ? 0 : row == 1 ? layout::advancedGap : sectionGap);
    return height;
}

void PluginEditor::spreadRow (const std::vector<Section*>& row, juce::Rectangle<int> area, std::vector<juce::Rectangle<int>>& dividers)
{
    // Each section at its own width, the row's spare width shared equally between them and at its two ends
    // (staple::spreadEvenly), so the row sits centred with its controls close, a hairline in the middle of each gap,
    // as every plugin's control row sits on its slab.
    std::vector<int> widths;
    for (const auto* section : row)
        widths.push_back (section->idealWidth());
    const auto lefts = staple::spreadEvenly (area.getWidth(), widths, layout::groupGap);
    const int height = tallestOf (row);
    for (size_t i = 0; i < row.size(); ++i)
    {
        row[i]->setBounds (area.getX() + lefts[i], area.getY(), widths[i], row[i]->idealHeight());
        if (i + 1 < row.size())
        {
            const int end = area.getX() + lefts[i] + widths[i], next = area.getX() + lefts[i + 1];
            dividers.push_back ({ (end + next) / 2, area.getY() + 4, 1, height - 8 });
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
    // the front row at the slab's foot, each row centred with its groups evenly apart, as every plugin lays out its
    // control row (plugkit's design-system README).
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
        rows.removeFromTop (row + 1 < grid.size() ? sectionGap : layout::advancedGap);
        if (row + 1 == grid.size())
            dividers.push_back ({ rows.getX(), rows.getY() - layout::advancedGap / 2, rows.getWidth(), 1 });
    }
    const auto front = sectionsOf (grid.front());
    spreadRow (front, rows.withHeight (tallestOf (front)), dividers);
    slab.setDividers (std::move (dividers));
}

} // namespace comp1
