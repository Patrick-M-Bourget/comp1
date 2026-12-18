#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/controls/MainPanelRow.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "comp1", parameters::globalBypassId }), history (*this, p), displaySlot (p, history),
      outputMeter (p), main (p, history), gate (p), compressorDetail (p),
      gateDetail (p), detection (p), footer (p, history), compactBody (p, history)
{
    editorTick().add (history);
    sections.setName ("Sections");
    detection.useReadouts();
    // Behind the sections, painting only.
    sections.addAndMakeVisible (slab);
    // Tab's order within: the main panel, then the advanced rows.
    int sectionOrder = 0;
    sections.addAndMakeVisible (main);
    main.setExplicitFocusOrder (++sectionOrder);
    // Threshold, Ratio and Comp Follow are in the main panel's Compressor panel.
    for (Section* section : std::initializer_list<Section*> { &compressorDetail, &gate, &gateDetail, &detection })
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
    // The Compressor's panel slides open within the main panel: the slab is laid out again each frame.
    main.onWidthChange = [this] {
        if (! bodyArea.isEmpty())
            layOutBody (bodyArea);
    };
    // A UI Scale, or a view from the menu's View section (plugkit's, as in every plugin with a Compact view).
    footer.uiScaleMenu().onPicked = [this] (int) {
        applyUiScale();
        followView();
    };
    content().addChildComponent (compactBody);
    compactBody.setExplicitFocusOrder (order);
    // The footer's Advanced toggle (plugkit-ui's FooterAdvanced) opens and closes the advanced rows, as in every plugin.
    footer.advancedToggle().onToggle = [this, &p] (bool open) {
        p.setAdvancedOpen (open);
        followAdvanced();
    };
    // The footer's view icon (plugkit's ViewSwitch) has set the session's view, as the menu's View section
    // does.
    footer.views().onPicked = [this] {
        applyUiScale();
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
    for (Section* section : std::initializer_list<Section*> { &compressorDetail, &gate, &gateDetail, &detection })
        section->setVisible (open);
    if (! open)
    {
        detection.letGoOfDetectionAudition();
        main.compressorPanel().letGoOfDetectionAudition();
    }
    if (! bodyArea.isEmpty())
        layOutBody (bodyArea);
    applyViewWindow();
}

void PluginEditor::followView()
{
    const auto view = static_cast<PluginProcessor&> (processor).view();
    if (view != shown || compactBody.isVisible() != (view == View::compact))
    {
        // The shell takes the Session's view first (its size and limits), so the size the window writes back is
        // that view's.
        if (showsCompactView() != (view == View::compact))
            applyUiScale();
        show (view);
    }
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
    footer.showPartsFor (view);
    if (! expanded)
    {
        detection.letGoOfDetectionAudition();
        main.compressorPanel().letGoOfDetectionAudition();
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
    const auto stored = session.editorSize (shown == View::compact ? plugkit::ui::Session::View::compact : plugkit::ui::Session::View::full);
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

std::vector<std::vector<Section*>> PluginEditor::advancedRows()
{
    if (! advancedShown)
        return {};
    return { { &compressorDetail, &gate, &gateDetail }, { &detection } };
}

int PluginEditor::slabHeight()
{
    // The bell, the padding round the rows, the advanced rows a gap apart over the main panel with the hairline's gap
    // between them, and the main panel.
    int height = slab.bellHeight() + staple::ControlSlab::paddingTop + main.idealHeight() + staple::ControlSlab::paddingBottom;
    const auto rows = advancedRows();
    for (size_t row = 0; row < rows.size(); ++row)
        height += tallestOf (rows[row]) + (row + 1 < rows.size() ? sectionGap : layout::advancedGap);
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
    // With the advanced rows open the display ends where the slab's bell starts.
    const int displayAtMinimum = PluginProcessor::expandedWindow.minimum.y - chromeHeight - (slabHeight() - slab.bellHeight());
    // Rounded up to whole 4 px, so the window's height is whole at every UI Scale (75 %, 125 %, 150 %).
    const int extra = std::max (0, minimumDisplayHeight - displayAtMinimum);
    return (extra + 3) / 4 * 4;
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyArea = area;
    chromeHeight = std::max (0, content().getHeight() - area.getHeight());
    compactBody.setBounds (area);

    const auto meters = labelledMeters();
    const int count = static_cast<int> (meters.size());
    const int metersWidth = count * layout::meterWidth + (count - 1) * layout::gap;
    const int bell = slab.bellHeight();
    const int height = slabHeight();

    // Keep the controls grouped and centred on the graph. Reserve the Detection
    // row's full width even when folded, so opening it never shifts the dials.
    int width = main.idealWidth() + staple::mainPanel::extraRoom;
    for (const auto& row : advancedRows())
    {
        int rowWidth = 0;
        for (auto* section : row)
            rowWidth += section->idealWidth() + layout::groupGap;
        width = std::max (width, rowWidth - layout::groupGap);
    }
    width = std::min (area.getWidth(), width + 2 * staple::ControlSlab::paddingSide);
    const int displayWidth = area.getWidth() - metersWidth - layout::gap;
    const int left = area.getX() + std::max (0, (displayWidth - width) / 2);
    const juce::Rectangle<int> slabBounds (left, area.getBottom() - height, width, height);
    sections.setBounds (slabBounds);

    auto top = advancedShown ? area.withBottom (slabBounds.getY() + bell) : area;
    auto meterArea = top.removeFromRight (metersWidth);
    if (advancedShown)
        meterArea.removeFromBottom (bell + layout::gap);
    top.removeFromRight (layout::gap);
    // Each meter's label on the line under it: the meters give up only that line.
    auto labelLine = meterArea.removeFromBottom (MeterLabel::lineHeight);
    for (auto& [meter, label] : meters)
    {
        meter->setBounds (meterArea.removeFromLeft (layout::meterWidth));
        label->setBounds (labelLine.removeFromLeft (layout::meterWidth));
        meterArea.removeFromLeft (layout::gap);
        labelLine.removeFromLeft (layout::gap);
    }
    // The slab floats over the display: it comes after it among the content's children.
    displaySlot.setBounds (top);

    // On the slab: the advanced rows on top while they show, a hairline, then the main panel at its foot.
    slab.setBounds (sections.getLocalBounds());
    auto rows = sections.getLocalBounds()
                    .withTrimmedTop (bell + staple::ControlSlab::paddingTop)
                    .withTrimmedBottom (staple::ControlSlab::paddingBottom)
                    .reduced (staple::ControlSlab::paddingSide, 0);
    std::vector<juce::Rectangle<int>> dividers;
    const auto advanced = advancedRows();
    for (size_t row = 0; row < advanced.size(); ++row)
    {
        spreadRow (advanced[row], rows.removeFromTop (tallestOf (advanced[row])), dividers);
        rows.removeFromTop (row + 1 < advanced.size() ? sectionGap : layout::advancedGap);
        if (row + 1 == advanced.size())
            dividers.push_back ({ rows.getX(), rows.getY() - layout::advancedGap / 2, rows.getWidth(), 1 });
    }
    main.setBounds (rows.withHeight (main.idealHeight()));
    for (const auto& line : main.dividers())
        dividers.push_back (line + main.getPosition());
    slab.setDividers (std::move (dividers));
}

} // namespace comp1
