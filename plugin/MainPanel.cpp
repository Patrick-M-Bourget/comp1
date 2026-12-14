#include "MainPanel.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/ui/staple/Fonts.h"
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
      comp ("Comp", "How much it squeezes", heroKnob),
      attack ("Attack", "How fast it grabs", heroKnob),
      release ("Release", "How fast it lets go", heroKnob),
      attackAttachment (parameter (parameters::attackId), attack.knob()),
      releaseAttachment (parameter (parameters::releaseId), release.knob()),
      autoReleaseAttachment (parameter (parameters::autoReleaseId), autoRelease),
      panel (std::make_unique<CompressorPanel> (p, history)),
      colour (parameter (parameters::colourId), "Colour", smallKnob,
              [this] (double plain) { return controls::readoutValue (parameter (parameters::colourId), plain); }, "Its own grit"),
      drive (parameter (parameters::driveId), "Drive", smallKnob,
             [this] (double plain) { return controls::readoutValue (parameter (parameters::driveId), plain); }, "How hard it saturates"),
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

    autoRelease.setCompact (std::nullopt);
    autoRelease.setClickingTogglesState (true);
    autoRelease.setTitle (parameter (parameters::autoReleaseId).getName (100));
    staple::setHelp (autoRelease, "Release follows the music", "Auto Release");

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
    saturation.setTitle (parameter (parameters::saturationId).getName (100));
    saturation.setLitColour (colours::curveMain);
    saturation.setIconSize (13.0f);
    saturation.setClickingTogglesState (true);
    staple::setHelp (saturation, "Turns Saturation on or off");

    // Left to right, which is Tab's order too: the knobs with Comp's » after Comp, Auto, then Colour, Drive and
    // Saturation's switch. Style is the footer's (Pat, Dec 13: mode choices go in the bottom bar).
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&heroes), static_cast<juce::Component*> (&autoRelease),
                                static_cast<juce::Component*> (&colour),
                                static_cast<juce::Component*> (&drive), static_cast<juce::Component*> (&saturation) })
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

int MainPanel::idealHeight() const { return heroes.idealHeight() + autoLine; }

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

    // Auto, on the line under Release's name.
    const auto releaseBox = release.getBounds() + heroes.getPosition();
    autoRelease.setBounds (juce::Rectangle<int> (autoRelease.idealWidth(), staple::PillButton::compactHeight)
                               .withCentre ({ releaseBox.getCentreX(), releaseBox.getBottom() + autoLine / 2 }));

    // Colour and Drive, their faces on the main knobs' line.
    int x = row.right.getX();
    for (auto* knob : { &colour, &drive })
    {
        const int top = faceY - knob->knob().getIdealSize() / 2;
        knob->setBounds (x, top, sideColumn, knob->idealHeight());
        x += sideColumn + mainPanel::heroGap;
    }
    // Saturation's switch just right of Drive's name.
    const int side = staple::tokens::slideOut::icon;
    const int nameWidth = staple::textWidth (staple::readoutLabelFont(), "Drive");
    const int nameLine = drive.getY() + drive.labelTop() + staple::LabelledKnob::labelHeight / 2;
    saturation.setBounds (drive.getBounds().getCentreX() + nameWidth / 2 + 2, nameLine - side / 2, side, side);

    lines = row.dividers;
}

} // namespace comp1
