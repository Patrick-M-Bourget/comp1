#include "SpectrumDisplay.h"
#include "Playing.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE ("The detector only shows settings for the selected band, follows automation and supports keyboard edits")
{
    host::EditorHost host;
    auto& spectrum = host.expandedView().display().spectrumDisplay();
    host.processor.setDisplayTab (comp1::DisplayTab::spectrum);
    REQUIRE (host.settleUntil ([&] { return spectrum.isShowing(); }));
    host.settleAnimations();
    using Band = comp1::DetectionHandles::Band;
    const auto band = GENERATE (Band::highPass, Band::freeBand, Band::lowPass);
    const auto& powerId = band == Band::highPass ? comp1::parameters::detectionHighPassOnId
                        : band == Band::lowPass ? comp1::parameters::detectionLowPassOnId : comp1::parameters::detectionBandOnId;
    host.edit (powerId, 0.0f);
    host.settle();
    spectrum.selectBand (band);
    auto& audition = spectrum.detectionAudition();
    REQUIRE (audition.isShowing());
    const auto tabs = host.expandedView().display().viewSwitch().getScreenBounds();
    CHECK (audition.getScreenBounds().getCentreY() == tabs.getCentreY());
    const auto key = host.expandedView().display().keySelector().getScreenBounds();
    CHECK (key.getX() == tabs.getRight() + 16);
    CHECK (audition.getScreenBounds().getX() == key.getRight() + 4);
    REQUIRE (audition.getAccessibilityHandler() != nullptr);
    CHECK (audition.getAccessibilityHandler()->getTitle() == "Detection Audition");
    CHECK (audition.getAccessibilityHandler()->getRole() == juce::AccessibilityRole::button);
    int reads = 0, switches = 0;
    for (auto* child : spectrum.getChildren())
    {
        if (! child->isShowing() || child == &audition)
            continue;
        CAPTURE (child->getTitle());
        CHECK (spectrum.getLocalBounds().contains (child->getBounds()));
        if (child != &spectrum.detectionHandles())
            CHECK_FALSE (audition.getScreenBounds().intersects (child->getScreenBounds()));
        if (auto* readout = dynamic_cast<plugkit::ui::FooterReadout*> (child))
        {
            ++reads;
            CHECK (readout->getButtonText().isNotEmpty());
            CHECK (readout->getTitle().contains (band == Band::highPass ? "High-Pass" : band == Band::lowPass ? "Low-Pass" : "Free Band"));
            if (readout->getTitle().endsWith ("Frequency"))
            {
                const auto& id = band == Band::highPass ? comp1::parameters::detectionHighPassFrequencyId
                                : band == Band::lowPass ? comp1::parameters::detectionLowPassFrequencyId
                                                        : comp1::parameters::detectionBandFrequencyId;
                host.edit (id, 1000.0f);
                REQUIRE (host.settleUntil ([&] { return std::abs (readout->setting().getValue() - 1000.0) < 0.1; }));
                const double before = readout->setting().getValue();
                readout->grabKeyboardFocus();
                REQUIRE (readout->hasKeyboardFocus (false));
                REQUIRE (host.press (juce::KeyPress (juce::KeyPress::upKey)));
                CHECK (readout->setting().getValue() > before);
                host::EditorHost::click (*readout);
                auto* field = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent());
                REQUIRE (field != nullptr);
                field->setText ("1.25k", false);
                REQUIRE (field->onReturnKey != nullptr);
                field->onReturnKey();
                CHECK_FALSE (field->isVisible());
                auto& param = comp1::parameters::parameterOf (host.processor.parameterState(), id);
                CHECK (std::abs (param.convertFrom0to1 (param.getValue()) - 1250.0f) < 0.1f);

                // A host power change cancels pending text and protects the saved value.
                host::EditorHost::click (*readout);
                REQUIRE (field->isVisible());
                field->setText ("900", false);
                host.edit (powerId, 0.0f);
                REQUIRE (host.settleUntil ([&] { return ! field->isVisible() && ! readout->isEnabled(); }));
                readout->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
                juce::MouseWheelDetails wheel {};
                wheel.deltaY = 0.25f;
                readout->mouseWheelMove (harness::mouseEvent (*readout, {}), wheel);
                CHECK (std::abs (param.convertFrom0to1 (param.getValue()) - 1250.0f) < 0.1f);
            }
        }
        else if (auto* power = dynamic_cast<staple::IconButton*> (child))
        {
            ++switches;
            const bool on = power->getToggleState();
            REQUIRE_FALSE (on);
            for (auto* item : spectrum.getChildren())
                if (item->isShowing() && (dynamic_cast<plugkit::ui::FooterReadout*> (item) || dynamic_cast<staple::ChoiceChip*> (item)))
                    CHECK_FALSE (item->isEnabled());
            host::EditorHost::click (*power);
            CHECK (power->getToggleState() != on);
        }
    }
    CHECK (reads == (band == Band::freeBand ? 3 : 2));
    CHECK (switches == 1);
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

TEST_CASE ("Detection Audition, held by the mouse or Space, plays the detection signal, and lets go on release, when leaving Spectrum, as the editor's window hides or the editor closes, and on a restore")
{
    OpenDetectionHost host;
    auto& session = host.processor.session();
    // External, the Sidechain carrying a 100 Hz sine and the main input silence: only Detection Audition plays it.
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

    // Space, while focused: held while the key is.
    audition.grabKeyboardFocus();
    REQUIRE (audition.hasKeyboardFocus (false));
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (host.processor.detectionAudition());
    CHECK (audition.isLit());
    host.release();
    CHECK_FALSE (host.processor.detectionAudition());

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

TEST_CASE ("Spectrum detector controls with filters enabled and with Detection Audition held", "[.screens]")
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
