#include "SpectrumDisplay.h"
#include "Playing.h"
#include "plugkit/ui/staple/controls/SectionTab.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE ("The detector toolbar retains Key Listen and the three nodes own their settings")
{
    host::EditorHost host;
    auto& spectrum = host.expandedView().display().spectrumDisplay();
    host.processor.setDisplayTab (comp1::DisplayTab::spectrum);
    REQUIRE (host.settleUntil ([&] { return spectrum.isShowing(); }));
    host.settleAnimations();
    auto& audition = spectrum.detectionAudition();
    REQUIRE (audition.isShowing());
    const auto tabs = host.expandedView().display().viewSwitch().getScreenBounds();
    CHECK (audition.getScreenBounds().getCentreY() == tabs.getCentreY());
    CHECK (audition.getScreenBounds().getX() >= tabs.getRight());
    REQUIRE (audition.getAccessibilityHandler() != nullptr);
    CHECK (audition.getAccessibilityHandler()->getTitle() == "Key Listen");
    CHECK (audition.getAccessibilityHandler()->getRole() == juce::AccessibilityRole::button);

    for (int slot : { 1, 2, 3 })
    {
        auto& node = host.showing<juce::Component> ("Band " + juce::String (slot));
        CHECK (spectrum.detectorDisplay().isParentOf (&node));
    }
    CHECK (host.findAll<staple::SectionTab> ([] (auto& tab) { return tab.isShowing(); }).empty());

}

namespace
{

constexpr double testRate = 48000.0;

// A sine at frequency, at amplitude, at 48 kHz: sample n.
double sine (double frequency, double amplitude, int n)
{
    return amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * frequency * n / testRate);
}

// The editor playing (Playing.h) on a stereo track with a stereo Sidechain, Spectrum selected.
struct OpenDetectionHost : host::Playing
{
    OpenDetectionHost() : host::Playing (testRate, juce::AudioChannelSet::stereo())
    {
        openDetection (true);
    }

    void openDetection (bool open)
    {
        processor.setDisplayTab (open ? comp1::DisplayTab::spectrum : comp1::DisplayTab::level);
        REQUIRE (settleUntil ([&] { return expandedView().display().spectrumDisplay().isShowing() == open && audition().isShowing(); }));
        settleAnimations();
    }

    staple::IconButton& audition() { return expandedView().display().spectrumDisplay().detectionAudition(); }
};

// The loudest sample of a block.
float peakOf (const juce::AudioBuffer<float>& block)
{
    float peak = 0.0f;
    for (int ch = 0; ch < block.getNumChannels(); ++ch)
        peak = std::max (peak, block.getMagnitude (ch, 0, block.getNumSamples()));
    return peak;
}

void press (staple::IconButton& button)
{
    button.mouseDown (harness::mouseEvent (button, button.getLocalBounds().toFloat().getCentre(), juce::ModifierKeys::leftButtonModifier));
}

void release (staple::IconButton& button)
{
    const auto centre = button.getLocalBounds().toFloat().getCentre();
    button.mouseUp (harness::mouseEvent (button, centre, {}, centre));
}

} // namespace

TEST_CASE ("Key Listen, held by the mouse or Space, plays the detection signal, and lets go on release, when leaving Spectrum, as the editor's window hides or the editor closes, and on a restore")
{
    OpenDetectionHost host;
    auto& session = host.processor.session();
    // External, the Sidechain carrying a 100 Hz sine and the main input silence: only Key Listen plays it.
    host.edit (comp1::parameters::detectionSourceId, 1.0f);
    REQUIRE (session.loadPreset (session.presetState(), "External"));
    const int steps = session.editHistory().undoSteps();
    const auto silence = [] (int) { return 0.0; };
    const auto tone = [] (int n) { return sine (100.0, 0.5, n); };
    CHECK (peakOf (host.play (20, 512, silence, tone)) < 1.0e-4f);

    auto& audition = host.audition();
    press (audition);
    CHECK (host.processor.detectionAudition());
    CHECK (audition.isLit());
    CHECK (peakOf (host.play (20, 512, silence, tone)) > 0.4f);
    release (audition);
    CHECK_FALSE (host.processor.detectionAudition());
    CHECK_FALSE (audition.isLit());

    auto* caption = harness::findChild<plugkit::ui::MeterLabel> (*host.editor, [] (auto& label) { return label.getName() == "OUT" && label.isShowing(); });
    REQUIRE (caption != nullptr);
    // Space, while focused: held while the key is.
    audition.grabKeyboardFocus();
    REQUIRE (audition.hasKeyboardFocus (false));
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (host.processor.detectionAudition());
    CHECK (audition.isLit());
    CHECK (host.settleUntil ([&] { return caption->getName() == "KEY"; }));
    CHECK (caption->textWidth() <= caption->getWidth());
    host.release();
    CHECK (host.settleUntil ([&] { return caption->getName() == "OUT"; }));
    CHECK_FALSE (host.processor.detectionAudition());

    // Escape cancels a keyboard audition even before the original Space is released.
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    REQUIRE (host.processor.detectionAudition());
    CHECK (audition.getDescription().contains ("Escape"));
    REQUIRE (host.editor->getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (host.processor.detectionAudition());
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK_FALSE (host.processor.detectionAudition());
    host.release();
    CHECK_FALSE (audition.getDescription().contains ("Escape"));

    // Not an undo step, nothing Modified, and not saved.
    press (audition);
    CHECK (session.editHistory().undoSteps() == steps);
    CHECK_FALSE (session.isLoadedPresetModified());
    const auto saved = host::saved (host.processor);
    CHECK (harness::savedNamesContaining (harness::savedState (saved), "audition").isEmpty());

    // Switching tabs releases the momentary audition.
    host.openDetection (false);
    CHECK_FALSE (host.processor.detectionAudition());
    host.settleAnimations();
    host.openDetection (true);

    // A restore lets go, and the button follows.
    press (audition);
    REQUIRE (host.processor.detectionAudition());
    host::restore (host.processor, saved);
    CHECK_FALSE (host.processor.detectionAudition());
    REQUIRE (host.settleUntil ([&] { return ! audition.isLit(); }));

    // Hiding the editor's window, without closing the editor, lets go.
    press (audition);
    REQUIRE (host.processor.detectionAudition());
    host.editor->setVisible (false);
    CHECK (host.settleUntil ([&] { return ! host.processor.detectionAudition(); }));
    CHECK_FALSE (audition.isLit());
    host.editor->setVisible (true);

    // Closing the editor lets go.
    press (host.audition());
    REQUIRE (host.processor.detectionAudition());
    host.editor.reset();
    CHECK_FALSE (host.processor.detectionAudition());
}

TEST_CASE ("Spectrum detector controls with filters enabled and with Key Listen held", "[.screens]")
{
    OpenDetectionHost host;
    host.edit (comp1::parameters::detectionHighPassOnId, 1.0f);
    host.edit (comp1::parameters::detectionHighPassFrequencyId, 120.0f);
    host.edit (comp1::parameters::detectionBandOnId, 1.0f);
    host.edit (comp1::parameters::detectionBandGainId, 6.0f);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "expanded-detection-open", {}, 1.0f);
    press (host.audition());
    REQUIRE (host.processor.detectionAudition());
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "expanded-detection-audition", {}, 1.0f);
    release (host.audition());
}

TEST_CASE ("Changing Comp layouts ends Key Listen even when both layouts show Level")
{
    OpenDetectionHost host;
    host.openDetection (false);
    auto& listen = host.audition();
    for (const auto view : { comp1::View::compact, comp1::View::expanded })
    {
        press (listen);
        REQUIRE (host.processor.detectionAudition());
        host.processor.setView (view);
        REQUIRE (host.settleUntil ([&] { return host.expandedView().shownView() == view; }));
        CHECK_FALSE (host.processor.detectionAudition());
        CHECK_FALSE (listen.isLit());
        CHECK_FALSE (listen.isDown());
        release (listen);
        CHECK_FALSE (host.processor.detectionAudition());
    }
}

TEST_CASE ("Key Listen releases on Global Bypass and requires a fresh press when enabled")
{
    host::EditorHost host;
    auto& listen = host.expandedView().display().spectrumDisplay().detectionAudition();
    REQUIRE (listen.isShowing());
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.detectionAudition());
    host.edit (comp1::parameters::globalBypassId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return ! listen.isEnabled(); }));
    CHECK_FALSE (host.processor.detectionAudition());
    host.edit (comp1::parameters::globalBypassId, 0.0f);
    REQUIRE (host.settleUntil ([&] { return listen.isEnabled(); }));
    CHECK_FALSE (listen.isLit());
    CHECK_FALSE (host.processor.detectionAudition());
}

TEST_CASE ("A silent key stays available but losing the bus or a host bypass ends Key Listen until the next press")
{
    host::EditorHost host;
    host.showView (GENERATE (true, false));
    const auto main = GENERATE (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
    const auto connected = juce::AudioChannelSet::mono();
    harness::useLayout (host.processor, main, connected);
    host.edit (comp1::parameters::detectionSourceId, 1.0f);
    auto& listen = host.expandedView().display().spectrumDisplay().detectionAudition();
    auto& key = host.footer().keySelector().chip();
    auto* caption = harness::findChild<plugkit::ui::MeterLabel> (*host.editor, [] (auto& label) { return label.getName() == "OUT" && label.isShowing(); });
    REQUIRE (caption != nullptr);
    REQUIRE (host.settleUntil ([&] { return key.getButtonText() == "External" && listen.isEnabled(); }));
    juce::MidiBuffer midi;
    for (const bool hostBypass : { true, false })
    {
        CAPTURE (main.getDescription(), hostBypass);
        press (listen);
        REQUIRE (host.settleUntil ([&] { return caption->getName() == "KEY"; }));
        juce::AudioBuffer<float> audio (host.processor.getTotalNumInputChannels(), 512);
        audio.clear();
        host.processor.processBlock (audio, midi);
        CHECK (host.processor.detectionAudition());
        if (hostBypass)
            host.processor.processBlockBypassed (audio, midi);
        else
        {
            harness::useLayout (host.processor, main);
            host.processor.processBlock (audio, midi);
            harness::useLayout (host.processor, main, connected);
        }
        REQUIRE_FALSE (host.processor.detectionAudition());
        REQUIRE (host.settleUntil ([&] { return caption->getName() == "OUT" && ! listen.isDown(); }));
        CHECK_FALSE (listen.isLit());
        CHECK_FALSE (host.processor.detectionAudition());
        release (listen);
    }
}
