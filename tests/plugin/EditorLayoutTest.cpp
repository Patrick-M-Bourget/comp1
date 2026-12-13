#include "EditorHost.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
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

// Shows or hides the advanced sections by a click on Show advanced, and with them shown opens or collapses Detection.
void showAdvanced (host::EditorHost& host, bool advanced, bool detectionOpen = false)
{
    auto& editor = host.expandedView();
    if (editor.showsAdvanced() != advanced)
        host::EditorHost::click (editor.showAdvancedPill());
    REQUIRE (host.settleUntil ([&] { return editor.showsAdvanced() == advanced; }));
    host.processor.setDetectionOpen (detectionOpen);
    REQUIRE (host.settleUntil ([&] { return editor.detectionSection().isOpen() == detectionOpen; }));
    host.settleAnimations();
}

const auto frontRow = { "Compressor", "Shape", "Character", "Gate" };
const auto advancedRows = { "Compressor Detail", "Saturation Detail", "Gate Detail", "Detection" };

} // namespace

TEST_CASE ("At its default size the Expanded View is the header, the display with the Gain Reduction meter and the Output Meter's rail at its right, the sections and the footer, the display giving Show advanced's sections the height they need")
{
    host::EditorHost host;
    REQUIRE (host.editor->getWidth() == 1400);
    REQUIRE (host.editor->getHeight() == 860);

    // 14 px padding and 12 px gaps; two 40 px meter rails and the slab of sections, the front row 204 px tall (Shape's
    // Threshold ring reaching past its knob) inside the slab's padding.
    const auto areas = areasOf (*host.editor);
    CHECK (areas.header == juce::Rectangle<int> (14, 14, 1372, 52));
    constexpr int slab = 204 + staple::ControlSlab::paddingTop + staple::ControlSlab::paddingBottom;
    CHECK (areas.display == juce::Rectangle<int> (14, 78, 1268, 496 - (slab - 204)));
    // The Gain Reduction meter, then the Output Meter, over their labels' 14 px line.
    CHECK (areas.gainReduction == juce::Rectangle<int> (1294, 78, 40, areas.display.getHeight() - comp1::MeterLabel::lineHeight));
    CHECK (areas.outputMeter == juce::Rectangle<int> (1346, 78, 40, areas.display.getHeight() - comp1::MeterLabel::lineHeight));
    CHECK (areas.sections == juce::Rectangle<int> (14, 790 - slab, 1372, slab));
    CHECK (areas.footer == juce::Rectangle<int> (14, 802, 1372, 44));
    // Each view's content is the display under its switch.
    CHECK (areas.levelTab == areas.spectrumTab);
    CHECK (areas.levelTab == areas.curveTab);
    CHECK (areas.display.contains (areas.levelTab));
    CHECK (areas.levelTab.getBottom() == areas.display.getBottom());

    // Show advanced adds its rows over the front row, and the display and the meters give up their height, the
    // window keeping its size while the display keeps its minimum.
    showAdvanced (host, true, false);
    CHECK (host.editor->getHeight() == 860);
    const auto shown = areasOf (*host.editor);
    CHECK (shown.sections.getHeight() > areas.sections.getHeight());
    CHECK (shown.display.getHeight() == areas.display.getHeight() - (shown.sections.getHeight() - areas.sections.getHeight()));
    CHECK (shown.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);
    CHECK (shown.sections.getBottom() == areas.sections.getBottom());
    CHECK (shown.outputMeter.getHeight() == shown.display.getHeight() - comp1::MeterLabel::lineHeight);
    CHECK (shown.footer == areas.footer);

    // The Detection section open too would leave the display less: the window grows just enough instead, the display
    // keeping its minimum, and shutting Show advanced keeps that size.
    showAdvanced (host, true, true);
    const auto open = areasOf (*host.editor);
    CHECK (host.expandedView().extraMinimumHeight() > 0);
    CHECK (host.editor->getHeight() == comp1::PluginProcessor::expandedWindow.minimum.y + host.expandedView().extraMinimumHeight());
    CHECK (open.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);
    CHECK (open.display.getHeight() < comp1::PluginEditor::minimumDisplayHeight + 4);
    CHECK (open.sections.getBottom() + 12 == open.footer.getY());
    CHECK (open.footer.getBottom() + 14 == host.editor->getHeight());
    const int grown = host.editor->getHeight();
    showAdvanced (host, false);
    CHECK (host.expandedView().extraMinimumHeight() == 0);
    CHECK (host.editor->getHeight() == grown);
}

TEST_CASE ("At every UI Scale and at the minimum, default and maximum sizes, Show advanced shut or open, nothing overlaps, and only the display and the section row's width grow")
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
    const std::vector<juce::Rectangle<int>> rows { areas.header, areas.display, areas.gainReduction, areas.outputMeter, areas.sections, areas.footer };
    for (size_t i = 0; i < rows.size(); ++i)
    {
        CAPTURE (i);
        CHECK (inside.contains (rows[i]));
        CHECK_FALSE (rows[i].isEmpty());
        for (size_t j = i + 1; j < rows.size(); ++j)
            CHECK_FALSE (rows[i].intersects (rows[j]));
    }
    CHECK (areas.display.contains (areas.levelTab));
    CHECK (areas.spectrumTab == areas.levelTab);
    CHECK (areas.curveTab == areas.levelTab);
    // Even at the minimum with every advanced section open, the graph keeps room to read.
    CHECK (areas.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);

    // What the window grows by goes to the display, and its width to the section row; the rest keep their size.
    const int wider = size.x - minimum.x, taller = size.y - minimum.y;
    CHECK (areas.display.getWidth() == smallest.display.getWidth() + wider);
    CHECK (areas.display.getHeight() == smallest.display.getHeight() + taller);
    CHECK (areas.sections.getWidth() == smallest.sections.getWidth() + wider);
    CHECK (areas.sections.getHeight() == smallest.sections.getHeight());
    CHECK (areas.outputMeter.getWidth() == smallest.outputMeter.getWidth());
    CHECK (areas.gainReduction.getWidth() == smallest.gainReduction.getWidth());
    // The meters are as tall as the display but for their labels' line.
    CHECK (areas.gainReduction.getHeight() == areas.display.getHeight() - comp1::MeterLabel::lineHeight);
    CHECK (areas.outputMeter.getHeight() == areas.display.getHeight() - comp1::MeterLabel::lineHeight);
    CHECK (areas.header.getHeight() == smallest.header.getHeight());
    CHECK (areas.footer.getHeight() == smallest.footer.getHeight());
}

TEST_CASE ("At the minimum size every section fits in the section rows, none overlapping another or Show advanced, each with its controls inside it, Show advanced shut or open and Detection collapsed or open")
{
    host::EditorHost host;
    const bool advanced = GENERATE (false, true);
    const bool open = GENERATE (false, true);
    CAPTURE (advanced, open);
    showAdvanced (host, advanced, open);
    const auto& window = comp1::PluginProcessor::expandedWindow;
    host.editor->setSize (window.minimum.x, window.minimum.y + host.expandedView().extraMinimumHeight());
    auto& sections = named (*host.editor, "Sections");
    std::vector<const char*> names (frontRow);
    if (advanced)
        names.insert (names.end(), advancedRows.begin(), advancedRows.end());
    auto& pill = host.expandedView().showAdvancedPill();
    REQUIRE (pill.isShowing());
    CHECK (sections.getLocalBounds().contains (pill.getBounds()));
    std::vector<juce::Rectangle<int>> placed { pill.getBounds() };
    for (const auto* name : names)
    {
        CAPTURE (name);
        auto& section = named (sections, name);
        REQUIRE (section.getParentComponent() == &sections);
        CHECK (sections.getLocalBounds().contains (section.getBounds()));
        for (const auto& other : placed)
            CHECK_FALSE (other.intersects (section.getBounds()));
        placed.push_back (section.getBounds());
        // Its title shows whole.
        CHECK (section.getWidth() >= dynamic_cast<comp1::Section&> (section).titleWidth());
        // Each control's own area: a knob's face (its shadow may reach past it), anything else its bounds.
        for (auto* control : section.getChildren())
        {
            // A collapsed section's hidden controls aren't laid out for its strip.
            if (! control->isVisible())
                continue;
            CAPTURE (control->getTitle(), control->getName());
            auto area = control->getBounds();
            if (auto* knob = dynamic_cast<staple::Knob*> (control))
            {
                const auto face = knob->getFaceCentre().toInt() + knob->getPosition();
                const int radius = juce::roundToInt (knob->getFaceRadius());
                area = juce::Rectangle<int> (2 * radius, 2 * radius).withCentre (face);
            }
            CHECK (section.getLocalBounds().contains (area));
        }
    }
    // Shut, the advanced sections aren't showing.
    if (! advanced)
        for (const auto* name : advancedRows)
        {
            CAPTURE (name);
            CHECK (harness::findChild<juce::Component> (sections, [name] (juce::Component& c) { return c.getName() == name && c.isShowing(); }) == nullptr);
        }
}

TEST_CASE ("The sections sit on one slab across the body, spread across its width a group gap apart: the advanced rows on top, the front row at the foot with Show advanced in its own column at the right end, at 100% and 200% and the minimum and default sizes")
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
    auto* slab = harness::findChild<staple::ControlSlab> (sections);
    REQUIRE (slab != nullptr);
    CHECK (slab->getBounds() == sections.getLocalBounds());
    const int left = staple::ControlSlab::paddingSide, right = sections.getWidth() - staple::ControlSlab::paddingSide;
    const auto at = [&sections] (const char* name) { return named (sections, name).getBounds(); };

    // The front row at the foot, its sections side by side from the left a group gap apart, each at least as wide as
    // it needs, then Show advanced's column reaching the right, the pill at the row's foot.
    const auto compressor = at ("Compressor"), shape = at ("Shape"), character = at ("Character"), gate = at ("Gate");
    const int gap = shape.getX() - compressor.getRight();
    CHECK (gap > 0);
    CHECK (compressor.getX() == left);
    CHECK (character.getX() - shape.getRight() == gap);
    CHECK (gate.getX() - character.getRight() == gap);
    int frontHeight = 0;
    for (const auto* name : frontRow)
    {
        CAPTURE (name);
        auto& section = dynamic_cast<comp1::Section&> (named (sections, name));
        CHECK (section.getY() == compressor.getY());
        CHECK (section.getWidth() >= section.idealWidth());
        frontHeight = std::max (frontHeight, section.getHeight());
    }
    CHECK (compressor.getY() + frontHeight == sections.getHeight() - staple::ControlSlab::paddingBottom);
    const auto pill = host.expandedView().showAdvancedPill().getBounds();
    CHECK (pill.getRight() == right);
    CHECK (pill.getX() == gate.getRight() + gap);
    CHECK (pill.getBottom() <= compressor.getY() + frontHeight);
    CHECK (pill.getY() > gate.getY());

    // The details side by side across the slab at its top, a group gap apart; Detection under them across it; both
    // over the front row.
    const auto compressorDetail = at ("Compressor Detail"), saturationDetail = at ("Saturation Detail"), gateDetail = at ("Gate Detail"),
               detection = at ("Detection");
    CHECK (compressorDetail.getY() == staple::ControlSlab::paddingTop);
    CHECK (compressorDetail.getX() == left);
    CHECK (saturationDetail.getX() == compressorDetail.getRight() + gap);
    CHECK (gateDetail.getX() == saturationDetail.getRight() + gap);
    CHECK (gateDetail.getRight() == right);
    CHECK (detection.getX() == left);
    CHECK (detection.getRight() == right);
    CHECK (detection.getY() > gateDetail.getBottom());
    CHECK (detection.getBottom() < compressor.getY());
    for (const auto* name : advancedRows)
    {
        CAPTURE (name);
        auto& section = dynamic_cast<comp1::Section&> (named (sections, name));
        CHECK (section.getWidth() >= section.idealWidth());
        CHECK (sections.getLocalBounds().contains (section.getBounds()));
    }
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


TEST_CASE ("At the Compact View's 780 px and at the Expanded View's minimum and default widths, in Zero Latency and in High Quality, the footer holds the Stereo readout at full length, and in the Compact View the Saturation readout after it (the Expanded View shows Drive in the Character section), between the Processing Mode readout and the Output readout")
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
    // The minimum is 780 px for the Compact View, 1356 px for the Expanded View.
    CHECK (window.minimum.x == (compact ? 780 : 1356));

    CHECK_FALSE (stereo.isShrunk());
    const auto hq = host.inEditor (host.processingModeReadout()), st = host.inEditor (stereo), out = host.inEditor (host.outputReadout());
    CHECK (st.getX() >= hq.getRight() + comp1::Footer::chipGap);
    CHECK (saturation.isShowing() == compact);
    if (compact)
    {
        CHECK_FALSE (saturation.isShrunk());
        const auto sat = host.inEditor (saturation);
        CHECK (sat.getX() == st.getRight() + comp1::Footer::chipGap);
        CHECK (sat.getRight() + comp1::Footer::chipGap == out.getX());
    }
    else
    {
        CHECK (st.getRight() + comp1::Footer::chipGap == out.getX());
    }
}

TEST_CASE ("Narrowed a pixel at a time, the Compact View's footer shrinks the Stereo readout to ST, then the Saturation readout to SAT, each staying shrunk once shrunk, both showing between the Processing Mode readout and the Output readout, overlapping neither")
{
    host::EditorHost host;
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.expandedView().shownView() == comp1::View::compact);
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
        CHECK (st.getX() >= in (highQuality).getRight() + comp1::Footer::chipGap);
        CHECK (sat.getX() == st.getRight() + comp1::Footer::chipGap);
        CHECK (sat.getRight() + comp1::Footer::chipGap == in (output).getX());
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
