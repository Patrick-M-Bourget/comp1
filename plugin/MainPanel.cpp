#include "MainPanel.h"
#include "plugkit/ui/CompressorControls.h"
#include "plugkit/ui/staple/controls/Wheel.h"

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
      attackAttachment (parameter (parameters::attackId), attack.knob()),
      releaseAttachment (parameter (parameters::releaseId), release.knob()),
      autoReleaseAttachment (parameter (parameters::autoReleaseId), autoRelease),
      panel (std::make_unique<CompressorPanel> (p, history)),
      range (parameter (parameters::rangeId), "Range", sizes::plainDiameter,
             [this] (double plain) { return controls::readoutValue (parameter (parameters::rangeId), plain); }, parameters::helpOf (parameters::rangeId)),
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
    auto& compParameter = parameter (parameters::compId);
    controls::showRangeOf (comp.knob(), compParameter);
    compAttachment.emplace (comp.knob(), compParameter, p.session().editHistory(), [this] { processor.followComp(); });
    for (auto [hero, id] : { std::pair { &comp, parameters::compId }, std::pair { &attack, parameters::attackId },
                             std::pair { &release, parameters::releaseId } })
    {
        auto& knobParameter = parameter (id);
        controls::describe (hero->knob(), knobParameter);
        hero->knob().setName (knobParameter.getName (100));
        hero->knob().spokenValue = [this, hero = hero, &knobParameter] (double plain) {
            if (hero == &comp && ! following())
                return juce::String ("Manual");
            return controls::readoutValue (knobParameter, plain);
        };
    }

    for (auto* hero : { &comp, &attack, &release })
        hero->knob().setLook (staple::Knob::Look::refined);
    attack.knob().setGlyph (staple::Icon::attack);
    release.knob().setGlyph (staple::Icon::release);
    range.setLook (staple::Knob::Look::refined, staple::Icon::distance);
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

    // The Compressor's panel opens beside Comp; closing it lets go of Detection Audition.
    addChildComponent (*panel);
    plugkit::ui::compressor::addMainRow (heroes, attack, release, comp, panel->panel(), [this] { return following(); },
                                          parameter (parameters::thresholdId));
    thresholdReading.emplace (parameter (parameters::thresholdId), [this] (float) { comp.knob().repaint(); });
    heroes.onWidthChange = [this] {
        resized();
        if (onWidthChange != nullptr)
            onWidthChange();
    };
    heroes.onPanelShown = [this] (staple::HeroControl&, bool open) {
        if (! open)
            panel->letGoOfDetectionAudition();
    };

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

    // Left to right, which is Tab's order too: the knobs with Comp's » after Comp and Release's Auto and Hold with it,
    // then Saturation's switch, Drive and Colour, its ring. Style is the footer's (Pat, Dec 13: mode choices go in the
    // bottom bar).
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&heroes), static_cast<juce::Component*> (&range),
                                static_cast<juce::Component*> (&saturation),
                                static_cast<juce::Component*> (&drive), static_cast<juce::Component*> (colour.get()) })
    {
        addAndMakeVisible (*c);
        c->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

MainPanel::~MainPanel()
{
    heroes.onWidthChange = nullptr;
    heroes.onPanelShown = nullptr;
}

juce::RangedAudioParameter& MainPanel::parameter (const juce::String& id) { return parameters::parameterOf (processor.parameterState(), id); }

bool MainPanel::following() const { return isOn (processor, parameters::compFollowId); }

int MainPanel::timingWidth() const
{
    using namespace staple::mainPanel;
    return std::max (heroColumn, attack.knobSize()) + std::max (heroColumn, release.knobSize()) + 2 * heroGap;
}

int MainPanel::drawerWidth() const
{
    return heroes.idealWidth() - timingWidth() - comp.knobSize();
}

// Reserve equal wings whenever possible. In a narrower host spend the unused
// space on the left before moving Comp just enough to clear the drawer.
int MainPanel::idealWidth() const
{
    const int wing = timingWidth() + 2 * staple::mainPanel::wheelExtraGap;
    return comp.knobSize() + 2 * std::max (wing, 2 * sideColumn + drawerWidth());
}

int MainPanel::wheelCentreX() const
{
    return std::min (getWidth() / 2, getWidth() - 2 * sideColumn - drawerWidth() - comp.knobSize() / 2);
}

int MainPanel::idealHeight() const { return heroes.idealHeight(); }

void MainPanel::tick (double)
{
    if (const bool active = following(); followingShown != active)
    {
        followingShown = active;
        comp.knob().repaint();
    }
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
    range.alignInColumn (effects.removeFromLeft (sideColumn), label - staple::mainPanel::wheelSideCentreToLabel, label);
    effects.removeFromLeft (gap);
    drive.alignInColumn (effects.removeFromLeft (sideColumn), label - staple::mainPanel::wheelSideCentreToLabel, label);
    colour->setBounds (drive.knob().getBounds() + drive.getPosition());
    saturation.setBounds (staple::Wheel::cornerBounds (drive.knob(), *this, staple::Wheel::Corner::upperRight,
                                                       static_cast<float> (colour->getWidth()) / 2).constrainedWithin (getLocalBounds()));
}

} // namespace comp1
