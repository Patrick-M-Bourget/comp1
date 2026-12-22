#include "EditorHost.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"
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

void showDetection (host::EditorHost& host, bool detectionOpen)
{
    auto& editor = host.expandedView();
    host.processor.setDisplayTab (detectionOpen ? comp1::DisplayTab::spectrum : comp1::DisplayTab::level);
    REQUIRE (host.settleUntil ([&] { return editor.display().spectrumDisplay().isShowing() == detectionOpen; }));
    host.settleAnimations();
}


staple::ControlStrip& slabOf (juce::Component& sections)
{
    auto* slab = harness::findChild<staple::ControlStrip> (sections);
    REQUIRE (slab != nullptr);
    return *slab;
}



} // namespace

TEST_CASE ("Detector edits stay in Spectrum without moving the controls or resizing the editor")
{
    host::EditorHost host;
    REQUIRE (host.editor->getWidth() == 1100);
    REQUIRE (host.editor->getHeight() == 700);
    const auto areas = areasOf (*host.editor);
    CHECK (areas.header == juce::Rectangle<int> (14, 14, 1072, 52));
    CHECK (areas.footer == juce::Rectangle<int> (14, host.editor->getHeight() - 84, 1072, 44));
    auto& editor = host.expandedView();
    auto& main = editor.mainPanel();
    const auto position = [&] (juce::Component& c) { return host.editor->getLocalArea (&c, c.getLocalBounds()); };
    auto& gate = editor.gateTab();
    const auto before = position (main);
    const auto gateBefore = position (gate);
    CHECK_FALSE (gate.isOpen());
    for (bool open : { true, false })
    {
        showDetection (host, open);
        const auto now = areasOf (*host.editor);
        CHECK (now.sections.getWidth() == areas.sections.getWidth());
        CHECK (std::abs (now.sections.getCentreX() - now.footer.getCentreX()) <= 1);
        CHECK (now.sections.getBottom() == areas.sections.getBottom());
        CHECK (now.sections == areas.sections);
        CHECK (now.display.getBottom() == now.sections.getY() + staple::ControlStrip::bulgeHeightFor (144));
        CHECK (now.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);
        CHECK (now.outputMeter.getBottom() + comp1::MeterLabel::lineHeight + 12 == now.sections.getY());
        CHECK (position (main) == before);
        CHECK (position (gate).getX() == gateBefore.getX());
        CHECK (host.editor->getHeight() == 700);
    }
}

TEST_CASE ("At every UI Scale and at the minimum, default and maximum sizes, Level or Spectrum selected, nothing overlaps but the floating slab over the display, and only the display and meters grow")
{
    host::EditorHost host;
    auto* menu = harness::findChild<plugkit::ui::UiScaleMenu> (*host.editor);
    REQUIRE (menu != nullptr);
    const auto& window = comp1::PluginProcessor::expandedWindow;

    const bool detectorOpen = GENERATE (false, true);
    CAPTURE (detectorOpen);
    showDetection (host, detectorOpen);
    const juce::Point<int> minimum { window.minimum.x, window.minimum.y + host.expandedView().extraMinimumHeight() };
    CHECK (host.expandedView().extraMinimumHeight() == 0);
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

    const std::vector<juce::Rectangle<int>> rows { areas.header, areas.display, areas.gainReduction, areas.outputMeter, areas.footer };
    CHECK (areas.display.getBottom() == areas.sections.getY() + slabOf (named (*host.editor, "Sections")).bulgeHeight());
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
    CHECK (areas.spectrumTab == areas.levelTab.withTrimmedBottom (slabOf (named (*host.editor, "Sections")).bulgeHeight()));
    CHECK (areas.curveTab == areas.levelTab);
    // Even at the minimum with Spectrum selected, the graph keeps room to read.
    CHECK (areas.display.getHeight() >= comp1::PluginEditor::minimumDisplayHeight);

    // The graph and meters take up spare space. Controls stay grouped.
    const int wider = size.x - minimum.x, taller = size.y - minimum.y;
    CHECK (areas.display.getWidth() == smallest.display.getWidth() + wider);
    CHECK (areas.display.getHeight() == smallest.display.getHeight() + taller);
    CHECK (areas.sections.getWidth() == smallest.sections.getWidth() + wider);
    CHECK (areas.sections.getHeight() == smallest.sections.getHeight());
    CHECK (areas.outputMeter.getWidth() == smallest.outputMeter.getWidth());
    CHECK (areas.gainReduction.getWidth() == smallest.gainReduction.getWidth());
    CHECK (areas.gainReduction.getHeight() == smallest.gainReduction.getHeight() + taller);
    const auto rail = host.expandedView().gainReductionMeter().barArea().translated (0, static_cast<float> (areas.gainReduction.getY()));
    CHECK (rail.getY() == areas.outputMeter.getY() + plugkit::ui::OutputMeter::paddingTop);
    CHECK (rail.getBottom() == areas.outputMeter.getBottom() - plugkit::ui::OutputMeter::paddingBottom);
    CHECK (areas.header.getHeight() == smallest.header.getHeight());
    CHECK (areas.footer.getHeight() == smallest.footer.getHeight());
}

TEST_CASE ("The full panel fits at minimum and default widths with Manual and Follow, at 100 and 200 percent")
{
    host::EditorHost host;
    const auto& window = comp1::PluginProcessor::expandedWindow;
    const int percent = GENERATE (100, 200);
    const auto size = GENERATE_COPY (window.minimum, window.defaultSize);
    auto* menu = harness::findChild<plugkit::ui::UiScaleMenu> (*host.editor);
    REQUIRE (menu != nullptr);
    menu->pick (percent);
    host.editor->setSize (size.x * percent / 100, size.y * percent / 100);
    auto& main = host.expandedView().mainPanel();
    auto& sections = named (*host.editor, "Sections");
    auto& gate = host.expandedView().gateTab();
    for (bool open : { false, true })
    {
        showDetection (host, open);
        for (bool follow : { false, true })
        {
            CAPTURE (open, follow, percent, size.x);
            host.edit (comp1::parameters::compFollowId, follow ? 1.0f : 0.0f);
            host.settle();
            auto inside = sections.getLocalBounds();
            for (auto* c : std::initializer_list<juce::Component*> { &main, &gate })
                CHECK (inside.contains (c->getBounds()));
            auto& attack = main.attackControl().knob();
            const auto attackFace = sections.getLocalArea (&attack, attack.getLocalBounds());
            CHECK (gate.getBounds().getCentreX() == attackFace.getCentreX());
            CHECK (gate.getBottom() <= attackFace.getY());
            CHECK (main.getY() < slabOf (sections).bulgeHeight());
            const auto y = main.getY() + main.heroRow().faceCentreY();
            int right = 0;
            for (const auto* name : { "Attack", "Release", "Comp", "Ratio", "Drive" })
            {
                CAPTURE (name);
                auto& k = host.showing<staple::Knob> (name);
                if (juce::String (name) == "Comp")
                {
                    CHECK (k.paintFaceContent != nullptr);
                    CHECK (juce::approximatelyEqual (k.getDiameter(), 144.0f));
                    CHECK (std::abs (sections.getLocalArea (&k, k.getLocalBounds()).getCentreX() - inside.getCentreX()) <= 1);
                }
                const auto face = sections.getLocalArea (&k, k.getLocalBounds()).getCentre();
                const int sideY = main.getBottom() - staple::HeroControl::titleHeight - staple::mainPanel::wheelSideCentreToLabel;
                CHECK (face.y == (juce::String (name) == "Comp" ? y : sideY));
                CHECK (face.x > right);
                right = face.x;
                CHECK (inside.contains (face));
                auto* label = k.getLabel();
                REQUIRE (label != nullptr);
                CHECK (sections.getLocalArea (label, label->getLocalBounds()).getY() == main.getBottom() - staple::HeroControl::titleHeight);
            }
            const auto original = main.getBounds();
            gate.setOpen (true);
            REQUIRE (gate.isOpen());
            CHECK (host.showing<staple::ThresholdFader> ("Gate Threshold").isShowing());
            CHECK (main.getBounds() == original);
            gate.setOpen (false);
        }
    }
}

TEST_CASE ("Each meter is labelled under its bar, GR and OUT, the labels overlapping nothing and the rails aligned, at 100% and 200% and the minimum and default sizes")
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
    const std::vector<std::pair<juce::String, juce::Rectangle<int>>> meters { { "GR", areas.gainReduction }, { "OUT", areas.outputMeter } };
    std::vector<juce::Rectangle<int>> placed { areas.header, areas.display, areas.sections, areas.footer, areas.gainReduction, areas.outputMeter };
    for (const auto& [text, meter] : meters)
    {
        CAPTURE (text);
        auto* label = harness::findChild<comp1::MeterLabel> (*host.editor, [&text] (comp1::MeterLabel& l) { return l.getName() == text && l.isShowing(); });
        REQUIRE (label != nullptr);
        const auto area = content.getLocalArea (label->getParentComponent(), label->getBounds());
        // Its line, straight under its meter and centred on it, its text whole.
        CHECK (area.getY() == areas.outputMeter.getBottom());
        CHECK (area.getHeight() == comp1::MeterLabel::lineHeight);
        const auto rail = host.expandedView().gainReductionMeter().barArea();
        CHECK (area.getCentreX() == (text == "GR" ? meter.getX() + juce::roundToInt (rail.getCentreX()) : meter.getCentreX()));
        CHECK (area.getWidth() <= meter.getWidth());
        CHECK (area.getWidth() >= label->textWidth());
        // Clear of every other area and label.
        for (const auto& other : placed)
            CHECK_FALSE (other.intersects (area));
        placed.push_back (area);
        // A gap separates the label from the crown of the slab.
        CHECK (meter.getY() >= areas.display.getY());
        CHECK (area.getBottom() + 12 == areas.sections.getY());
    }
    // Only these two: no Gate or Limiter meter, which the display's Gate line and LIMIT light show instead.
    CHECK (harness::findChild<comp1::MeterLabel> (*host.editor, [] (comp1::MeterLabel& l) { return (l.getName() == "GATE" || l.getName() == "LIM") && l.isShowing(); }) == nullptr);
}


TEST_CASE ("At minimum and default widths, the footer preserves Input, Processing Mode and Output with adaptive Stereo and full Compact saturation")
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
    CHECK (window.minimum.x == 1060);

    // Compact has fewer selectors. Full can collapse Stereo to ST to keep both trims fully readable.
    CHECK_FALSE (host.footer().inputReadout().isShrunk());
    CHECK_FALSE (host.outputReadout().isShrunk());
    CHECK_FALSE (host.processingModeReadout().isShrunk());
    if (compact)
        CHECK_FALSE (stereo.isShrunk());
    else if (stereo.isShrunk())
        CHECK (stereo.getWidth() == stereo.getShrunkWidth());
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
