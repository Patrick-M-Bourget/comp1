#include "EditorHost.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/MainPanelRow.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace
{

// The editor's areas, in the content's logical pixels (as at 100%).
struct Areas
{
    juce::Rectangle<int> header, display, levelTab, gainReduction, outputMeter, sections, footer;
    juce::Rectangle<int> curveTab, spectrumTab;
};

// The showing component named name: the shown view's, as both views have a "Gate" section and a "Gain Reduction"
// meter.
juce::Component& named (juce::Component& editor, const juce::String& name)
{
    auto* found = harness::findChild<juce::Component> (editor, [&name] (juce::Component& c) { return c.getName() == name && c.isShowing(); });
    INFO ("Nothing showing is named " << name);
    REQUIRE (found != nullptr);
    return *found;
}

Areas areasOf (juce::AudioProcessorEditor& editor)
{
    auto* header = harness::findChild<plugkit::ui::HeaderBar> (editor);
    REQUIRE (header != nullptr);
    auto& content = *header->getParentComponent();
    const auto in = [&content] (juce::Component& c) { return content.getLocalArea (c.getParentComponent(), c.getBounds()); };
    auto* meter = harness::findChild<plugkit::ui::OutputMeter> (editor);
    auto* footer = harness::findChild<comp1::Footer> (editor);
    REQUIRE (meter != nullptr);
    REQUIRE (footer != nullptr);
    auto& tabs = dynamic_cast<comp1::PluginEditor&> (editor).display();
    return { in (*header),
             in (named (editor, "Display")),
             in (tabs.tabContent (comp1::DisplayTab::level)),
             in (named (editor, "Gain Reduction")),
             in (*meter),
             in (named (editor, "Sections")),
             in (*footer),
             in (tabs.tabContent (comp1::DisplayTab::curve)),
             in (tabs.tabContent (comp1::DisplayTab::spectrum)) };
}

// Shows or hides the advanced sections by a click on the footer's Advanced toggle, and with them shown opens or collapses Detection.
void showAdvanced (host::EditorHost& host, bool advanced, bool detectionOpen = false)
{
    auto& editor = host.expandedView();
    if (editor.showsAdvanced() != advanced)
        host::EditorHost::click (editor.advancedToggle());
    REQUIRE (host.settleUntil ([&] { return editor.showsAdvanced() == advanced; }));
    host.processor.setDetectionOpen (detectionOpen);
    REQUIRE (host.settleUntil ([&] { return editor.detectionSection().isOpen() == detectionOpen; }));
    host.settleAnimations();
}

// The advanced rows, top to bottom: the details and the Gate side by side, then Detection.
const std::vector<std::vector<const char*>> advancedRows { { "Compressor Detail", "Gate", "Gate Detail" }, { "Detection" } };

std::vector<const char*> advancedSections()
{
    std::vector<const char*> names;
    for (const auto& row : advancedRows)
        names.insert (names.end(), row.begin(), row.end());
    return names;
}

staple::ControlSlab& slabOf (juce::Component& sections)
{
    auto* slab = harness::findChild<staple::ControlSlab> (sections);
    REQUIRE (slab != nullptr);
    return *slab;
}

// The slab's height: its bell, its padding, the advanced rows over the main panel (none while they're shut), and the
// main panel.
int mainSlabHeight (host::EditorHost& host, juce::Component& sections)
{
    return slabOf (sections).bellHeight() + staple::ControlSlab::paddingTop + host.expandedView().mainPanel().idealHeight()
           + staple::ControlSlab::paddingBottom;
}

} // namespace

TEST_CASE ("At its default size the Expanded View is the header, the display with the Gain Reduction meter and the Output Meter's rail at its right, the main panel's slab floating over the display's foot, and the footer; the advanced rows widen the slab to fit the controls, the display giving them the height they need")
{
    host::EditorHost host;
    REQUIRE (host.editor->getWidth() == 1400);
    REQUIRE (host.editor->getHeight() == 860);

    // 14 px padding and 12 px gaps; two 40 px meter rails right of the display, which runs down to the footer's gap; the
    // footer over the help strip (plugkit's HelpStrip, open by default).
    const auto areas = areasOf (*host.editor);
    auto& sections = named (*host.editor, "Sections");
    CHECK (areas.header == juce::Rectangle<int> (14, 14, 1372, 52));
    CHECK (areas.display == juce::Rectangle<int> (14, 78, 1268, 686));
    // The Gain Reduction meter, then the Output Meter, over their labels' 14 px line.
    CHECK (areas.gainReduction == juce::Rectangle<int> (1294, 78, 40, areas.display.getHeight() - comp1::MeterLabel::lineHeight));
    CHECK (areas.outputMeter == juce::Rectangle<int> (1346, 78, 40, areas.display.getHeight() - comp1::MeterLabel::lineHeight));
    // The slab floats over the display's foot, as eq1's does: centred under the display, as wide as the main panel's
    // row with the slab's padding and room, as tall as the bell, the padding and the main panel.
    auto& main = host.expandedView().mainPanel();
    auto& drive = main.driveKnob();
    auto* name = main.releaseControl().knob().getLabel();
    REQUIRE (name != nullptr);
    CHECK (drive.getY() + drive.labelTop() == main.getLocalArea (name, name->getLocalBounds()).getY());
    CHECK (drive.getY() + drive.knob().getBounds().getCentreY() == main.heroRow().faceCentreY());
    CHECK (areas.display.contains (areas.sections));
    CHECK (areas.sections.getBottom() == areas.display.getBottom());
    CHECK (std::abs (areas.sections.getCentreX() - areas.display.getCentreX()) <= 1);
    CHECK (areas.sections.getWidth() == main.idealWidth() + 2 * staple::ControlSlab::paddingSide + staple::mainPanel::extraRoom);
    CHECK (areas.sections.getHeight() == mainSlabHeight (host, sections));
    CHECK (areas.footer == juce::Rectangle<int> (14, 776, 1372, 44));
    // Each view's content is the display under its switch.
    CHECK (areas.levelTab == areas.spectrumTab);
    CHECK (areas.levelTab == areas.curveTab);
    CHECK (areas.display.contains (areas.levelTab));
    CHECK (areas.levelTab.getBottom() == areas.display.getBottom());

    // Opening the advanced rows widens the slab with them over the main panel, and the display ends
    // where the slab's bell starts, the meters and their labels a gap above the slab, the window keeping its size while
    // the display keeps its minimum.
    showAdvanced (host, true, false);
    CHECK (host.editor->getHeight() == 860);
    const auto shown = areasOf (*host.editor);
    const int bell = slabOf (sections).bellHeight();
    CHECK (shown.sections.getWidth() > areas.sections.getWidth());
    CHECK (shown.sections.getWidth() < shown.display.getWidth());
    CHECK (std::abs (shown.sections.getCentreX() - shown.display.getCentreX()) <= 1);
    CHECK (shown.sections.getBottom() == areas.sections.getBottom());
    CHECK (shown.sections.getHeight() > areas.sections.getHeight());
    CHECK (shown.display.getBottom() == shown.sections.getY() + bell);
    CHECK (shown.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);
    CHECK (shown.outputMeter.getBottom() + comp1::MeterLabel::lineHeight + 12 == shown.sections.getY());
    CHECK (shown.gainReduction.getBottom() == shown.outputMeter.getBottom());
    CHECK (shown.footer == areas.footer);

    // The Detection section open too would leave the display less: the window grows just enough instead, the display
    // keeping its minimum, and shutting them keeps that size.
    showAdvanced (host, true, true);
    const auto open = areasOf (*host.editor);
    CHECK (host.expandedView().extraMinimumHeight() > 0);
    CHECK (host.editor->getHeight() == comp1::PluginProcessor::expandedWindow.minimum.y + host.expandedView().extraMinimumHeight());
    CHECK (open.sections.getWidth() == shown.sections.getWidth());
    CHECK (open.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);
    CHECK (open.display.getHeight() < comp1::PluginEditor::minimumDisplayHeight + 4);
    CHECK (open.sections.getBottom() + 12 == open.footer.getY());
    // The help strip and the padding under the footer keep their height.
    CHECK (host.editor->getHeight() - open.footer.getBottom() == 860 - areas.footer.getBottom());
    const int grown = host.editor->getHeight();
    showAdvanced (host, false);
    CHECK (host.expandedView().extraMinimumHeight() == 0);
    CHECK (host.editor->getHeight() == grown);
}

TEST_CASE ("At every UI Scale and at the minimum, default and maximum sizes, the advanced rows shut or open, nothing overlaps but the floating slab over the display, and only the display and meters grow")
{
    host::EditorHost host;
    auto* menu = harness::findChild<plugkit::ui::UiScaleMenu> (*host.editor);
    REQUIRE (menu != nullptr);
    const auto& window = comp1::PluginProcessor::expandedWindow;

    const bool advanced = GENERATE (false, true);
    CAPTURE (advanced);
    showAdvanced (host, advanced, advanced);
    // The window's minimum, taller with every advanced section open.
    const juce::Point<int> minimum { window.minimum.x, window.minimum.y + host.expandedView().extraMinimumHeight() };
    CHECK ((host.expandedView().extraMinimumHeight() > 0) == advanced);
    const int percent = GENERATE (75, 100, 125, 150, 200);
    CAPTURE (percent);
    menu->pick (percent);
    const auto scaled = [percent] (int logical) { return juce::roundToInt (logical * percent / 100.0); };
    host.editor->setSize (scaled (minimum.x), scaled (minimum.y));
    const auto smallest = areasOf (*host.editor);

    const auto size = GENERATE_COPY (minimum, juce::Point<int> { window.defaultSize.x, std::max (window.defaultSize.y, minimum.y) }, window.maximum);
    CAPTURE (size.x, size.y);
    host.editor->setSize (scaled (size.x), scaled (size.y));
    const auto areas = areasOf (*host.editor);

    const juce::Rectangle<int> inside { 14, 14, size.x - 28, size.y - 28 };
    // Shut, the slab floats over the display's foot, inside it; open, it stays centred under the display, which ends
    // where its bell starts.
    const std::vector<juce::Rectangle<int>> rows { areas.header, areas.display, areas.gainReduction, areas.outputMeter, areas.footer };
    if (advanced)
        CHECK (areas.display.getBottom() == areas.sections.getY() + juce::roundToInt (slabOf (named (*host.editor, "Sections")).bellHeight()));
    else
        CHECK (areas.display.contains (areas.sections));
    for (const auto& other : { areas.header, areas.footer })
        CHECK_FALSE (areas.sections.intersects (other));
    for (size_t i = 0; i < rows.size(); ++i)
    {
        CAPTURE (i);
        CHECK (inside.contains (rows[i]));
        CHECK_FALSE (rows[i].isEmpty());
        for (size_t j = i + 1; j < rows.size(); ++j)
            CHECK_FALSE (rows[i].intersects (rows[j]));
    }
    CHECK_FALSE (areas.sections.intersects (areas.gainReduction));
    CHECK_FALSE (areas.sections.intersects (areas.outputMeter));
    CHECK (areas.display.contains (areas.levelTab));
    CHECK (areas.spectrumTab == areas.levelTab);
    CHECK (areas.curveTab == areas.levelTab);
    // Even at the minimum with every advanced section open, the graph keeps room to read.
    CHECK (areas.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);

    // The graph and meters take up spare space. Controls stay grouped.
    const int wider = size.x - minimum.x, taller = size.y - minimum.y;
    CHECK (areas.display.getWidth() == smallest.display.getWidth() + wider);
    CHECK (areas.display.getHeight() == smallest.display.getHeight() + taller);
    CHECK (areas.sections.getWidth() == smallest.sections.getWidth());
    CHECK (areas.sections.getHeight() == smallest.sections.getHeight());
    CHECK (areas.outputMeter.getWidth() == smallest.outputMeter.getWidth());
    CHECK (areas.gainReduction.getWidth() == smallest.gainReduction.getWidth());
    CHECK (areas.gainReduction.getHeight() == smallest.gainReduction.getHeight() + taller);
    CHECK (areas.outputMeter.getHeight() == areas.gainReduction.getHeight());
    CHECK (areas.gainReduction.getY() == areas.display.getY());
    CHECK (areas.header.getHeight() == smallest.header.getHeight());
    CHECK (areas.footer.getHeight() == smallest.footer.getHeight());
}

TEST_CASE ("At the minimum size the main panel and every advanced section fit on the slab, none overlapping another, each with its controls inside it, the advanced rows shut or open and Detection collapsed or open; the Advanced toggle in the footer, not on the slab")
{
    host::EditorHost host;
    const bool advanced = GENERATE (false, true);
    const bool open = GENERATE (false, true);
    CAPTURE (advanced, open);
    showAdvanced (host, advanced, open);
    const auto& window = comp1::PluginProcessor::expandedWindow;
    host.editor->setSize (window.minimum.x, window.minimum.y + host.expandedView().extraMinimumHeight());
    auto& sections = named (*host.editor, "Sections");
    std::vector<const char*> names { "Main Panel" };
    if (advanced)
        for (const auto* name : advancedSections())
            names.push_back (name);
    auto& toggle = host.expandedView().advancedToggle();
    REQUIRE (toggle.isShowing());
    CHECK_FALSE (sections.isParentOf (&toggle));
    CHECK (toggle.isOpen() == advanced);
    std::vector<juce::Rectangle<int>> placed;
    // Each control's own area: a knob's face (its shadow may reach past it), a knob ring's lane round its knob's face,
    // anything else its bounds.
    const auto areaOf = [] (juce::Component& control) {
        auto area = control.getBounds();
        const auto faceArea = [] (staple::Knob& knob, float reach) {
            const auto face = knob.getFaceCentre().toInt() + knob.getPosition();
            const int radius = juce::roundToInt (knob.getFaceRadius() + reach);
            return juce::Rectangle<int> (2 * radius, 2 * radius).withCentre (face);
        };
        if (auto* knob = dynamic_cast<staple::Knob*> (&control))
            area = faceArea (*knob, 0.0f);
        else if (auto* ring = dynamic_cast<staple::ParameterRing*> (&control))
        {
            auto* parent = control.getParentComponent();
            for (auto* sibling : parent->getChildren())
                if (auto* knob = dynamic_cast<staple::Knob*> (sibling); knob != nullptr && knob->getBounds() == ring->getBounds())
                    area = faceArea (*knob, staple::ParameterRing::offset + staple::ParameterRing::lane);
        }
        return area;
    };
    for (const auto* name : names)
    {
        CAPTURE (name);
        auto& section = named (sections, name);
        REQUIRE (section.getParentComponent() == &sections);
        CHECK (sections.getLocalBounds().contains (section.getBounds()));
        for (const auto& other : placed)
            CHECK_FALSE (other.intersects (section.getBounds()));
        placed.push_back (section.getBounds());
        // A section's title shows whole.
        if (auto* titled = dynamic_cast<comp1::Section*> (&section))
            CHECK (section.getWidth() >= titled->titleWidth());
        for (auto* control : section.getChildren())
        {
            // A collapsed section's hidden controls aren't laid out for its strip.
            if (! control->isVisible())
                continue;
            CAPTURE (control->getTitle(), control->getName());
            CHECK (section.getLocalBounds().contains (areaOf (*control)));
        }
    }
    // Shut, the advanced sections aren't showing.
    if (! advanced)
        for (const auto* name : advancedSections())
        {
            CAPTURE (name);
            CHECK (harness::findChild<juce::Component> (sections, [name] (juce::Component& c) { return c.getName() == name && c.isShowing(); }) == nullptr);
        }
}

TEST_CASE ("On the slab the advanced rows sit on top, each centred with its sections at their own width and evenly apart (staple::spreadEvenly), Detection under the details, and the main panel at the foot across the slab's padding, at 100% and 200% and the minimum and default sizes")
{
    host::EditorHost host;
    auto* menu = harness::findChild<plugkit::ui::UiScaleMenu> (*host.editor);
    REQUIRE (menu != nullptr);
    showAdvanced (host, true);
    const auto& window = comp1::PluginProcessor::expandedWindow;
    const int percent = GENERATE (100, 200);
    CAPTURE (percent);
    menu->pick (percent);
    const auto size = GENERATE_COPY (window.minimum, window.defaultSize);
    CAPTURE (size.x, size.y);
    host.editor->setSize (juce::roundToInt (size.x * percent / 100.0), juce::roundToInt (size.y * percent / 100.0));

    auto& sections = named (*host.editor, "Sections");
    // The slab behind them, the sections' whole area.
    auto& slab = slabOf (sections);
    CHECK (slab.getBounds() == sections.getLocalBounds());
    const int left = staple::ControlSlab::paddingSide, right = sections.getWidth() - staple::ControlSlab::paddingSide;
    const auto at = [&sections] (const char* name) { return named (sections, name).getBounds(); };
    // A row centred: its sections at their own width, the gaps between them equal and at least Staple's group gap,
    // the spaces at its two ends equal but for rounding (a pixel per space).
    const auto checkRow = [&] (const std::vector<const char*>& row) {
        std::vector<juce::Rectangle<int>> bounds;
        for (const auto* name : row)
        {
            CAPTURE (name);
            auto& section = dynamic_cast<comp1::Section&> (named (sections, name));
            CHECK (section.getWidth() == section.idealWidth());
            CHECK (section.getX() >= left);
            CHECK (section.getRight() <= right);
            bounds.push_back (section.getBounds());
        }
        const int spaces = static_cast<int> (row.size()) + 1;
        for (size_t i = 1; i < bounds.size(); ++i)
        {
            const int gap = bounds[i].getX() - bounds[i - 1].getRight();
            CHECK (gap >= staple::tokens::layout::groupGap);
            if (i > 1)
                CHECK (std::abs (gap - (bounds[1].getX() - bounds[0].getRight())) <= 1);
        }
        CHECK (std::abs ((bounds.front().getX() - left) - (right - bounds.back().getRight())) <= spaces);
    };

    // The details and the Gate side by side under the bell, Detection centred under them.
    for (const auto& row : advancedRows)
        checkRow (row);
    const auto compressorDetail = at ("Compressor Detail"), gateDetail = at ("Gate Detail"), detection = at ("Detection");
    CHECK (compressorDetail.getY() == slab.bellHeight() + staple::ControlSlab::paddingTop);
    CHECK (detection.getY() > gateDetail.getBottom());

    // The main panel at the slab's foot, across its padding, under the advanced rows; its row centres itself.
    const auto main = at ("Main Panel");
    CHECK (main.getX() == left);
    CHECK (main.getRight() == right);
    CHECK (main.getBottom() == sections.getHeight() - staple::ControlSlab::paddingBottom);
    CHECK (main.getHeight() == host.expandedView().mainPanel().idealHeight());
    CHECK (detection.getBottom() < main.getY());
}

TEST_CASE ("Each meter is labelled under its bar, COMP and OUT, the labels overlapping nothing and the bars giving up only the label's line, at 100% and 200% and the minimum and default sizes")
{
    host::EditorHost host;
    auto* menu = harness::findChild<plugkit::ui::UiScaleMenu> (*host.editor);
    REQUIRE (menu != nullptr);
    const auto& window = comp1::PluginProcessor::expandedWindow;
    const int percent = GENERATE (100, 200);
    CAPTURE (percent);
    menu->pick (percent);
    const auto size = GENERATE_COPY (window.minimum, window.defaultSize);
    CAPTURE (size.x, size.y);
    host.editor->setSize (juce::roundToInt (size.x * percent / 100.0), juce::roundToInt (size.y * percent / 100.0));

    const auto areas = areasOf (*host.editor);
    auto& content = *harness::findChild<plugkit::ui::HeaderBar> (*host.editor)->getParentComponent();
    const std::vector<std::pair<juce::String, juce::Rectangle<int>>> meters { { "COMP", areas.gainReduction }, { "OUT", areas.outputMeter } };
    std::vector<juce::Rectangle<int>> placed { areas.header, areas.display, areas.sections, areas.footer, areas.gainReduction, areas.outputMeter };
    for (const auto& [text, meter] : meters)
    {
        CAPTURE (text);
        auto* label = harness::findChild<comp1::MeterLabel> (*host.editor, [&text] (comp1::MeterLabel& l) { return l.getName() == text && l.isShowing(); });
        REQUIRE (label != nullptr);
        const auto area = content.getLocalArea (label->getParentComponent(), label->getBounds());
        // Its line, straight under its meter and centred on it, its text whole.
        CHECK (area.getY() == meter.getBottom());
        CHECK (area.getHeight() == comp1::MeterLabel::lineHeight);
        CHECK (area.getCentreX() == meter.getCentreX());
        CHECK (area.getWidth() <= meter.getWidth());
        CHECK (area.getWidth() >= label->textWidth());
        // Clear of every other area and label.
        for (const auto& other : placed)
            CHECK_FALSE (other.intersects (area));
        placed.push_back (area);
        // The meter keeps the display's height but for the label's line.
        CHECK (meter.getY() == areas.display.getY());
        CHECK (meter.getHeight() == areas.display.getHeight() - comp1::MeterLabel::lineHeight);
    }
    // Only these two: no Gate or Limiter meter, which the display's Gate line and LIMIT light show instead.
    CHECK (harness::findChild<comp1::MeterLabel> (*host.editor, [] (comp1::MeterLabel& l) { return (l.getName() == "GATE" || l.getName() == "LIM") && l.isShowing(); }) == nullptr);
}


TEST_CASE ("At the Expanded View's minimum and default widths, in Zero Latency and in High Quality, the footer holds the Stereo readout at full length, and in the Compact View the Saturation readout after it, both at full length too (the Expanded View shows Drive in the Character section), between the Processing Mode readout and the Output readout")
{
    host::EditorHost host;
    const bool compact = GENERATE (false, true);
    const bool highQuality = GENERATE (false, true);
    CAPTURE (compact, highQuality);
    if (compact)
        host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == (compact ? comp1::View::compact : comp1::View::expanded));
    host.edit (comp1::parameters::processingModeId, highQuality ? 1.0f : 0.0f);
    // At their widest readings, "Stereo 100%" and Drive's top.
    host.edit (comp1::parameters::driveId, 24.0f);
    const auto& window = comp1::PluginProcessor::windowOf (compact ? comp1::View::compact : comp1::View::expanded);
    const int width = GENERATE_COPY (window.minimum.x, window.defaultSize.x);
    CAPTURE (width);
    host.editor->setSize (width, window.minimum.y);
    auto& stereo = host.stereoReadout();
    auto& saturation = host.saturationReadout();
    REQUIRE (host.settleUntil ([&] { return stereo.getButtonText() == "Stereo 100%" && saturation.getButtonText() == "SAT +24 dB"; }));
    // The minimum is 960 px for the Compact View (the suite's Compact size, limiter1's), 1356 px for the Expanded View.
    CHECK (window.minimum.x == (compact ? 960 : 1356));

    // Beside plugkit's Full | Compact switch, there is room for every readout's whole text.
    CHECK_FALSE (stereo.isShrunk());
    const auto hq = host.inEditor (host.processingModeReadout()), st = host.inEditor (stereo), out = host.inEditor (host.outputReadout());
    CHECK (st.getX() == hq.getRight() + staple::tokens::footer::gap);
    CHECK (saturation.isShowing() == compact);
    if (compact)
    {
        CHECK_FALSE (saturation.isShrunk());
        const auto sat = host.inEditor (saturation);
        CHECK (sat.getX() == st.getRight() + staple::tokens::footer::gap);
        CHECK (sat.getRight() + staple::tokens::footer::gap == out.getX());
    }
    else
    {
        CHECK (st.getRight() + staple::tokens::footer::gap == out.getX());
    }
}

TEST_CASE ("Narrowed a pixel at a time, the Compact View's footer shrinks the Stereo readout to ST, then the Saturation readout to SAT, each staying shrunk once shrunk, both showing between the Processing Mode readout and the Output readout, overlapping neither")
{
    host::EditorHost host;
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
    // From its widest, where both readouts are at full length.
    const auto& window = comp1::PluginProcessor::compactWindow;
    host.editor->setSize (window.maximum.x, window.minimum.y);
    host.settle();
    auto& footer = host.footer();
    auto& stereo = host.stereoReadout();
    auto& saturation = host.saturationReadout();
    auto& highQuality = host.processingModeReadout();
    auto& output = host.outputReadout();
    // Placed in the footer: the readouts fill their items.
    const auto in = [&footer] (juce::Component& c) { return footer.getLocalArea (c.getParentComponent(), c.getBounds()); };
    REQUIRE_FALSE (stereo.isShrunk());
    REQUIRE_FALSE (saturation.isShrunk());
    bool stereoShrank = false;
    int stereoShrankAt = 0, saturationShrankAt = 0;
    while (! saturation.isShrunk() && footer.getWidth() > 0)
    {
        footer.setSize (footer.getWidth() - 1, footer.getHeight());
        CAPTURE (footer.getWidth());
        // Saturation never shrinks while Stereo is at full length, and neither grows back as the row narrows.
        if (saturation.isShrunk())
        {
            CHECK (stereoShrank);
            saturationShrankAt = footer.getWidth();
        }
        CHECK ((! stereoShrank || stereo.isShrunk()));
        if (stereo.isShrunk() && ! stereoShrank)
            stereoShrankAt = footer.getWidth();
        stereoShrank = stereo.isShrunk();
        const auto st = in (stereo), sat = in (saturation);
        CHECK (st.getX() == in (highQuality).getRight() + staple::tokens::footer::gap);
        CHECK (sat.getX() == st.getRight() + staple::tokens::footer::gap);
        CHECK (sat.getRight() + staple::tokens::footer::gap == in (output).getX());
    }
    REQUIRE (saturation.isShrunk());
    // Shrunk, each at its label's width, still showing, and read whole by a screen reader.
    for (auto* readout : { &stereo, &saturation })
    {
        CHECK (readout->isShowing());
        CHECK (readout->getWidth() == readout->getShrunkWidth());
    }
    CHECK (stereo.getButtonText() == "Stereo 100%");
    CHECK (saturation.getButtonText() == comp1::saturationReadoutText (6.0));
    CHECK (saturationShrankAt < stereoShrankAt);
}
