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

namespace
{
namespace colour = staple::tokens::colour;

} // namespace

Display::Display (PluginProcessor& p, LevelHistory& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p), levels (history), level (makeLevelGraph (history, p)),
      line (parameters::parameterOf (p.parameterState(), parameters::thresholdId), LevelGraph::scaleDb, plugkit::ui::ThresholdLine::Attach::byOwner),
      inset (p, history), timing (p), spectrum (p), views ("Display", { tabs[0].name, tabs[1].name, tabs[2].name }, [this] (int index) {
          const auto tab = displayTabs[static_cast<std::size_t> (index)].tab;
          processor.setDisplayTab (tab);
          show (tab);
      })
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
                            [this] { processor.stopFollowingComp(); }, [this]() -> std::optional<double> {
                                if (processor.autoThresholdOn())
                                    return processor.effectiveThresholdDb();
                                if (parameters::isOn (*processor.parameterState().getRawParameterValue (parameters::compFollowId)))
                                    return processor.followedThresholdDb();
                                return std::nullopt;
                            });
    // Tab's order: the switch, then the chosen view's controls.
    int order = 0;
    views.setExplicitFocusOrder (++order);
    addAndMakeVisible (views);
    spectrum.detectionAudition().setExplicitFocusOrder (++order);
    addAndMakeVisible (spectrum.detectionAudition());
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
    levels.subscribe (*this);
    show (processor.displayTab());
    tick (0.0);
}

Display::~Display() { levels.unsubscribe (*this); }

juce::Component& Display::tabContent (DisplayTab tab) { return tabs[rowOf (tab)].content; }

void Display::levelsRead (std::span<const LevelRecord> records)
{
    for (const auto& record : records)
    {
        limitingRead = limitingRead || record.limiterGainReductionDb > stateThresholdDb;
    }
}

void Display::tick (double seconds)
{
    if (! compact && processor.displayTab() != shown)
        show (processor.displayTab());

    auto& state_ = processor.parameterState();
    sinceLimiting = limitingRead ? 0.0 : sinceLimiting + seconds;
    limitingRead = false;
    const bool nowLimiting = sinceLimiting <= stateHoldSeconds;
    const bool bypassed = parameters::inGlobalBypass (state_);
    auto& style = parameters::parameterOf (state_, parameters::styleId);
    const auto styleNow = style.getText (style.getValue(), 64);
    const bool limiterNow = parameters::isOn (*state_.getRawParameterValue (parameters::limiterId));
    const bool lit = limiterNow && nowLimiting && ! bypassed;
    const bool gateNow = parameters::isOn (*state_.getRawParameterValue (parameters::gateId));
    const double gateDb = state_.getRawParameterValue (parameters::gateThresholdId)->load();
    if (styleNow != styleName || limiterNow != limiterOn || lit != limiting)
    {
        styleName = styleNow;
        limiterOn = limiterNow;
        limiting = lit;
        repaint (topRow().toNearestInt().expanded (4));
    }
    if (gateNow != gateOn || ! juce::exactlyEqual (gateDb, gateThresholdDb))
    {
        gateOn = gateNow;
        gateThresholdDb = gateDb;
        repaint (level.getBounds());
    }
}

void Display::setCompact (bool enabled)
{
    // Keep Full's tab in the session while Compact follows the same live history.
    compact = enabled;
    views.setVisible (! compact);
    spectrum.detectionAudition().setVisible (! compact);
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

juce::Rectangle<float> Display::topRow() const
{
    return getLocalBounds().toFloat().removeFromTop (static_cast<float> (staple::SegmentedSwitch::height));
}

juce::Rectangle<float> Display::limitArea() const
{
    const float styleWidth = static_cast<float> (staple::textWidth (staple::capsLabelFont(), styleName.toUpperCase()));
    return topRow().withTrimmedRight (static_cast<float> (cornerRight) + styleWidth + static_cast<float> (switchGap)).removeFromRight (static_cast<float> (limitWidth));
}

void Display::paintOverChildren (juce::Graphics& g)
{

    g.setFont (staple::capsLabelFont());
    g.setColour (colour::text3);
    g.drawText (styleName.toUpperCase(), topRow().withTrimmedRight (static_cast<float> (cornerRight)), juce::Justification::centredRight, false);
    if (limiterOn)
        staple::paintStateLight (g, limitArea(), limiting ? colour::dynRange : colour::text3.withAlpha (0.35f), "Limit");

    if (shown == DisplayTab::level && gateOn && gateThresholdDb > -LevelGraph::scaleDb)
    {
        // The Gate Threshold on the graph's scale: a dashed dyn-range line, captioned at its right.
        const auto graph = level.getBounds().toFloat();
        const float y = graph.getY() + static_cast<float> (-gateThresholdDb / LevelGraph::scaleDb) * graph.getHeight();
        const float dashes[] { 5.0f, 4.0f };
        g.setColour (colour::dynRange.withAlpha (0.7f));
        g.drawDashedLine ({ graph.getX(), y, graph.getRight(), y }, dashes, 2, 1.0f);
        const auto caption = "GATE " + plugkit::ui::valueText::signedDb (gateThresholdDb);
        g.setFont (staple::capsLabelFont());
        g.drawText (caption, juce::Rectangle<float> (graph.getRight() - 260.0f, y - 18.0f, 200.0f, 16.0f), juce::Justification::centredRight, false);
    }
}

void Display::resized()
{
    auto area = getLocalBounds();
    auto row = area.removeFromTop (staple::SegmentedSwitch::height);
    views.setBounds (row.removeFromLeft (views.idealWidth()));
    row.removeFromLeft (8);
    spectrum.detectionAudition().setBounds (row.removeFromLeft (24));
    area.removeFromTop (contentGap);
    // Spectrum has frequency labels all the way across its bottom edge. Keep the
    // plot and the interactive nodes together above the centre wheel's crest.
    const int crest = staple::ControlStrip::bulgeHeightFor (staple::tokens::knob::refined::wheelCompact);
    for (auto& [tab, name, content] : tabs)
        content.setBounds (tab == DisplayTab::spectrum ? area.withTrimmedBottom (crest) : area);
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
