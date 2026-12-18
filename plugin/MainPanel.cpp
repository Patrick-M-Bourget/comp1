#include "MainPanel.h"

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
namespace mainPanel = staple::mainPanel;

constexpr float heroKnob = staple::tokens::knob::gain;

bool isOn (PluginProcessor& processor, const juce::String& id)
{
    return parameters::isOn (*processor.parameterState().getRawParameterValue (id));
}
} // namespace

MainPanel::MainPanel (PluginProcessor& p, LevelHistory& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      comp ("Comp", parameters::helpOf (parameters::compId), heroKnob),
      attack ("Attack", parameters::helpOf (parameters::attackId), heroKnob),
      release ("Release", parameters::helpOf (parameters::releaseId), heroKnob),
      attackAttachment (parameter (parameters::attackId), attack.knob()),
      releaseAttachment (parameter (parameters::releaseId), release.knob()),
      autoReleaseAttachment (parameter (parameters::autoReleaseId), autoRelease),
      panel (std::make_unique<CompressorPanel> (p, history)),
      range (parameter (parameters::rangeId), "Range", smallKnob,
             [this] (double plain) { return controls::readoutValue (parameter (parameters::rangeId), plain); }, parameters::helpOf (parameters::rangeId)),
      drive (parameter (parameters::driveId), "Drive", smallKnob,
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
    comp.knob().setGlyph (staple::Icon::transients);
    attack.knob().setGlyph (staple::Icon::attack);
    release.knob().setGlyph (staple::Icon::release);
    range.setLook (staple::Knob::Look::refined, staple::Icon::distance);
    drive.setLook (staple::Knob::Look::refined, staple::Icon::clip);

    // Release's ring is Hold, and Auto Release its icon above it.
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
    heroes.add (comp, &panel->panel(), "Compressor Panel", "Opens Threshold, Ratio and Knee");
    heroes.add (attack);
    heroes.add (release);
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

int MainPanel::idealWidth() const { return mainPanel::rowWidth (0, heroes.idealWidth(), rightWidth()); }

int MainPanel::idealHeight() const { return heroes.idealHeight(); }

void MainPanel::tick (double)
{
    // Drive's name dims while Saturation is off.
    if (const bool on = isOn (processor, parameters::saturationId); on != saturationShown)
    {
        saturationShown = on;
        drive.repaint();
    }
}

void MainPanel::resized()
{
    const int faceY = heroes.faceCentreY();
    const auto row = mainPanel::layOut (getLocalBounds(), 0, heroes.idealWidth(), rightWidth(), faceY,
                                        staple::tokens::footer::itemHeight);
    heroes.setBounds (row.heroes);

    // Drive, its face on the main knobs' line, Colour's ring over its knob, and Saturation's switch centred above it as
    // a hero's icons sit (staple::HeroControl::setTopIcons).
    range.alignInColumn (row.right.withWidth (sideColumn), faceY, heroes.getBottom() - staple::HeroControl::titleHeight);
    drive.alignInColumn (row.right.withTrimmedLeft (sideColumn), faceY, heroes.getBottom() - staple::HeroControl::titleHeight);
    colour->setBounds (drive.knob().getBounds() + drive.getPosition());
    const int side = staple::HeroControl::topIcon;
    saturation.setBounds (juce::Rectangle<int> (side, side).withCentre ({ drive.getBounds().getCentreX(), drive.getY() - staple::HeroControl::topIconsGap - side / 2 }));

    lines = row.dividers;
}

} // namespace comp1
