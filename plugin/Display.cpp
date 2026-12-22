#include "plugkit/ui/staple/LookAndFeel.h"
#include "Display.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Painting.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"

#include <algorithm>

namespace comp1
{

Display::Display (PluginProcessor& p, LevelHistory& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p), level (makeLevelGraph (history, p)),
      line (parameters::parameterOf (p.parameterState(), parameters::thresholdId), LevelGraph::scaleDb, plugkit::ui::ThresholdLine::Attach::byOwner),
      inset (p, history), timing (p), spectrum (p), views ("Display", { tabs[0].name, tabs[1].name, tabs[2].name }, [this] (int index) {
          const auto tab = displayTabs[static_cast<std::size_t> (index)].tab;
          processor.setDisplayTab (tab);
          show (tab);
      }),
      keySource (parameters::parameterOf (p.parameterState(), parameters::detectionSourceId), p.session().editHistory(), "Key", plugkit::ui::FooterSelector::sidechainKey (p)),
      placement (parameters::parameterOf (p.parameterState(), parameters::stereoPlacementId), p.session().editHistory(), ""),
      character (parameters::parameterOf (p.parameterState(), parameters::characterId), p.session().editHistory(), "")
{
    setName ("Display");
    for (int i = 0; i < static_cast<int> (std::size (displayTabs)); ++i)
        views.segment (i).setTooltip ("Show the " + views.segment (i).getName() + " view");
    level.setName ("Level");
    curve.setName ("Curve");
    spectrum.setName ("Detector");
    // The line is the knob's twin on the graph, so it carries a name of its own: the knob is the one control titled
    // "Threshold".
    line.setTitle ("Threshold Line");
    line.setTooltip ("Threshold: drag the line up or down");
    staple::setHelp (views, "Level shows gain reduction. Curve shows the response. Detector shapes the trigger.", "Display");
    staple::setHelp (line, "Threshold: drag the line down to compress more of the signal.", "Threshold");
    staple::setHelp (inset, "Drag the Threshold handle across and the Ratio handle up or down; Alt-drag for Knee.", "Transfer Curve");
    staple::setHelp (timing, "Drag the Attack handle for how fast it grabs, the Release handle for how fast it lets go.", "Timing Response");
    lineAttachment.emplace (line, parameters::parameterOf (p.parameterState(), parameters::thresholdId), p.session().editHistory(),
                            [this] { if (processor.autoThresholdOn()) processor.setAutoThreshold (false); }, [this]() -> std::optional<double> {
                                if (processor.autoThresholdOn())
                                    return processor.effectiveThresholdDb();
                                return std::nullopt;
                            });
    // Tab's order: the switch, then the chosen view's controls.
    int order = 0;
    views.setExplicitFocusOrder (++order);
    addAndMakeVisible (views);
    keySource.setExplicitFocusOrder (++order);
    addAndMakeVisible (keySource);
    staple::setHelp (keySource, "Choose this track or a sidechain. No bus? Enable the sidechain in your DAW or the detector hears silence.", "Key");
    staple::setHelp (character, parameters::helpOf (parameters::characterId), "Character");
    spectrum.detectionAudition().setExplicitFocusOrder (++order);
    addAndMakeVisible (spectrum.detectionAudition());
    placement.chip().setPadding (28.0f, staple::tokens::footer::selectorPaddingRight);
    staple::setHelp (placement, parameters::helpOf (parameters::stereoPlacementId), "Stereo Placement");
    placement.setExplicitFocusOrder (++order);
    addChildComponent (placement);
    character.setExplicitFocusOrder (++order);
    addAndMakeVisible (character);
    for (auto& [tab, name, content] : tabs)
    {
        content.setExplicitFocusOrder (++order);
        addChildComponent (content);
        if (tab == DisplayTab::level)
        {
            line.setExplicitFocusOrder (++order);
            addChildComponent (line);
        }
    }
    inset.setExplicitFocusOrder (1);
    curve.addAndMakeVisible (inset);
    timing.setExplicitFocusOrder (2);
    curve.addAndMakeVisible (timing);
    curve.setInterceptsMouseClicks (false, true);
    curve.setFocusContainerType (juce::Component::FocusContainerType::none);
    show (processor.displayTab());
    tick (0.0);
}

Display::~Display() = default;

juce::Component& Display::tabContent (DisplayTab tab) { return tabs[rowOf (tab)].content; }

void Display::tick (double)
{
    if (const auto stereo = processor.isStereoPlacementAvailable(); placement.isVisible() != stereo)
    {
        placement.setVisible (stereo);
        resized();
    }
    if (! compact && processor.displayTab() != shown)
        show (processor.displayTab());
}

void Display::setCompact (bool enabled)
{
    // Keep Full's tab in the session while Compact follows the same live history.
    compact = enabled;
    views.setVisible (! compact);
    resized();
    show (compact ? DisplayTab::level : processor.displayTab());
}

void Display::show (DisplayTab tab)
{
    if (tab != shown) spectrum.letGoOfDetectionAudition();
    shown = tab;
    for (auto& [rowTab, name, content] : tabs)
        content.setVisible (rowTab == tab);
    if (onTabChanged) onTabChanged();
    line.setVisible (tab == DisplayTab::level);
    views.setChosen (static_cast<int> (rowOf (tab)));
    repaint();
}

void Display::paintOverChildren (juce::Graphics& g)
{
    if (! placement.isVisible()) return;
    using staple::Icon;
    auto& chip = placement.chip();
    const auto box = getLocalArea (&chip, chip.getLocalBounds()).toFloat();
    const auto glyph = box.withSizeKeepingCentre (18.0f, 18.0f).withX (box.getX() + 5.0f);
    const auto ink = staple::tokens::colour::text1;
    const auto mode = static_cast<StereoPlacement> (staple::choiceOf (parameters::parameterOf (processor.parameterState(), parameters::stereoPlacementId)));
    if (mode == StereoPlacement::DualMono)
    {
        staple::drawIcon (g, Icon::placementLeft, glyph.translated (-3.0f, 0.0f), ink);
        staple::drawIcon (g, Icon::placementRight, glyph.translated (3.0f, 0.0f), ink);
        return;
    }
    staple::drawIcon (g, Icon::placementStereo, glyph, ink.withMultipliedAlpha (mode == StereoPlacement::Stereo ? 1.0f : 0.3f));
    if (mode != StereoPlacement::Stereo)
        staple::drawIcon (g, mode == StereoPlacement::Mid ? Icon::placementMid : Icon::placementSide, glyph, ink);
}

void Display::resized()
{
    auto area = getLocalBounds();
    auto row = area.removeFromTop (staple::SegmentedSwitch::height);
    character.setBounds (row.removeFromRight (character.getIdealWidth()));
    if (placement.isVisible())
        placement.setBounds (row.removeFromRight (placement.getIdealWidth()));
    if (! compact)
    {
        views.setBounds (row.removeFromLeft (views.idealWidth()));
        row.removeFromLeft (16);
    }
    keySource.setBounds (row.removeFromLeft (keySource.getIdealWidth()));
    row.removeFromLeft (4);
    spectrum.detectionAudition().setBounds (row.removeFromLeft (24));
    area.removeFromTop (contentGap);
    // Spectrum has frequency labels all the way across its bottom edge. Keep the
    // plot and the interactive nodes together above the centre wheel's crest.
    const int crest = staple::ControlStrip::bulgeHeightFor (staple::tokens::knob::refined::wheelCompact);
    for (auto& [tab, name, content] : tabs)
        content.setBounds (area.withTrimmedBottom (crest));
    line.setBounds (level.getBounds());

    // The Transfer Curve square, as tall as the view lets it be, and the Timing Response beside it, centred together.
    const auto inside = curve.getLocalBounds();
    const int side = std::min (inside.getHeight(), juce::roundToInt ((inside.getWidth() - curveGap) / 2.8));
    const int timingWidth = std::min (inside.getWidth() - side - curveGap, juce::roundToInt (side * 1.8));
    const int left = inside.getX() + (inside.getWidth() - side - curveGap - timingWidth) / 2;
    const int top = inside.getY() + (inside.getHeight() - side) / 2;
    inset.setBounds (left, top, side, side);
    timing.setBounds (left + side + curveGap, top, timingWidth, side);
}

} // namespace comp1
