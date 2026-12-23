#include "MainPanel.h"
#include "plugkit/ui/CompressorControls.h"
#include "plugkit/ui/staple/controls/Wheel.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include "Controls.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/controls/MainPanelRow.h"

#include <algorithm>

namespace comp1
{

namespace
{
namespace colours = staple::tokens::colour;
namespace sizes = plugkit::ui::compressor;

} // namespace

MainPanel::MainPanel (PluginProcessor& p, LevelHistory& history, bool small)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p), compact (small),
      comp ("Threshold", parameters::helpOf (parameters::thresholdId), staple::tokens::knob::refined::wheelCompact),
      attack ("Attack", parameters::helpOf (parameters::attackId), sizes::plainDiameter),
      release ("Release", parameters::helpOf (parameters::releaseId), sizes::ringDiameter),
      ratio ("Ratio", parameters::helpOf (parameters::ratioId), sizes::ringDiameter),
      colour ("Colour", "Drag to adjust harmonics and turn Colour on. Click the centre or press Space to toggle. Press F2 to type.", sizes::plainDiameter),
      reduction (comp.knob(), reductionScale, history, LevelRing::gainReduction()),
      ratioAttachment (parameter (parameters::ratioId), ratio.knob()),
      releaseAttachment (parameter (parameters::releaseId), release.knob()),
      autoReleaseAttachment (parameter (parameters::autoReleaseId), autoRelease)
{
    setName (compact ? "Compact Panel" : "Main Panel");
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (heroes);

    if (! compact)
    {
        attackAttachment.emplace (parameter (parameters::attackId), attack.knob());
        colourAttachment.emplace (parameter (parameters::colourId), colour.knob());
        colourPower = staple::attachPowerToggle (colour.knob(), parameter (parameters::colourEnabledId));
        colourPower->activateOnEdit (colour.knob());
        staple::useUnitEntry (colour.knob(), "%");
    }
    auto& target = parameter (parameters::thresholdId);
    controls::showRangeOf (comp.knob(), target);
    for (auto [hero, id] : { std::pair { &comp, parameters::thresholdId }, std::pair { &attack, parameters::attackId },
                             std::pair { &ratio, parameters::ratioId }, std::pair { &colour, parameters::colourId },
                             std::pair { &release, parameters::releaseId } })
    {
        auto& knobParameter = parameter (id);
        controls::describe (hero->knob(), knobParameter);
        hero->knob().setName (knobParameter.getName (100));
        hero->knob().setLook (staple::Knob::Look::refined);
    }
    colour.knob().spokenValue = [this] (double amount) {
        auto value = plugkit::ui::valueText::percent (amount);
        return colour.knob().isPowerOn() ? value : "Off  " + value;
    };
    attack.knob().setGlyph (staple::Icon::attack);
    release.knob().setGlyph (staple::Icon::release);
    ratio.knob().setNumericFace (plugkit::ui::valueText::ratio);
    knee = std::make_unique<staple::ParameterRing> (ratio.knob(), parameter (parameters::kneeId));
    knee->setStyle (staple::ParameterRing::Style::hairline);
    staple::setHelp (*knee, parameters::helpOf (parameters::kneeId), "Knee");
    ratio.addRing (*knee);
    comp.knob().setRing (&reduction.handler());
    threshold.emplace (comp.knob(), target, p.session().editHistory(),
        [&p] { if (p.autoThresholdOn()) p.setAutoThreshold (false); },
        [&p]() -> std::optional<double> {
            if (p.autoThresholdOn()) return p.effectiveThresholdDb();
            return std::nullopt;
        });
    thresholdChanged.emplace (target, [this] (float) { threshold->show(); });
    comp.knob().paintFaceContent = [this] (juce::Graphics& g, juce::Rectangle<float> face, juce::Colour ink) {
        staple::paintWheelReadout (g, face.getCentre(), comp.knob().getDiameter(), ink,
                                    plugkit::ui::valueText::signedDb (comp.knob().getValue()), {});
    };
    learn.emplace (comp.knob(), history, p);
    comp.setTopIcons ({ &learn->automatic, &learn->button });

    // Release's ring is Hold, and Auto Release sits at its upper right.
    autoRelease.setClickingTogglesState (true);
    autoRelease.setLitColour (colours::curveMain);
    autoRelease.setIconSize (13.0f);
    autoRelease.setTitle (parameter (parameters::autoReleaseId).getName (100));
    staple::setHelp (autoRelease, parameters::helpOf (parameters::autoReleaseId), "Auto Release");
    release.setTopIcons ({ &autoRelease });
    hold = std::make_unique<staple::ParameterRing> (release.knob(), parameter (parameters::holdId));
    staple::setHelp (*hold, parameters::helpOf (parameters::holdId), "Hold");
    hold->setStyle (staple::ParameterRing::Style::hairline);
    release.addRing (*hold);

    if (compact)
    {
        heroes.add (ratio);
        heroes.add (comp);
        heroes.add (release);
    }
    else
    {
        heroes.add (attack);
        heroes.add (release);
        heroes.add (comp);
        heroes.add (ratio);
        heroes.add (colour);
    }
}

MainPanel::~MainPanel() { comp.knob().setRing (nullptr); }

juce::RangedAudioParameter& MainPanel::parameter (const juce::String& id) { return parameters::parameterOf (processor.parameterState(), id); }

int MainPanel::idealWidth() const
{
    return heroes.idealWidth() + (compact ? 2 : 4) * staple::mainPanel::wheelExtraGap;
}

} // namespace comp1
