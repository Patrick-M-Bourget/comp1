#include "TransferCurveInset.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{

namespace
{
namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace knob = staple::tokens::knob;
} // namespace

TransferCurveInset::TransferCurveInset (PluginProcessor& p, LevelHistory& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p),
      threshold (parameters::parameterOf (p.parameterState(), parameters::thresholdId)),
      ratio (parameters::parameterOf (p.parameterState(), parameters::ratioId)),
      knee (parameters::parameterOf (p.parameterState(), parameters::kneeId)), curve (makeTransferCurveGraph (p, history)),
      bypassFade (p.parameterState())
{
    setName ("Transfer Curve inset");
    setTitle ("Transfer Curve inset");
    setWantsKeyboardFocus (true);
    setRepaintsOnMouseActivity (false);
    // Only the handles take the mouse.
    setInterceptsMouseClicks (false, true);
    curve.setAccessible (false);
    addAndMakeVisible (curve);
    // The Threshold handle last, over the Ratio handle and the Knee marks.
    for (const auto which : { InsetHandle::ratio, InsetHandle::kneeLow, InsetHandle::kneeHigh, InsetHandle::threshold })
    {
        auto& h = handleComponents[static_cast<std::size_t> (which)];
        const auto name = which == InsetHandle::threshold ? "Threshold handle"
                          : which == InsetHandle::ratio   ? "Ratio handle"
                          : which == InsetHandle::kneeLow ? "Knee low mark"
                                                          : "Knee high mark";
        h = std::make_unique<staple::DragHandle> (static_cast<staple::DragHandle::Owner&> (*this), name,
                                                  isKneeMark (which) ? insets::kneeMarkHitRadius : insets::handleHitRadius,
                                                  which == InsetHandle::ratio ? juce::MouseCursor::UpDownResizeCursor
                                                                              : juce::MouseCursor::LeftRightResizeCursor);
        addChildComponent (*h);
        h->setVisible (! isKneeMark (which));
    }

    auto& editHistory = processor.session().editHistory();
    controls::showRangeOf (thresholdValue, threshold);
    controls::showRangeOf (ratioValue, ratio);
    controls::showRangeOf (kneeValue, knee);
    thresholdAttachment.emplace (thresholdValue, threshold, editHistory, [this] { if (processor.autoThresholdOn()) processor.setAutoThreshold (false); }, [this]() -> std::optional<double> {
        if (processor.autoThresholdOn()) return processor.effectiveThresholdDb();
        return std::nullopt;
    });
    ratioAttachment.emplace (ratioValue, ratio, editHistory, [] {});
    kneeAttachment = std::make_unique<juce::SliderParameterAttachment> (knee, kneeValue);
    setSize (insets::side, insets::side);
}

TransferCurveInset::~TransferCurveInset() { endEdit(); }

juce::Component& TransferCurveInset::handle (InsetHandle which) { return *handleComponents[static_cast<std::size_t> (which)]; }

juce::Point<float> TransferCurveInset::handleCentre (InsetHandle which) const
{
    return handleComponents[static_cast<std::size_t> (which)]->centre;
}

InsetHandle TransferCurveInset::whichIs (const staple::DragHandle& handle) const
{
    for (const auto which : { InsetHandle::threshold, InsetHandle::ratio, InsetHandle::kneeLow, InsetHandle::kneeHigh })
        if (&handle == handleComponents[static_cast<std::size_t> (which)].get())
            return which;
    return InsetHandle::threshold;
}

staple::handles::Look TransferCurveInset::lookOf (const staple::DragHandle& handle) const { return lookOf (whichIs (handle)); }

staple::handles::Look TransferCurveInset::lookOf (InsetHandle which) const
{
    return { .radius = isKneeMark (which) ? insets::kneeMarkRadius : insets::handleRadius,
             .selected = drag.has_value() && drag->grabbed == which,
             .hovered = handleComponents[static_cast<std::size_t> (which)]->hovered,
             .alpha = bypassFade.dim (1.0f) };
}

std::optional<TransferCurveInset::Readout> TransferCurveInset::readout() const
{
    if (showsKnee())
        // Unsigned, a width, as the Transfer Curve Graph reads it, to the knob's two decimals.
        return Readout { "Knee", plugkit::ui::valueText::signedDb (kneeValue.getValue(), { .decimals = 2, .plus = false }), InsetHandle::threshold };
    if (! drag)
        return std::nullopt;
    if (drag->setting == DragSetting::threshold)
        return Readout { "Threshold", controls::spokenValue (threshold, thresholdValue.getValue()), InsetHandle::threshold };
    return Readout { "Ratio", controls::spokenValue (ratio, ratioValue.getValue()), InsetHandle::ratio };
}

bool TransferCurveInset::showsKnee() const
{
    if (drag)
        return drag->setting == DragSetting::knee;
    const auto& h = *handleComponents[static_cast<std::size_t> (InsetHandle::threshold)];
    const auto markHovered = [this] (InsetHandle which) {
        const auto& mark = *handleComponents[static_cast<std::size_t> (which)];
        return mark.isVisible() && mark.hovered;
    };
    return (h.hovered && h.altHeld) || markHovered (InsetHandle::kneeLow) || markHovered (InsetHandle::kneeHigh);
}

std::optional<juce::Rectangle<float>> TransferCurveInset::kneeShading() const
{
    if (! showsKnee())
        return std::nullopt;
    // From the curve the handles sit on, so the region moves with them.
    const auto played = processor.playedCurve();
    const auto x = [&] (double inputDb) { return curve.pointAt (std::clamp (inputDb, -TransferCurveGraph::scaleDb, 0.0), 0.0).x; };
    const float left = x (played.thresholdDb - played.kneeDb / 2.0), right = x (played.thresholdDb + played.kneeDb / 2.0);
    return juce::Rectangle<float> (left, 0.0f, right - left, static_cast<float> (curve.getHeight())) + curve.getPosition().toFloat();
}

void TransferCurveInset::kneeCueChanged()
{
    auto& h = *handleComponents[static_cast<std::size_t> (InsetHandle::threshold)];
    // The Knee drag is vertical.
    const bool altOnThreshold = showsKnee() && (drag ? drag->grabbed == InsetHandle::threshold : h.hovered);
    h.setMouseCursor (altOnThreshold ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
    h.updateMouseCursor();
    drawnKneeCue = kneeCue();
    repaint();
}

TransferCurveInset::KneeCue TransferCurveInset::kneeCue() const
{
    if (! showsKnee())
        return {};
    const auto card = readout();
    return { .shading = kneeShading(), .cardAt = handleCentre (card->at), .card = card->value };
}

void TransferCurveInset::resized()
{
    curve.setBounds (getLocalBounds().reduced (insets::padding));
    layOutHandles();
}

void TransferCurveInset::layOutHandles()
{
    const auto played = processor.playedCurve();
    const auto at = [&] (double inputDb) {
        return curve.getPosition().toFloat() + curve.pointAt (inputDb, inputDb - clean::gainReduction (inputDb, played));
    };
    handleComponents[static_cast<std::size_t> (InsetHandle::threshold)]->place (at (played.thresholdDb));
    handleComponents[static_cast<std::size_t> (InsetHandle::ratio)]->place (at (0.0));
    // The Knee marks, on the graph: shown while the knee is wider than none.
    const auto onGraph = [] (double inputDb) { return std::clamp (inputDb, -TransferCurveGraph::scaleDb, 0.0); };
    const bool soft = played.kneeDb > 0.0;
    for (const auto which : { InsetHandle::kneeLow, InsetHandle::kneeHigh })
    {
        auto& mark = *handleComponents[static_cast<std::size_t> (which)];
        const double sign = which == InsetHandle::kneeLow ? -1.0 : 1.0;
        mark.place (at (onGraph (played.thresholdDb + sign * played.kneeDb / 2.0)));
        if (mark.isVisible() != soft && ! (drag && drag->grabbed == which))
            mark.setVisible (soft);
    }
}

void TransferCurveInset::paint (juce::Graphics& g)
{
    g.setColour (colour::raised);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), size::r3);
    // Under the graph, which paints no background: the curve draws over it.
    if (const auto shading = kneeShading())
    {
        const auto ink = staple::LookAndFeel::accent (curve, colour::curveMain);
        g.setColour (ink.withAlpha (colour::curveMainHalo.getFloatAlpha() * bypassFade.dim (1.0f)));
        g.fillRect (*shading);
    }
}

void TransferCurveInset::paintOverChildren (juce::Graphics& g)
{
    if (const auto card = readout())
        staple::handles::paintReadout (g, handleCentre (card->at), insets::handleRadius, static_cast<float> (getWidth()), card->title, card->value);
}

void TransferCurveInset::beginEdit (bool editThreshold)
{
    // Editing Ratio alone must leave Auto Threshold tracking.
    if (editThreshold && ! thresholdEdit)
        thresholdEdit.emplace (thresholdValue);
    if (! editThreshold && ! ratioEdit)
        ratioEdit.emplace (ratioValue);
}

void TransferCurveInset::beginKneeEdit()
{
    if (! kneeEdit.has_value())
        kneeEdit.emplace (kneeValue);
}

void TransferCurveInset::endEdit()
{
    kneeEdit.reset();
    ratioEdit.reset();
    thresholdEdit.reset();
}

void TransferCurveInset::setThreshold (double db)
{
    const auto range = parameterRanges::threshold;
    thresholdValue.setValue (std::clamp (db, range.low, range.high), juce::sendNotificationSync);
    layOutHandles();
}

double TransferCurveInset::ratioTravel() const { return ratio.convertTo0to1 (static_cast<float> (ratioValue.getValue())); }

void TransferCurveInset::setRatioTravel (double travel)
{
    ratioValue.setValue (ratio.convertFrom0to1 (static_cast<float> (std::clamp (travel, 0.0, 1.0))), juce::sendNotificationSync);
    layOutHandles();
}

double TransferCurveInset::kneeTravel() const { return knee.convertTo0to1 (static_cast<float> (kneeValue.getValue())); }

void TransferCurveInset::setKneeTravel (double travel)
{
    kneeValue.setValue (knee.convertFrom0to1 (static_cast<float> (std::clamp (travel, 0.0, 1.0))), juce::sendNotificationSync);
    layOutHandles();
    repaint();
}

void TransferCurveInset::setKneeDb (double db)
{
    const auto range = knee.getNormalisableRange();
    kneeValue.setValue (std::clamp (db, static_cast<double> (range.start), static_cast<double> (range.end)), juce::sendNotificationSync);
    layOutHandles();
    repaint();
}

TransferCurveInset::DragSetting TransferCurveInset::settingOf (InsetHandle which, const juce::ModifierKeys& mods)
{
    if (which == InsetHandle::ratio)
        return DragSetting::ratio;
    if (isKneeMark (which))
        return DragSetting::knee;
    return mods.isAltDown() ? DragSetting::knee : DragSetting::threshold;
}

void TransferCurveInset::anchorAt (const juce::MouseEvent& e)
{
    // Capture the live threshold before anchoring its drag.
    switch (drag->setting)
    {
        case DragSetting::threshold:
            beginEdit (true);
            drag->from = thresholdValue.getValue();
            break;
        case DragSetting::ratio:
            beginEdit (false);
            drag->from = ratioTravel();
            break;
        case DragSetting::knee:
            beginKneeEdit();
            // In dB from a mark, which drags across at the input axis's scale; in its travel from Alt on Threshold.
            drag->from = isKneeMark (drag->grabbed) ? kneeValue.getValue() : kneeTravel();
            break;
    }
    drag->offset = e.getOffsetFromDragStart().toFloat();
}

void TransferCurveInset::grab (staple::DragHandle& handle, const juce::MouseEvent& e)
{
    drag = Drag { .grabbed = whichIs (handle), .setting = settingOf (whichIs (handle), e.mods) };
    edits.grab (e.mods);
    anchorAt (e);
    layOutHandles();
    kneeCueChanged();
}

void TransferCurveInset::dragTo (const juce::MouseEvent& e)
{
    if (! drag)
        return;
    // Shift or Alt pressed or let go mid-drag carries on from where the settings are, at the new speed or setting.
    const auto settingNow = settingOf (drag->grabbed, e.mods);
    if (edits.shiftChanged (e.mods) || settingNow != drag->setting)
    {
        const bool cueChanged = settingNow != drag->setting;
        drag->setting = settingNow;
        anchorAt (e);
        if (cueChanged)
            kneeCueChanged();
    }
    const double speed = edits.dragSpeed();
    const auto moved = (e.getOffsetFromDragStart().toFloat() - drag->offset);
    switch (drag->setting)
    {
        case DragSetting::threshold:
            setThreshold (drag->from + moved.x * TransferCurveGraph::scaleDb / std::max (1, curve.getWidth()) * speed);
            break;
        case DragSetting::ratio:
            setRatioTravel (drag->from + moved.y / knob::dragPixels * speed);
            break;
        case DragSetting::knee:
            if (isKneeMark (drag->grabbed))
            {
                // Each end moves at the input axis's scale, so the width moves twice as far; away from Threshold widens.
                const double sign = drag->grabbed == InsetHandle::kneeLow ? -1.0 : 1.0;
                const double dbPerPixel = TransferCurveGraph::scaleDb / std::max (1, curve.getWidth());
                setKneeDb (drag->from + 2.0 * sign * moved.x * dbPerPixel * speed);
            }
            else
                setKneeTravel (drag->from - moved.y / knob::dragPixels * speed);
            break;
    }
    repaint();
}

void TransferCurveInset::letGo()
{
    if (! drag)
        return;
    drag.reset();
    edits.letGo();
    kneeCueChanged();
}

bool TransferCurveInset::keyPressed (const juce::KeyPress& key)
{
    const auto arrow = InsetEdit::arrowOf (key);
    if (! arrow)
        return false;
    const bool kneeKey = ! arrow->horizontal && key.getModifiers().isAltDown();
    // Right raises Threshold, up raises Ratio and up widens Knee, as the knobs' arrows do.
    const double by = arrow->direction * arrow->step;
    if (kneeKey)
        beginKneeEdit();
    else
        beginEdit (arrow->horizontal);
    edits.keyHeld();
    if (kneeKey)
        setKneeTravel (kneeTravel() + by);
    else if (arrow->horizontal)
    {
        const double travel = threshold.convertTo0to1 (static_cast<float> (thresholdValue.getValue())) + by;
        setThreshold (threshold.convertFrom0to1 (static_cast<float> (std::clamp (travel, 0.0, 1.0))));
    }
    else
        setRatioTravel (ratioTravel() + by);
    return true;
}

bool TransferCurveInset::keyStateChanged (bool isKeyDown)
{
    edits.keyStateChanged (isKeyDown);
    return false;
}

void TransferCurveInset::focusLost (FocusChangeType) { edits.focusLost(); }

void TransferCurveInset::tick (double seconds)
{
    thresholdAttachment->show();
    ratioAttachment->show();
    layOutHandles();
    if (bypassFade.step (seconds))
        for (auto& h : handleComponents)
            h->repaint();
    if (auto cue = kneeCue(); cue != drawnKneeCue)
    {
        drawnKneeCue = std::move (cue);
        repaint();
    }
    edits.announce (*this, valueText());
}

std::unique_ptr<juce::AccessibilityHandler> TransferCurveInset::createAccessibilityHandler()
{
    return plugkit::ui::accessibility::handler (*this, juce::AccessibilityRole::slider, [this] { return valueText(); });
}

} // namespace comp1
