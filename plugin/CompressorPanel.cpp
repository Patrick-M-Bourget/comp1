#include "CompressorPanel.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace comp1
{
namespace
{
namespace colour = staple::tokens::colour;
}

CompressorPanel::CompressorPanel (PluginProcessor& p, LevelHistory& h)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p), history (h),
      slideOut (parameterRanges::threshold.low, parameterRanges::threshold.high, "Ratio", "Ratio", "Knee", "Knee"), follows ("Follow"),
      detectionLevel (plugkit::levelFloorDb)
{
    auto& state = processor.parameterState();
    const auto parameter = [&state] (const juce::String& id) -> juce::RangedAudioParameter& { return *state.getParameter (id); };
    auto& edits = processor.session().editHistory();

    // Threshold, over the Detection Level.
    auto& fader = slideOut.threshold();
    controls::describe (fader, parameter (parameters::thresholdId));
    fader.readLevel = [this] { return detectionLevel; };
    thresholdAttachment.emplace (fader, parameter (parameters::thresholdId), edits, [this] { processor.stopFollowingComp(); },
                                 [this]() -> std::optional<double> {
                                     return following() ? std::optional (processor.followedThresholdDb()) : std::nullopt;
                                 });
    history.subscribe (*this);

    // Ratio, on Comp Follow's terms, and Knee.
    auto& ratioParameter = parameter (parameters::ratioId);
    controls::showRangeOf (ratio(), ratioParameter);
    controls::describe (ratio(), ratioParameter);
    ratioAttachment.emplace (ratio(), ratioParameter, edits, [this] { processor.stopFollowingComp(); }, [this]() -> std::optional<double> {
        return following() ? std::optional (processor.followedRatio()) : std::nullopt;
    });
    // Knee on Ratio's ring (Pat, Dec 14), in the panel's one-knob layout; next after Ratio in Tab's order.
    slideOut.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    kneeRing = std::make_unique<staple::ParameterRing> (ratio(), parameter (parameters::kneeId));
    staple::setHelp (*kneeRing, parameters::helpOf (parameters::kneeId), "Knee");
    ratio().setLook (staple::Knob::Look::refined);
    ratio().setGlyph (staple::Icon::transients);
    kneeRing->setStyle (staple::ParameterRing::Style::hairline);
    slideOut.addRing (*kneeRing);
    slideOut.setAccentColour (colour::curveMain);

    // Detection Source: lit while External; a click switches it.
    source.setToggleable (true);
    source.setLitColour (colour::text1);
    source.setIconSize (14.0f);
    source.setTitle (parameter (parameters::detectionSourceId).getName (100));
    source.setTooltip ("Detection Source: lit while the sidechain drives it");
    sourceAttachment = std::make_unique<juce::ParameterAttachment> (parameter (parameters::detectionSourceId), [this] (float value) {
        source.setToggleState (value >= 0.5f, juce::dontSendNotification);
    });
    sourceAttachment->sendInitialUpdate();
    source.onClick = [this] {
        const bool external = ! source.getToggleState();
        sourceAttachment->setValueAsCompleteGesture (external ? 1.0f : 0.0f);
        source.setToggleState (external, juce::dontSendNotification);
    };

    // Detection Audition lasts while the button is held, by the mouse or by Space; it lights while it lasts.
    audition.setToggleable (true);
    audition.setIconSize (13.0f);
    audition.setTitle ("Detection Audition");
    audition.setTooltip ("Detection Audition: hold to hear what the detector hears");
    audition.setLitColour (colour::anSc);
    audition.setClickingTogglesState (false);
    audition.setWantsKeyboardFocus (true);
    audition.onStateChange = [this] {
        const bool down = audition.getState() == juce::Button::buttonDown;
        if (down == holdingAudition)
            return;
        holdingAudition = down;
        audition.setToggleState (down, juce::dontSendNotification);
        processor.setDetectionAudition (down);
    };

    // Follow (Comp Follow, its label short enough to draw whole across the column): on through followComp(), off through stopFollowingComp(), never written alone (ADR 0004).
    follows.setTitle (parameter (parameters::compFollowId).getName (100));
    follows.setClickingTogglesState (false);
    follows.onClick = [this] {
        if (following())
            processor.stopFollowingComp();
        else
            processor.followComp();
        tick (0.0);
    };

    // What each says in the help strip: its parameter's line.
    staple::setHelp (fader, parameters::helpOf (parameters::thresholdId), "Threshold");
    staple::setHelp (ratio(), parameters::helpOf (parameters::ratioId), "Ratio");
    staple::setHelp (source, parameters::helpOf (parameters::detectionSourceId), "Detection Source");
    staple::setHelp (audition, "Hold to hear what the detector hears.", "Detection Audition");
    staple::setHelp (follows, parameters::helpOf (parameters::compFollowId), "Comp Follow");
    slideOut.setIcons (&source, &audition);
    slideOut.setMiddle (&follows);
    tick (0.0);
}

CompressorPanel::~CompressorPanel()
{
    audition.onStateChange = nullptr;
    if (holdingAudition)
        processor.setDetectionAudition (false);
    history.unsubscribe (*this);
}

void CompressorPanel::letGoOfDetectionAudition()
{
    if (holdingAudition)
        audition.setState (juce::Button::buttonNormal);
}

void CompressorPanel::levelsRead (std::span<const LevelRecord> records)
{
    double loudest = plugkit::levelFloorDb;
    for (const auto& record : records)
        loudest = std::max (loudest, record.detectionLevelDb);
    detectionLevel = loudest;
}

bool CompressorPanel::following() const
{
    return parameters::isOn (*processor.parameterState().getRawParameterValue (parameters::compFollowId));
}

void CompressorPanel::tick (double)
{
    follows.setToggleState (following(), juce::dontSendNotification);
    // A restore, or the Detection section, may have let go of Detection Audition.
    if (holdingAudition && ! processor.detectionAudition())
        letGoOfDetectionAudition();
}

} // namespace comp1
