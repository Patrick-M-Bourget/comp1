#include "MainPanel.h"
#include "plugkit/ui/CompressorControls.h"
#include "plugkit/ui/staple/controls/Wheel.h"

#include "Controls.h"
#include "Sections.h"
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

bool isOn (PluginProcessor& processor, const juce::String& id)
{
    return parameters::isOn (*processor.parameterState().getRawParameterValue (id));
}
} // namespace

MainPanel::MainPanel (PluginProcessor& p, LevelHistory& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      comp ("Comp", parameters::helpOf (parameters::compId), staple::tokens::knob::refined::wheelCompact),
      attack ("Attack", parameters::helpOf (parameters::attackId), sizes::plainDiameter),
      release ("Release", parameters::helpOf (parameters::releaseId), sizes::ringDiameter),
      ratio ("Ratio", parameters::helpOf (parameters::ratioId), sizes::ringDiameter),
      attackAttachment (parameter (parameters::attackId), attack.knob()),
      releaseAttachment (parameter (parameters::releaseId), release.knob()),
      autoReleaseAttachment (parameter (parameters::autoReleaseId), autoRelease),
      drive (parameter (parameters::driveId), "Drive", sizes::ringDiameter,
             [this] (double plain) { return controls::readoutValue (parameter (parameters::driveId), plain); }, parameters::helpOf (parameters::driveId)),
      saturation (parameter (parameters::saturationId).getName (100), staple::Icon::power),
      saturationAttachment (parameter (parameters::saturationId), saturation)
{
    setName ("Main Panel");
    // The row only places its controls; a click between them reaches the slab and the display under it.
    setInterceptsMouseClicks (false, true);

    // The main knobs carry their parameters' names, as a screen reader and a test find them, read and take typed values in
    // comp1's units, and show their values in the readout look (controls::readoutValue).
    auto& ratioParam = parameter (parameters::ratioId);
    controls::showRangeOf (ratio.knob(), ratioParam);
    controls::describe (ratio.knob(), ratioParam);
    ratioAttachment.emplace (ratio.knob(), ratioParam, p.session().editHistory(), [this] { processor.stopFollowingComp(); },
                             [this]() -> std::optional<double> {
                                 return following() ? std::optional (processor.followedRatio()) : std::nullopt;
                             });
    for (auto [hero, id] : { std::pair { &comp, parameters::compId }, std::pair { &attack, parameters::attackId },
                             std::pair { &release, parameters::releaseId } })
    {
        auto& knobParameter = parameter (id);
        controls::describe (hero->knob(), knobParameter);
        hero->knob().setName (knobParameter.getName (100));
    }

    for (auto* hero : { &comp, &attack, &release })
        hero->knob().setLook (staple::Knob::Look::refined);
    attack.knob().setGlyph (staple::Icon::attack);
    release.knob().setGlyph (staple::Icon::release);
    ratio.knob().setLook (staple::Knob::Look::refined);
    ratio.knob().setNumericFace (plugkit::ui::valueText::ratio);
    knee = std::make_unique<staple::ParameterRing> (ratio.knob(), parameter (parameters::kneeId));
    knee->setStyle (staple::ParameterRing::Style::hairline);
    staple::setHelp (*knee, parameters::helpOf (parameters::kneeId), "Knee");
    ratio.addRing (*knee);
    range = std::make_unique<staple::ParameterRing> (comp.knob(), parameter (parameters::rangeId));
    controls::describe (*range, parameter (parameters::rangeId));
    range->setTitle ("Max GR");
    range->setName ("Max GR");
    range->setStyle (staple::ParameterRing::Style::hairline);
    staple::setHelp (*range, "Limit the maximum gain reduction in dB. Zero prevents compression.", "Max GR");
    comp.addRing (*range);
    drive.setLook (staple::Knob::Look::refined, staple::Icon::clip);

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

    heroes.add (attack);
    heroes.add (release);
    heroes.add (comp);
    bindWheel();
    plugkit::ui::compressor::configureCompFace (comp.knob(), [this] { return following(); }, parameter (parameters::thresholdId));
    learn.emplace (comp.knob(), history, p);
    // Parameter notifications can arrive between a style change and the next editor frame.
    followChanged.emplace (parameters::parameterOf (p.parameterState(), parameters::compFollowId), [this] (float) {
        bindCompWheel (comp.knob(), processor, compAttachment, followingShown);
    });
    thresholdChanged.emplace (parameters::parameterOf (p.parameterState(), parameters::thresholdId), [this] (float) {
        if (compAttachment) compAttachment->show();
    });
    comp.setTopIcons ({ &learn->automatic, &learn->button });

    drive.off = [this] { return ! isOn (processor, parameters::saturationId); };
    // Colour shapes the compressor independently, so only disable the face.
    driveEnabled = std::make_unique<juce::ParameterAttachment> (parameter (parameters::saturationId), [this] (float on) {
        drive.knob().setEnabled (on > 0.5f);
        drive.repaint();
    });
    driveEnabled->sendInitialUpdate();
    // Drive's ring is Colour.
    colour = std::make_unique<staple::ParameterRing> (drive.knob(), parameter (parameters::colourId));
    colour->setStyle (staple::ParameterRing::Style::hairline);
    staple::setHelp (*colour, parameters::helpOf (parameters::colourId), "Colour");
    saturation.setTitle (parameter (parameters::saturationId).getName (100));
    saturation.setLitColour (colours::curveMain);
    saturation.setIconSize (13.0f);
    saturation.setClickingTogglesState (true);
    staple::setHelp (saturation, parameters::helpOf (parameters::saturationId));

    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&heroes), static_cast<juce::Component*> (&ratio),
                                static_cast<juce::Component*> (&saturation),
                                static_cast<juce::Component*> (&drive), static_cast<juce::Component*> (colour.get()) })
    {
        addAndMakeVisible (*c);
        c->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

MainPanel::~MainPanel() = default;

juce::RangedAudioParameter& MainPanel::parameter (const juce::String& id) { return parameters::parameterOf (processor.parameterState(), id); }

bool MainPanel::following() const { return isOn (processor, parameters::compFollowId); }

int MainPanel::timingWidth() const
{
    using namespace staple::mainPanel;
    return std::max (heroColumn, attack.knobSize()) + std::max (heroColumn, release.knobSize()) + 2 * heroGap;
}

int MainPanel::idealWidth() const
{
    const int wing = timingWidth() + 2 * staple::mainPanel::wheelExtraGap;
    return comp.knobSize() + 2 * std::max (wing, 2 * sideColumn);
}

int MainPanel::wheelCentreX() const
{
    return getWidth() / 2;
}

int MainPanel::idealHeight() const { return heroes.idealHeight(); }

void MainPanel::bindWheel()
{
    bindCompWheel (comp.knob(), processor, compAttachment, followingShown);
}

void MainPanel::tick (double)
{
    bindWheel();
    learn->refresh();
}

void MainPanel::resized()
{
    const int wing = wheelCentreX() - comp.knobSize() / 2;
    const int spacing = std::clamp (wing - timingWidth(), 0, 2 * staple::mainPanel::wheelExtraGap) / 2;
    const int left = wing - timingWidth() - 2 * spacing;
    heroes.setBounds (left, 0, heroes.idealWidth() + 2 * spacing, heroes.idealHeight());
    const int label = heroes.getBottom() - staple::HeroControl::titleHeight;
    auto effects = getLocalBounds().withLeft (heroes.getRight());
    const int gap = std::clamp (effects.getWidth() - 2 * sideColumn, 0, 2 * staple::mainPanel::wheelExtraGap) / 2;
    effects.removeFromLeft (gap);
    const auto position = effects.removeFromLeft (sideColumn);
    const int y = label - staple::mainPanel::wheelSideCentreToLabel - ratio.knobSize() / 2;
    ratio.setBounds (position.getX(), y, position.getWidth(), label + staple::HeroControl::titleHeight - y);
    effects.removeFromLeft (gap);
    drive.alignInColumn (effects.removeFromLeft (sideColumn), label - staple::mainPanel::wheelSideCentreToLabel, label);
    colour->setBounds (drive.knob().getBounds() + drive.getPosition());
    saturation.setBounds (staple::Wheel::cornerBounds (drive.knob(), *this, staple::Wheel::Corner::upperRight,
                                                       static_cast<float> (colour->getWidth()) / 2).constrainedWithin (getLocalBounds()));
}

} // namespace comp1
