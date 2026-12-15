#include "DetectionHandles.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>

namespace comp1
{

namespace
{
namespace knob = staple::tokens::knob;

// How far one wheel notch moves the Free band's Q, in its travel: as a knob's wheel.
constexpr double wheelStep = 0.05;

const char* nameOf (DetectionHandles::Band band)
{
    switch (band)
    {
        case DetectionHandles::Band::highPass: return "Detection High-Pass";
        case DetectionHandles::Band::freeBand: return "Detection Free Band";
        case DetectionHandles::Band::lowPass: return "Detection Low-Pass";
    }
    return "";
}

double plainOf (const juce::RangedAudioParameter& parameter) { return parameter.convertFrom0to1 (parameter.getValue()); }
} // namespace

DetectionHandles::DetectionHandles (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p),
      highPassOn (parameters::parameterOf (p.parameterState(), parameters::detectionHighPassOnId)),
      highPassFrequency (parameters::parameterOf (p.parameterState(), parameters::detectionHighPassFrequencyId)),
      lowPassOn (parameters::parameterOf (p.parameterState(), parameters::detectionLowPassOnId)),
      lowPassFrequency (parameters::parameterOf (p.parameterState(), parameters::detectionLowPassFrequencyId)),
      bandOn (parameters::parameterOf (p.parameterState(), parameters::detectionBandOnId)),
      bandFrequency (parameters::parameterOf (p.parameterState(), parameters::detectionBandFrequencyId)),
      bandGain (parameters::parameterOf (p.parameterState(), parameters::detectionBandGainId)),
      bandQ (parameters::parameterOf (p.parameterState(), parameters::detectionBandQId)), edits ([this] { endEdit(); })
{
    setName ("Detection handles");
    setAccessible (false);
    setWantsKeyboardFocus (false);
    // Only the handles take the mouse.
    setInterceptsMouseClicks (false, true);
    // The Free band last, over the high-pass and low-pass where they meet.
    for (const auto band : { Band::highPass, Band::lowPass, Band::freeBand })
    {
        auto& h = handles[static_cast<std::size_t> (band)];
        h = std::make_unique<staple::DragHandle> (static_cast<staple::DragHandle::Owner&> (*this), juce::String (nameOf (band)) + " handle", hitRadius,
                                                  band == Band::freeBand ? juce::MouseCursor::DraggingHandCursor
                                                                         : juce::MouseCursor::LeftRightResizeCursor);
        staple::setHelp (*h, band == Band::freeBand ? "Drag to move the detector's band and set its Gain; scroll for Q."
                             : band == Band::highPass ? "Drag right so the detector hears less bass, and pumps less."
                                                      : "Drag left so the detector hears fewer highs, and bright hits push it less.",
                         juce::String (nameOf (band)));
        addAndMakeVisible (*h);
    }
}

DetectionHandles::~DetectionHandles() { endEdit(); }

plugkit::ui::display::DisplayGeometry DetectionHandles::geometry() const
{
    return { .width = getWidth(), .height = getHeight(), .rangeDb = static_cast<int> (parameterRanges::detectionGain.high) };
}

DetectionHandles::Band DetectionHandles::whichIs (const staple::DragHandle& handle) const
{
    for (const auto band : { Band::highPass, Band::freeBand, Band::lowPass })
        if (handles[static_cast<std::size_t> (band)].get() == &handle)
            return band;
    return Band::freeBand;
}

juce::RangedAudioParameter& DetectionHandles::onOf (Band band) const
{
    return band == Band::highPass ? highPassOn : band == Band::lowPass ? lowPassOn : bandOn;
}

juce::RangedAudioParameter& DetectionHandles::frequencyOf (Band band) const
{
    return band == Band::highPass ? highPassFrequency : band == Band::lowPass ? lowPassFrequency : bandFrequency;
}

bool DetectionHandles::isOn (Band band) const { return onOf (band).getValue() >= 0.5f; }

void DetectionHandles::resized() { layOutHandles(); }

void DetectionHandles::layOutHandles()
{
    const auto shape = geometry();
    for (const auto band : { Band::highPass, Band::freeBand, Band::lowPass })
    {
        const float x = shape.xOf (plainOf (frequencyOf (band)));
        const float y = shape.yOf (band == Band::freeBand ? plainOf (bandGain) : 0.0);
        auto& h = *handles[static_cast<std::size_t> (band)];
        const auto reach = juce::roundToInt (std::max (hitRadius, staple::handles::paintedReach (radius * 1.375f)));
        h.setSize (2 * reach, 2 * reach);
        h.place ({ x, y });
    }
    const std::array<float, 8> now { highPassOn.getValue(), highPassFrequency.getValue(), lowPassOn.getValue(), lowPassFrequency.getValue(),
                                     bandOn.getValue(),     bandFrequency.getValue(),     bandGain.getValue(),   bandQ.getValue() };
    followed = now;
    for (auto& h : handles)
        h->repaint();
    repaint();
}

void DetectionHandles::tick (double)
{
    const std::array<float, 8> now { highPassOn.getValue(), highPassFrequency.getValue(), lowPassOn.getValue(), lowPassFrequency.getValue(),
                                     bandOn.getValue(),     bandFrequency.getValue(),     bandGain.getValue(),   bandQ.getValue() };
    if (now != followed)
        layOutHandles();
}

staple::handles::Look DetectionHandles::lookOf (const staple::DragHandle& handle) const
{
    const auto band = whichIs (handle);
    return { .radius = radius,
             .selected = drag.has_value() && drag->band == band,
             .hovered = handle.hovered,
             .alpha = isOn (band) ? 1.0f : staple::handles::offAlpha };
}

std::optional<DetectionHandles::Readout> DetectionHandles::readout() const
{
    std::optional<Band> shown;
    if (drag)
        shown = drag->band;
    else
        for (const auto band : { Band::highPass, Band::freeBand, Band::lowPass })
            if (handles[static_cast<std::size_t> (band)]->hovered)
                shown = band;
    if (! shown)
        return std::nullopt;
    const auto& h = *handles[static_cast<std::size_t> (*shown)];
    const auto valueOf = [] (const juce::RangedAudioParameter& parameter) { return controls::readoutValue (parameter, plainOf (parameter)); };
    juce::String value = valueOf (frequencyOf (*shown));
    if (*shown == Band::freeBand)
    {
        const bool q = drag ? drag->setting == Setting::q : h.altHeld;
        value = q ? "Q " + valueOf (bandQ) : value + "  " + valueOf (bandGain);
    }
    if (! isOn (*shown))
        value += "  (off)";
    return Readout { nameOf (*shown), value, *shown };
}

void DetectionHandles::paintOverChildren (juce::Graphics& g)
{
    if (const auto card = readout())
        staple::handles::paintReadout (g, centreOf (card->at), radius, static_cast<float> (getWidth()), card->title, card->value);
}

void DetectionHandles::beginEdit()
{
    if (std::exchange (editOpen, true))
        return;
    processor.session().editHistory().beginTransaction();
}

void DetectionHandles::endEdit()
{
    if (! std::exchange (editOpen, false))
        return;
    for (auto* parameter : gestures)
        parameter->endChangeGesture();
    gestures.clear();
    processor.session().editHistory().endTransaction();
}

void DetectionHandles::set (juce::RangedAudioParameter& parameter, double value)
{
    if (std::find (gestures.begin(), gestures.end(), &parameter) == gestures.end())
    {
        parameter.beginChangeGesture();
        gestures.push_back (&parameter);
    }
    const auto range = parameter.getNormalisableRange();
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (static_cast<float> (std::clamp (value, static_cast<double> (range.start), static_cast<double> (range.end)))));
}

void DetectionHandles::anchorAt (const juce::MouseEvent& e)
{
    drag->from = centreOf (drag->band);
    drag->fromQ = bandQ.getValue();
    drag->offset = e.getOffsetFromDragStart().toFloat();
}

void DetectionHandles::grab (staple::DragHandle& handle, const juce::MouseEvent& e)
{
    const auto band = whichIs (handle);
    drag = Drag { .band = band, .setting = band == Band::freeBand && e.mods.isAltDown() ? Setting::q : Setting::frequency };
    beginEdit();
    edits.grab (e.mods);
    anchorAt (e);
    repaint();
}

void DetectionHandles::dragTo (const juce::MouseEvent& e)
{
    if (! drag)
        return;
    // Shift or Alt pressed or let go mid-drag carries on from where the band is, at the new speed or setting.
    const auto settingNow = drag->band == Band::freeBand && e.mods.isAltDown() ? Setting::q : Setting::frequency;
    if (edits.shiftChanged (e.mods) || settingNow != drag->setting)
    {
        drag->setting = settingNow;
        anchorAt (e);
    }
    const auto speed = static_cast<float> (edits.dragSpeed());
    const auto moved = (e.getOffsetFromDragStart().toFloat() - drag->offset) * speed;
    const auto shape = geometry();
    if (drag->setting == Setting::q)
        set (bandQ, bandQ.convertFrom0to1 (static_cast<float> (std::clamp (drag->fromQ - moved.y / knob::dragPixels, 0.0, 1.0))));
    else
    {
        set (frequencyOf (drag->band), shape.frequencyAt (drag->from.x + moved.x));
        if (drag->band == Band::freeBand)
            set (bandGain, shape.dbAt (drag->from.y + moved.y));
    }
    layOutHandles();
}

void DetectionHandles::letGo()
{
    if (! drag)
        return;
    drag.reset();
    edits.letGo();
    repaint();
}

void DetectionHandles::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (e.originalComponent != handles[static_cast<std::size_t> (Band::freeBand)].get() || drag || juce::exactlyEqual (wheel.deltaY, 0.0f))
    {
        Component::mouseWheelMove (e, wheel);
        return;
    }
    // One undo step for each move.
    beginEdit();
    const double by = (wheel.deltaY > 0.0f ? 1.0 : -1.0) * wheelStep * (e.mods.isShiftDown() ? knob::dragPixels / knob::fineDragPixels : 1.0);
    set (bandQ, bandQ.convertFrom0to1 (static_cast<float> (std::clamp (bandQ.getValue() + by, 0.0, 1.0))));
    endEdit();
    layOutHandles();
}

} // namespace comp1
