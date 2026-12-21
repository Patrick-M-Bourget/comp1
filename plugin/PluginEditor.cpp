#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "comp1", parameters::globalBypassId }), history (*this, p), displaySlot (p, history),
      outputMeter (p), main (p, history),
      gate (parameterRanges::threshold.low, parameterRanges::threshold.high, "Gate Attack", "ATK", "Gate Release", "REL"),
      footer (p, history), compactBody (p, history)
{
    editorTick().add (history);
    sections.setName ("Sections");
    // Behind the sections, painting only.
    sections.addAndMakeVisible (slab);
    // Tab's order within: the main panel, then Gate.
    int sectionOrder = 0;
    sections.addAndMakeVisible (main);
    main.setExplicitFocusOrder (++sectionOrder);
    sections.addAndMakeVisible (gateMenu);
    gateMenu.setExplicitFocusOrder (++sectionOrder);
    content().addChildComponent (gate);
    auto& enabled = *p.parameterState().getParameter (parameters::gateId);
    gateMenu.isOn = [&enabled] { return enabled.getValue() > 0.5f; };
    gateState = std::make_unique<juce::ParameterAttachment> (enabled, [this] (float) { gateMenu.repaint(); });
    auto parameter = [&p] (const juce::String& id) -> juce::RangedAudioParameter& { return *p.parameterState().getParameter (id); };
    using Binding = plugkit::ui::WetGateBinding;
    auto& edits = p.session().editHistory();
    gateBinding = std::make_unique<Binding> (gate, gatePower,
        Binding::Parameters { enabled, parameter (parameters::gateThresholdId), parameter (parameters::gateReleaseId),
                              nullptr, nullptr, &parameter (parameters::gateAttackId) }, edits);
    gateHold = std::make_unique<staple::ParameterRing> (gate.secondKnob(), parameter (parameters::gateHoldId));
    gatePosition = std::make_unique<staple::ChoiceChip> (parameter (parameters::gatePositionId), edits, staple::ChoiceChip::Config {});
    gateBinding->bindDynamics (*gateHold, gateRange, parameter (parameters::gateRangeId), *gatePosition, gatePower);
    Binding::attachTab (gateMenu, gate, [this] { return displaySlot.getBounds().reduced (layout::gap); });
    history.subscribe (*this);
    gate.threshold().readLevel = [this] { return gateLevel; };
    content().addChildComponent (inputMeter);
    content().addChildComponent (keyMeter);
    content().addChildComponent (inputLabel);
    displaySlot.onTabChanged = [this] { updateInputMeter(); };
    staple::setHelp (inputMeter, "Input peak before processing. Click to reset peak hold.", "Input");
    staple::setHelp (keyMeter, "Detector level after key filtering. Click to reset peak hold.", "Key");
    content().addAndMakeVisible (gainReduction);
    for (auto& [meter, label] : labelledMeters())
        content().addAndMakeVisible (*label);
    // Tab's order, after the header: the display's tabs, the Output Meter, then the sections in signal order. The Gain
    // Reduction meters are read, not operated: they are no stops.
    int order = firstFocusOrder;
    inputMeter.setExplicitFocusOrder (order);
    keyMeter.setExplicitFocusOrder (order++);
    for (juce::Component* child : std::initializer_list<juce::Component*> { &displaySlot, &outputMeter, &sections })
    {
        content().addAndMakeVisible (*child);
        child->setExplicitFocusOrder (order++);
    }
    // A UI Scale, or a view from the menu's View section (plugkit's, as in every plugin with a Compact view).
    footer.uiScaleMenu().onPicked = [this] (int) {
        applyUiScale();
        followView();
    };
    content().addChildComponent (compactBody);
    compactBody.setExplicitFocusOrder (order);
    // The footer's view icon (plugkit's ViewSwitch) has set the session's view, as the menu's View section
    // does.
    footer.views().onPicked = [this] {
        applyUiScale();
        followView();
    };
    // Along the bottom, last in Tab's order.
    open (footer);
    updateInputMeter();
    followView();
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

void PluginEditor::updateInputMeter()
{
    const bool detector = displaySlot.shownTab() == DisplayTab::spectrum;
    inputLabel.setText (detector ? "KEY" : "IN");
    inputLabel.setVisible (shown == View::expanded);
    inputMeter.setVisible (shown == View::expanded && ! detector);
    keyMeter.setVisible (shown == View::expanded && detector);
}

void PluginEditor::show (View view)
{
    shown = view;
    updateInputMeter();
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
        gateMenu.setOpen (false);
        displaySlot.spectrumDisplay().letGoOfDetectionAudition();

    }
}

void PluginEditor::applyViewWindow()
{
    const auto& [defaultSize, windowMinimum, maximum] = PluginProcessor::windowOf (shown);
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

void LevelHistory::finish (const char* message)
{
    capturing = false;
    elapsed = 0;
    result = message;
}

void LevelHistory::toggleLearn()
{
    if (capturing) return finish ("Cancelled. Threshold unchanged.");
    original = processor.heldSettings();
    rate = processor.preparedSampleRateHz();
    if (rate <= 0) return finish ("Start playback, then try Learn again.");
    if (original.globalBypass) return finish ("Turn on Comp1 before learning.");
    if (original.rangeDb <= 0) return finish ("Raise Max GR above zero before learning.");
    if (clean::playedCurveOf (original).inverseRatio >= 1)
        return finish ("Raise Ratio above 1:1 before learning.");
    processor.skipLevels();
    learner.reset (rate);
    elapsed = 0;
    capturing = true;
}

juce::String LevelHistory::learnHelp() const
{
    if (capturing)
        return learner.progress() == 0 ? "Play audio through the selected key. Click again to cancel."
                                       : "Listening for three seconds of signal. Click again to cancel.";
    if (result.isNotEmpty()) return result;
    return "Play a representative phrase. Learn sets a fixed threshold for about 3 dB of reduction and turns off Follow.";
}

void LevelHistory::tick (double seconds)
{
    elapsed += seconds;
    if (capturing)
    {
        if (rate != processor.preparedSampleRateHz() || original != processor.heldSettings())
            finish ("Settings changed. Start Learn again.");
        else if (elapsed >= 15)
            finish ("Not enough signal. Check playback and Key, then retry.");
    }
    else if (elapsed >= 5)
        result.clear();
    plugkit::ui::LevelHistory<LevelRecord>::tick (seconds);
}

void LevelHistory::observe (std::span<const LevelRecord> records)
{
    if (! capturing) return;
    for (const auto& record : records)
    {
        learner.push (record.detectionLevelDb, plugkit::runSamples);
        if (! learner.ready()) continue;
        finish (processor.learnThreshold (learner.levelDb())
                    ? "Threshold set. Drag the Level line to fine-tune. Select Follow to link threshold and ratio."
                    : "Could not set a useful threshold. Check Key and input level.");
        break;
    }
}

void PluginEditor::levelsRead (std::span<const LevelRecord> records)
{
    history.observe (records);
    gateLevel = plugkit::levelFloorDb;
    for (const auto& record : records)
        gateLevel = std::max (gateLevel, record.inputDb);
}

PluginEditor::~PluginEditor()
{
    gateMenu.setOpen (false);
    history.unsubscribe (*this);
    gateMenu.setOpener (nullptr);
}

static int curveHeight()
{
    return staple::ControlStrip::bulgeHeightFor (staple::tokens::knob::refined::wheelCompact);
}

std::array<std::pair<juce::Component*, MeterLabel*>, 2> PluginEditor::labelledMeters()
{
    return { { { &gainReduction, &reductionLabel }, { &outputMeter, &outputLabel } } };
}

int PluginEditor::slabHeight()
{
    // The wheel sits inside the crown. Only the side controls need to clear the shoulders.
    return 32 + main.idealHeight() + layout::gap;
}

int PluginEditor::extraMinimumHeight()
{
    if (bodyArea.isEmpty())
        return 0;
    // With Detection open the display ends where the slab's bell starts.
    const int displayAtMinimum = PluginProcessor::expandedWindow.minimum.y - chromeHeight - (slabHeight() - curveHeight());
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
    const int bell = curveHeight();
    const int height = slabHeight();

    const auto slabBounds = area.withHeight (height).withBottomY (area.getBottom());
    sections.setBounds (slabBounds);

    auto top = area.withBottom (slabBounds.getY() + bell);
    auto inputArea = top.removeFromLeft (layout::meterWidth);
    inputLabel.place (inputMeter, inputArea.withTrimmedBottom (bell + layout::gap));
    inputMeter.setBounds (inputMeter.getBounds().withTrimmedBottom (outputMeter.paddingBottom));
    keyMeter.setBounds (inputMeter.getBounds());
    top.removeFromLeft (layout::gap);
    auto meterArea = top.removeFromRight (metersWidth);
    meterArea.removeFromBottom (bell + layout::gap);
    top.removeFromRight (layout::gap);
    // Each meter's label on the line under it: the meters give up only that line.
    for (auto& [meter, label] : meters)
    {
        label->place (*meter, meterArea.removeFromLeft (layout::meterWidth));
        meterArea.removeFromLeft (layout::gap);
    }
    // Match the painted endpoints, allowing for the half labels at 0 and 24 dB.
    constexpr int halfLabel = GainReductionMeter::labelHeight / 2;
    gainReduction.setBounds (gainReduction.getBounds().withTrimmedTop (outputMeter.paddingTop - halfLabel)
                                                     .withTrimmedBottom (outputMeter.paddingBottom - halfLabel));
    // The scale occupies the left of the GR column. Centre its caption on the rail.
    const int railX = gainReduction.getX() + juce::roundToInt (gainReduction.barArea().getCentreX());
    reductionLabel.setBounds (reductionLabel.getBounds().withSizeKeepingCentre (reductionLabel.textWidth(), MeterLabel::lineHeight)
                                  .withCentre ({ railX, reductionLabel.getBounds().getCentreY() }));
    // The slab floats over the display: it comes after it among the content's children.
    displaySlot.setBounds (top);

    const auto bounds = sections.getLocalBounds();
    const int w = std::min (main.idealWidth(), bounds.getWidth());
    const int y = bounds.getBottom() - main.idealHeight() - layout::gap;
    main.setBounds (bounds.getCentreX() - w / 2, y, w, main.idealHeight());
    slab.setBounds (bounds);
    slab.setBulge (static_cast<float> (main.getX() + main.wheelCentreX()), staple::tokens::knob::refined::wheelCompact);
    const int tabWidth = gateMenu.idealWidth();
    const auto& attack = main.attackControl().knob();
    const auto face = sections.getLocalArea (&attack, attack.getLocalBounds());
    gateMenu.setBounds (face.getCentreX() - tabWidth / 2, bell + 2, tabWidth, staple::SectionTab::idealHeight());
    if (gate.isCard())
        gate.showAsCard (gateMenu, displaySlot.getBounds().reduced (layout::gap), &gateMenu);

}

} // namespace comp1
