// The Expanded View's controls: one for each host parameter, what a screen reader and the tooltips read, Tab's order and
// the keys; and the Compact View's: its own host parameters' controls, the footer's and the output popover's, the
// names a screen reader reads and Tab's order.

#include "EditorHost.h"
#include "Footer.h"
#include "plugkit/ui/FooterPopoverFrame.h"
#include "plugkit/ui/FooterReadout.h"
#include "plugkit/ui/PopoverSlider.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/controls/KnobTooltip.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/SectionTab.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <regex>
#include <set>
#include <typeinfo>
#include <vector>

namespace parameters = comp1::parameters;

namespace
{

// What a user operates: the knobs, buttons, choices and chips.
bool isControl (juce::Component& c)
{
    return dynamic_cast<juce::Slider*> (&c) != nullptr || dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr;
}

// The showing controls titled title: the shown view's, the header's, the footer's and its popovers' while open. A footer
// readout reads a setting, titled by it ("Processing Mode"), but isn't its control, so it is left out.
std::vector<juce::Component*> controlsTitled (host::EditorHost& host, const juce::String& title)
{
    return host.findAll<juce::Component> ([&title] (juce::Component& c) {
        return isControl (c) && c.isShowing() && c.getTitle() == title && dynamic_cast<plugkit::ui::FooterReadout*> (&c) == nullptr;
    });
}

void openDetection (host::EditorHost& host)
{

    host.processor.setDisplayTab (comp1::DisplayTab::spectrum);
    REQUIRE (host.settleUntil ([&] { return host.expandedView().display().spectrumDisplay().isShowing(); }));
    host.settleAnimations();
}

void everythingAvailable (host::EditorHost& host)
{
    host.edit (parameters::colourEnabledId, 1.0f);
    host.edit (parameters::detectionHighPassOnId, 1.0f);
    host.edit (parameters::detectionBandOnId, 1.0f);
    host.edit (parameters::detectionLowPassOnId, 1.0f);
    openDetection (host);
    host.openOutputPopover();
    host.openProcessingModePopover();
    host.edit (parameters::processingModeId, 1.0f);
    REQUIRE (host.settleUntil ([&] { return host.showing<plugkit::ui::OutputToggle> ("Auto Gain").isEnabled() && host.knob ("Lookahead").isEnabled(); }));
}

float plainOf (juce::RangedAudioParameter& parameter) { return parameter.convertFrom0to1 (parameter.getValue()); }

// A key pressed with control focused, the editor's window taking it as the user's.
bool pressIn (host::EditorHost& host, juce::Component& control, const juce::KeyPress& key)
{
    control.grabKeyboardFocus();
    REQUIRE (control.hasKeyboardFocus (false));
    return host.press (key);
}

// Changes parameter's control by the mouse, as the user does: a drag (a knob, Threshold's fader), a click, a pick from its menu.
void changeByMouse (juce::Component& control, juce::RangedAudioParameter& parameter)
{
    if (auto* knob = dynamic_cast<staple::Knob*> (&control))
        host::EditorHost::drag (*knob, parameter.getValue() < 0.5f ? 60.0f : -60.0f);
    else if (auto* ring = dynamic_cast<staple::ParameterRing*> (&control))
    {
        // A ring lets the mouse through to its knob, laid over it: a drag with Alt on the knob's face drags the ring.
        // The knob it lies over: the one in the same window with the same area (a HeroControl lays its knob inside a
        // column of its own, the ring at the knob's place).
        auto* top = ring->getTopLevelComponent();
        const auto area = top->getLocalArea (ring, ring->getLocalBounds());
        staple::Knob* under = nullptr;
        std::function<void (juce::Component&)> visit = [&] (juce::Component& c) {
            if (auto* k = dynamic_cast<staple::Knob*> (&c); k != nullptr && k->isShowing() && top->getLocalArea (k, k->getLocalBounds()) == area)
                under = k;
            for (auto* child : c.getChildren())
                visit (*child);
        };
        visit (*top);
        REQUIRE (under != nullptr);
        const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
        const auto centre = under->getFaceCentre();
        const float pixels = parameter.getValue() < 0.5f ? 60.0f : -60.0f;
        under->mouseDown (harness::mouseEvent (*under, centre, mods));
        under->mouseDrag (harness::mouseEvent (*under, centre.translated (0.0f, -pixels), mods, centre));
        under->mouseUp (harness::mouseEvent (*under, centre.translated (0.0f, -pixels), juce::ModifierKeys::altModifier, centre));
    }
    else if (auto* fader = dynamic_cast<staple::ThresholdFader*> (&control))
        host::EditorHost::drag (*fader, parameter.getValue() < 0.5f ? 30.0f : -30.0f);
    else if (auto* slider = dynamic_cast<plugkit::ui::PopoverSlider*> (&control))
    {
        // A click on its track, at the end away from where it is.
        const juce::Point<float> at { parameter.getValue() < 0.5f ? static_cast<float> (slider->getWidth()) : 0.0f, 7.0f };
        slider->mouseDown (harness::mouseEvent (*slider, at, juce::ModifierKeys::leftButtonModifier, at));
        slider->mouseUp (harness::mouseEvent (*slider, at, {}, at));
    }
    else if (auto* chip = dynamic_cast<staple::ChoiceChip*> (&control))
    {
        const auto menu = chip->menu();
        juce::String other;
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (! it.getItem().isTicked)
                other = it.getItem().text;
        auto action = harness::actionOf (menu, other);
        REQUIRE (action != nullptr);
        action();
    }
    else if (auto* button = dynamic_cast<juce::Button*> (&control))
        host::EditorHost::click (*button);
    else if (auto* box = dynamic_cast<juce::ComboBox*> (&control))
        box->setSelectedItemIndex (box->getSelectedItemIndex() == 0 ? 1 : 0, juce::sendNotificationSync);
}

bool changeByKeys (host::EditorHost& host, juce::Component& control, juce::RangedAudioParameter& parameter)
{
    if (dynamic_cast<juce::Slider*> (&control) != nullptr || dynamic_cast<juce::ComboBox*> (&control) != nullptr
        || dynamic_cast<staple::ChoiceChip*> (&control) != nullptr)
    {
        const float before = parameter.getValue();
        pressIn (host, control, juce::KeyPress (juce::KeyPress::upKey));
        if (juce::exactlyEqual (parameter.getValue(), before))
            pressIn (host, control, juce::KeyPress (juce::KeyPress::downKey));
    }
    else
        pressIn (host, control, juce::KeyPress (juce::KeyPress::spaceKey));
    return true;
}

// Every element showing that a screen reader is told about and the user operates or reads (a button, toggle, choice,
// slider, text field or meter), by its title: the components carrying each.
std::map<juce::String, std::vector<juce::Component*>> accessibleNames (juce::Component& editor)
{
    using Role = juce::AccessibilityRole;
    std::map<juce::String, std::vector<juce::Component*>> names;
    std::function<void (juce::Component&)> visit = [&] (juce::Component& c) {
        for (auto* child : c.getChildren())
        {
            if (! child->isShowing() || ! child->isAccessible())
                continue;
            if (auto* handler = child->getAccessibilityHandler())
            {
                const auto role = handler->getRole();
                if (role == Role::button || role == Role::toggleButton || role == Role::radioButton || role == Role::comboBox
                    || role == Role::slider || role == Role::editableText || role == Role::progressBar
                    || role == Role::image)
                    names[handler->getTitle()].push_back (child);
            }
            visit (*child);
        }
    };
    visit (editor);
    return names;
}

// GLOSSARY.md's terms (its bold headings, "Dry / Wet" as two) and the words it lists under _Avoid_, leaving out any
// clause of them a parenthesis qualifies ("Threshold, ... or Hold (unqualified) for the Gate's"): those are avoided only
// where the qualifier says.
struct Glossary
{
    juce::StringArray terms;
    std::vector<juce::String> avoided;
};

Glossary readGlossary()
{
    const juce::File file { COMP1_GLOSSARY };
    REQUIRE (file.existsAsFile());
    Glossary glossary;
    for (const auto& line : juce::StringArray::fromLines (file.loadFileAsString()))
    {
        if (line.startsWith ("**"))
            for (auto term : juce::StringArray::fromTokens (line.fromFirstOccurrenceOf ("**", false, false).upToLastOccurrenceOf ("**", false, false), "/", {}))
                glossary.terms.add (term.removeCharacters ("*").trim());
        if (! line.startsWith ("_Avoid_:"))
            continue;
        for (const auto& clause : juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false), ";", {}))
        {
            if (clause.containsChar ('('))
                continue;
            for (auto word : juce::StringArray::fromTokens (clause.replace (" or ", ","), ",", {}))
                if (word.trim().isNotEmpty())
                    glossary.avoided.push_back (word.trim());
        }
    }
    // Longest first, so a longer term goes before one inside it.
    std::sort (glossary.terms.begin(), glossary.terms.end(), [] (const auto& a, const auto& b) { return a.length() > b.length(); });
    return glossary;
}

// The Factory Presets' groups, as the Preset browser lists them: each names a job ("Mix Bus"), as the Presets in it do,
// so, like the Presets' own names, they are left out of the glossary's check.
const std::vector<juce::String> factoryGroups { "Bass", "Drums", "Guitar", "Keys", "Master", "Mix Bus", "Utility", "Vocals" };

bool isFactoryGroup (const juce::String& name) { return std::find (factoryGroups.begin(), factoryGroups.end(), name) != factoryGroups.end(); }

// The avoided word name uses outside the glossary's own terms, or nothing.
juce::String avoidedIn (const juce::String& name, const Glossary& glossary)
{
    auto rest = " " + name.toLowerCase() + " ";
    for (const auto& term : glossary.terms)
        rest = rest.replace (term.toLowerCase(), " ");
    for (const auto& word : glossary.avoided)
    {
        const std::regex whole ("(^|[^a-z])" + word.toLowerCase().toStdString() + "([^a-z]|$)");
        if (std::regex_search (rest.toStdString(), whole))
            return word;
    }
    return {};
}

} // namespace

TEST_CASE ("Each direct host control changes its parameter by mouse and keys")
{
    host::EditorHost host;
    everythingAvailable (host);
    for (auto* each : host.processor.getParameters())
    {
        auto& parameter = dynamic_cast<juce::RangedAudioParameter&> (*each);
        const auto name = parameter.getName (100);
        CAPTURE (name);
        if (name == "Input Gain" || name == "Input Pan")
        {
            host.footer().inputReadout().onClick();
            host.settle();
        }
        // Detector filters are edited through the shared EQ nodes and cards (DetectionHandlesTest).
        const auto& id = parameter.getParameterID();
        if (id == parameters::detectionHighPassFrequencyId || id == parameters::detectionHighPassSlopeId
            || id == parameters::detectionLowPassFrequencyId || id == parameters::detectionLowPassSlopeId
            || id == parameters::detectionBandFrequencyId || id == parameters::detectionBandGainId || id == parameters::detectionBandQId
            || id == parameters::detectionBandShapeId || id == parameters::detectionHighPassOnId
            || id == parameters::detectionLowPassOnId || id == parameters::detectionBandOnId)
            continue;
        if (parameter.getParameterID() == parameters::colourEnabledId) continue; // Shared face tested below.
        const auto controls = controlsTitled (host, name);
        REQUIRE (controls.size() == 1);
        auto& control = *controls.front();
        REQUIRE (control.isShowing());
        REQUIRE (control.isEnabled());

        const float before = parameter.getValue();
        changeByMouse (control, parameter);
        CHECK_FALSE (juce::exactlyEqual (parameter.getValue(), before));
        host.settle();

        const float byMouse = parameter.getValue();
        if (changeByKeys (host, control, parameter))
            CHECK_FALSE (juce::exactlyEqual (parameter.getValue(), byMouse));
        // Back where it was for the next, so Processing Mode leave the rest available.
        host.edit (parameter.getParameterID(), parameter.convertFrom0to1 (before));
        everythingAvailable (host);
    }
}

TEST_CASE ("Every control in the editor has an accessible name, none a word the glossary avoids, on stereo and on mono")
{
    host::EditorHost host;
    const auto channels = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    CAPTURE (channels.getDescription());
    host.editor.reset();
    harness::useLayout (host.processor, channels);
    host.reopen();
    // The Preset browser's names too, with a User Preset in it.
    auto& session = host.processor.session();
    REQUIRE (session.presetLibrary().save ("Lead Vocal", session.presetState()));
    auto& presets = host.showing<juce::Button> ("Presets");
    REQUIRE (presets.onClick != nullptr);
    presets.onClick();
    host.settleAnimations();


    auto names = accessibleNames (*host.editor);
    CHECK (names.count ("Detection") == 0);
    CHECK (names.count ("Detection Source") == 1);
    CHECK (names.count ("Key Listen") == 1);
    openDetection (host);
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    // The Curve view's insets, then the Level view again.
    auto& display = host.expandedView().display();
    host::EditorHost::click (display.viewSwitch().segment (1));
    host.settleAnimations();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    host::EditorHost::click (display.viewSwitch().segment (0));
    host.settleAnimations();
    // And the output popover's and the Processing Mode popover's.
    host.footer().inputReadout().onClick();
    host.settle();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    host.openOutputPopover();
    host.openProcessingModePopover();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    const auto glossary = readGlossary();
    REQUIRE_FALSE (glossary.avoided.empty());
    std::vector<juce::String> listed;
    for (const auto& [name, components] : names)
    {
        CAPTURE (name, components.size());
        CHECK (name.isNotEmpty());
        if (! isFactoryGroup (name))
            CHECK (avoidedIn (name, glossary).isEmpty());
        // Titled on purpose, not by JUCE falling back to a button's text.
        for (auto* c : components)
            CHECK (c->getTitle() == name);
        listed.push_back (name);
    }
    // Every name, for the reviewer to check against GLOSSARY.md, in order: one Clip Light on mono, two on stereo.
    std::vector<juce::String> expected;
    expected.push_back ("A/B Compare");

    expected.push_back ("Attack");
    expected.push_back ("Auto Gain");
    expected.push_back ("Auto Release");
    expected.push_back ("Auto Threshold");
    expected.push_back ("Bass");
    if (channels == juce::AudioChannelSet::stereo())
    {
        expected.push_back ("Clip Light Left");
        expected.push_back ("Clip Light Right");
    }
    else
        expected.push_back ("Clip Light");
    expected.push_back ("Close Preset browser");
    expected.push_back ("Colour");
    expected.push_back ("Threshold");
    expected.push_back ("Learn Threshold");
    expected.push_back ("Input");
    expected.push_back ("Input Gain");
    expected.push_back ("Mix");
    expected.push_back ("Mix Bus");
    expected.push_back ("Detector Level");
    expected.push_back ("Copy A to B");
    expected.push_back ("Curve");
    expected.push_back ("Key Listen");
    expected.push_back ("Band 1");
    expected.push_back ("Band 2");
    expected.push_back ("Band 3");
    expected.push_back ("Detection Source");
    expected.push_back ("Drums");
    expected.push_back ("Factory");
    expected.push_back ("Gain Reduction");
    expected.push_back ("Global Bypass");
    expected.push_back ("Guitar");
    expected.push_back ("Hide help");
    expected.push_back ("Hold");
    expected.push_back ("Keys");
    expected.push_back ("Knee");
    expected.push_back ("Level");
    expected.push_back ("Level and Gain Reduction Graph");
    expected.push_back (juce::String (juce::CharPointer_UTF8 ("Load Preset File" "\xe2\x80\xa6")));
    expected.push_back ("Lookahead");
    expected.push_back ("Next Preset");
    expected.push_back ("Output");
    expected.push_back ("Output Gain");
    expected.push_back ("Oversampling");
    expected.push_back ("Phase Invert");
    expected.push_back ("Presets");
    expected.push_back ("Previous Preset");
    expected.push_back ("Processing Mode");
    expected.push_back ("Ratio");
    expected.push_back ("Redo");
    expected.push_back ("Release");
    expected.push_back (juce::String (juce::CharPointer_UTF8 ("Save as" "\xe2\x80\xa6")));
    expected.push_back ("Search Presets");
    expected.push_back ("Show User Presets Folder");
    expected.push_back ("Detector");
    if (channels == juce::AudioChannelSet::stereo())
        expected.insert (expected.end(), { "Stereo Placement", "Input Pan", "Output Pan", "Pan Mode" });
    expected.push_back ("Character");
    expected.push_back ("Switch to Compact view");
    expected.push_back ("Threshold Line");
    expected.push_back ("Timing Response inset");
    expected.push_back ("Transfer Curve inset");
    expected.push_back ("UI Scale");
    expected.push_back ("Undo");
    expected.push_back ("User");
    expected.push_back ("Utility");
    expected.push_back ("Vocals");
    std::sort (expected.begin(), expected.end());
    CHECK (listed == expected);
}

TEST_CASE ("Input and detector meter help names the reset key and knob help locates both outer rings")
{
    host::EditorHost host;
    auto meters = host.findAll<plugkit::ui::PeakMeter> ([] (auto&) { return true; });
    REQUIRE (meters.size() == 2);
    for (auto* meter : meters)
    {
        CHECK (staple::helpTextOf (*meter).contains ("Space"));
        CHECK (meter->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    }
    CHECK (staple::helpAt (&host.knob ("Ratio")).text.contains ("Knee on the outer ring"));
    CHECK (staple::helpAt (&host.knob ("Release")).text.contains ("Hold on the outer ring"));
}

TEST_CASE ("Release carries Hold and Auto Release, Ratio carries Knee and Colour has its own independent face power")
{
    host::EditorHost host;
    auto& main = host.expandedView().mainPanel();
    auto& release = main.releaseControl();
    CHECK (main.holdRing().getTitle() == "Hold");
    CHECK (main.holdRing().getBounds() == release.knob().getBounds());
    CHECK (release.isParentOf (&main.holdRing()));
    auto& autoRelease = main.autoReleaseButton();
    CHECK (autoRelease.getTitle() == "Auto Release");
    CHECK (release.isParentOf (&autoRelease));
    CHECK (autoRelease.getX() > release.knob().getBounds().getCentreX());
    CHECK (autoRelease.getBottom() < release.knob().getBounds().getCentreY());
    CHECK (release.getLocalBounds().contains (autoRelease.getBounds()));

    // The ring and the icon set their own parameters; the knob's stays.
    const float releaseBefore = host.value (parameters::releaseId);
    host.edit (parameters::holdId, 120.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (main.holdRing().getValue() - 120.0) < 0.5; }));
    CHECK (host.value (parameters::releaseId) == releaseBefore);
    const bool autoBefore = host.value (parameters::autoReleaseId) >= 0.5f;
    host::EditorHost::click (autoRelease);
    REQUIRE (host.settleUntil ([&] { return (host.value (parameters::autoReleaseId) >= 0.5f) != autoBefore; }));
    CHECK (autoRelease.getToggleState() != autoBefore);

    CHECK (main.colourKnob().getTitle() == "Colour");
    host.edit (parameters::colourId, 40.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (main.colourKnob().getValue() - 40.0) < 0.5; }));

    auto& face = main.colourKnob();
    REQUIRE (face.hasPowerToggle());
    CHECK (face.isPowerOn());
    pressIn (host, face, juce::KeyPress (juce::KeyPress::spaceKey));
    REQUIRE (host.settleUntil ([&] { return ! face.isPowerOn(); }));
    CHECK (host.value (parameters::colourEnabledId) == 0.0f);
    CHECK_THAT (host.value (parameters::colourId), Catch::Matchers::WithinAbs (40.0f, 0.001));
    pressIn (host, face, juce::KeyPress (juce::KeyPress::returnKey));
    REQUIRE (host.settleUntil ([&] { return face.isPowerOn(); }));
    CHECK (host.value (parameters::colourEnabledId) == 1.0f);
    auto& ratio = host.knob ("Ratio");
    auto& knee = main.kneeRing();
    CHECK (knee.getTitle() == "Knee");
    CHECK (knee.getBounds() == ratio.getBounds());
    CHECK (knee.getExplicitFocusOrder() == ratio.getExplicitFocusOrder() + 1);
    host.edit (parameters::kneeId, 12.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (knee.getValue() - 12.0) < 0.05; }));

    CHECK (host.findAll<staple::Knob> ([] (staple::Knob& k) { return k.isShowing() && (k.getTitle() == "Hold" || k.getTitle() == "Knee"); }).empty());
}

TEST_CASE ("The first Colour edit activates the stored amount and undo restores its bypass")
{
    const auto gesture = GENERATE (0, 1, 2, 3);
    CAPTURE (gesture);
    host::EditorHost host;
    auto& face = host.expandedView().mainPanel().colourKnob();
    host.edit (parameters::colourEnabledId, 0.0f);
    host.edit (parameters::colourId, 50.0f);
    host.settle();
    REQUIRE_FALSE (face.isPowerOn());
    auto& history = host.processor.session().editHistory();
    const auto steps = history.undoSteps();
    if (gesture == 0)
        host::EditorHost::drag (face, 36.0f);
    else if (gesture == 1)
    {
        juce::MouseWheelDetails wheel {};
        wheel.deltaY = 0.25f;
        face.mouseWheelMove (harness::mouseEvent (face, face.getFaceCentre()), wheel);
    }
    else if (gesture == 2)
    {
        REQUIRE (pressIn (host, face, juce::KeyPress (juce::KeyPress::upKey)));
        face.keyStateChanged (false);
    }
    else
        REQUIRE (face.commitTypedText ("62.5%"));

    REQUIRE (host.settleUntil ([&] { return face.isPowerOn() && host.value (parameters::colourId) > 50.0f; }));
    REQUIRE (history.undoSteps() == steps + 1);
    history.undo();
    host.settle();
    CHECK_FALSE (face.isPowerOn());
    CHECK_THAT (host.value (parameters::colourId), Catch::Matchers::WithinAbs (50.0f, 0.001));
}

TEST_CASE ("Colour automation, invalid or unchanged values and Home do not enable harmonics")
{
    host::EditorHost host;
    auto& face = host.expandedView().mainPanel().colourKnob();
    host.edit (parameters::colourEnabledId, 0.0f);
    host.edit (parameters::colourId, 50.0f);
    host.settle();
    REQUIRE_FALSE (face.isPowerOn());
    REQUIRE_FALSE (face.commitTypedText ("60 dB"));
    REQUIRE (face.commitTypedText ("50%"));
    CHECK_FALSE (face.isPowerOn());
    REQUIRE (pressIn (host, face, juce::KeyPress (juce::KeyPress::homeKey)));
    CHECK (host.value (parameters::colourId) == 0.0f);
    CHECK_FALSE (face.isPowerOn());
    host::EditorHost::drag (face, -35.0f);
    CHECK_FALSE (face.isPowerOn());
    host::EditorHost::drag (face, 0.0f);
    CHECK (face.isPowerOn());
}

TEST_CASE ("Colour entry preserves automation and stays off until a changed percentage is confirmed")
{
    host::EditorHost host;
    auto& face = host.expandedView().mainPanel().colourKnob();
    host.edit (parameters::colourEnabledId, 0.0f);
    host.edit (parameters::colourId, 50.f);
    host.settle();
    auto& history = host.processor.session().editHistory();
    const auto steps = history.undoSteps();
    const juce::KeyPress enter (juce::KeyPress::returnKey);
    auto open = [&] {
        REQUIRE (pressIn (host, face, juce::KeyPress (juce::KeyPress::F2Key)));
        REQUIRE (face.getKnobTooltip());
        REQUIRE (face.getKnobTooltip()->getEditor());
    };

    open();
    host.set (parameters::colourId, 75.f);
    host.settle();
    auto* tip = face.getKnobTooltip();
    REQUIRE (tip->getEditor());
    tip->getEditor()->keyPressed (enter);
    CHECK_FALSE (tip->isEditing());
    CHECK_FALSE (face.isPowerOn());
    CHECK_THAT (host.value (parameters::colourId), Catch::Matchers::WithinAbs (75.f, 0.001f));

    open();
    tip->getEditor()->setText ("60 dB");
    tip->getEditor()->keyPressed (enter);
    REQUIRE (tip->getEditor());
    CHECK (tip->getEditor()->getHighlightedText() == "60 dB");
    tip->getEditor()->setText ("60%");
    tip->getEditor()->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK_FALSE (tip->isEditing());
    CHECK_FALSE (face.isPowerOn());
    CHECK_THAT (host.value (parameters::colourId), Catch::Matchers::WithinAbs (75.f, 0.001f));
    CHECK (history.undoSteps() == steps);

    open();
    tip->getEditor()->setText ("60%");
    tip->getEditor()->keyPressed (enter);
    CHECK (face.isPowerOn());
    CHECK_THAT (host.value (parameters::colourId), Catch::Matchers::WithinAbs (60.f, 0.001f));
    REQUIRE (history.undoSteps() == steps + 1);
    history.undo();
    CHECK_FALSE (face.isPowerOn());
    CHECK_THAT (host.value (parameters::colourId), Catch::Matchers::WithinAbs (75.f, 0.001f));
}

TEST_CASE ("Each knob reads its value with its unit as its tooltip shows it: Ratio as 4:1 and infinity:1")
{
    host::EditorHost host;
    everythingAvailable (host);
    for (auto* knob : host.findAll<staple::Knob>())
    {
        CAPTURE (knob->getTitle());
        auto* handler = knob->getAccessibilityHandler();
        REQUIRE (handler != nullptr);
        REQUIRE (handler->getValueInterface() != nullptr);
        CHECK (handler->getValueInterface()->getCurrentValueAsString() == knob->tooltipValue());
        CHECK (knob->tooltipTitle() == knob->getTitle());
    }

    const auto spoken = [&host] (const juce::String& title) { return host.knob (title).getAccessibilityHandler()->getValueInterface()->getCurrentValueAsString(); };
    host.edit (parameters::ratioId, 4.0f);
    REQUIRE (host.settleUntil ([&] { return spoken ("Ratio") == "4:1"; }));
    host.edit (parameters::ratioId, std::numeric_limits<float>::infinity());
    REQUIRE (host.settleUntil ([&] { return spoken ("Ratio") == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1")); }));

    // What it reads, typed back, sets it.
    auto& ratio = host.knob ("Ratio");
    for (auto text : { "4 ms", "2 kHz", "4:2", "0", "-4", "4:1:1" })
        CHECK_FALSE (ratio.commitTypedText (text));
    CHECK (std::isinf (host.value (parameters::ratioId)));
    REQUIRE (ratio.commitTypedText ("2.5:1"));
    CHECK_THAT (host.value (parameters::ratioId), Catch::Matchers::WithinRel (2.5f, 1.0e-5f));
    REQUIRE (ratio.commitTypedText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1"))));
    CHECK (std::isinf (host.value (parameters::ratioId)));
}

TEST_CASE ("Tab walks the header, the display's view switch and Threshold Line, the Output Meter, the main panel with detector and footer, reaching every enabled control once with a focus ring; Shift+Tab walks it back")
{
    host::EditorHost host;
    everythingAvailable (host);
    // With Spectrum selected, so its controls and Key Listen are reached too; and collapsed,
    // so only its disclosure is.
    const bool open = GENERATE (true, false);
    CAPTURE (open);
    host.processor.setDisplayTab (open ? comp1::DisplayTab::spectrum : comp1::DisplayTab::level);
    REQUIRE (host.settleUntil ([&] { return host.expandedView().display().spectrumDisplay().isShowing() == open; }));
    host.settleAnimations();
    juce::Component::unfocusAllComponents();
    std::vector<juce::Component*> walked;
    for (int i = 0; i < 200; ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        REQUIRE (focused != nullptr);
        if (! walked.empty() && focused == walked.front())
            break;
        auto& eq = host.expandedView().display().spectrumDisplay().detectorDisplay();
        if (focused->getParentComponent() == &eq)
        {
            // A focused BandHandle is marked by the selected node itself.
            CHECK (eq.selection().contains (focused->getTitle().getTrailingIntValue()));
        }
        else
            CHECK (focused->hasFocusOutline());
        walked.push_back (focused);
    }
    juce::StringArray titles;
    for (auto* c : walked)
    {
        CAPTURE (c->getTitle());
        titles.add (c->getTitle());
    }
    CAPTURE (titles.joinIntoString (", "));
    // Each enabled control once.
    for (auto* control : host.findAll<juce::Component> ([] (juce::Component& c) { return isControl (c) && c.isShowing() && c.isEnabled() && c.getWantsKeyboardFocus(); }))
    {
        CAPTURE (control->getTitle());
        CHECK (std::count (walked.begin(), walked.end(), control) == 1);
    }
    // In order: the header's first, then these.
    juce::StringArray order { "Presets", "Global Bypass", "Level", "Curve", "Detector", "Key Listen" };
    if (! open) order.add ("Threshold Line");
    order.addArray (juce::StringArray { "Output Meter", "Attack", "Ratio", "Knee", "Auto Threshold", "Learn Threshold", "Threshold",
                                        "Auto Release", "Release", "Hold", "Colour" });
    for (auto* name : { "Band 1", "Band 2", "Band 3" })
        CHECK (titles.contains (name) == open);
    order.addArray (juce::StringArray { "Input", "Detection Source", "Character", "Stereo Placement", "Processing Mode", "Output", "Switch to Compact view",
                                        "UI Scale", "Hide help" });
    int last = -1;
    for (const auto& title : order)
    {
        CAPTURE (title);
        const int at = titles.indexOf (title, false, last + 1);
        CHECK (at > last);
        last = std::max (last, at);
    }

    // Shift+Tab, backwards.
    std::vector<juce::Component*> back;
    for (size_t i = 0; i < walked.size(); ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0)));
        back.push_back (juce::Component::getCurrentlyFocusedComponent());
    }
    // Focus is on the first again, so it starts from the last.
    CHECK (back == std::vector<juce::Component*> (walked.rbegin(), walked.rend()));
}

TEST_CASE ("A disabled control is skipped by Tab")
{
    host::EditorHost host;
    // Zero Latency, the Processing Mode popover open: Lookahead and Oversampling showing, disabled.
    host.edit (parameters::processingModeId, 0.0f);
    host.openProcessingModePopover();
    REQUIRE (host.settleUntil ([&] { return ! host.knob ("Lookahead").isEnabled(); }));
    juce::Component::unfocusAllComponents();
    for (int i = 0; i < 200; ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        REQUIRE (focused != nullptr);
        CHECK (focused->getTitle() != "Lookahead");
        CHECK (focused->getTitle() != "Oversampling");
        if (focused->getTitle() == "UI Scale")
            break;
    }
}

TEST_CASE ("The arrow keys step every knob within its range, a press or a held key with its repeats being one undo step")
{
    host::EditorHost host;
    everythingAvailable (host);
    auto& history = host.processor.session().editHistory();
    for (auto* knob : host.findAll<staple::Knob> ([] (staple::Knob& k) { return k.isShowing(); }))
    {
        CAPTURE (knob->getTitle());
        knob->grabKeyboardFocus();
        REQUIRE (knob->hasKeyboardFocus (false));
        // To the top and past it: it stays at the top.
        knob->setValue (knob->getMaximum(), juce::sendNotificationSync);
        host.settle();
        int steps = history.undoSteps();
        CHECK (host.press (juce::KeyPress (juce::KeyPress::upKey)));
        CHECK (juce::exactlyEqual (knob->getValue(), knob->getMaximum()));
        // Down, held with two repeats: three steps down, one undo step.
        steps = history.undoSteps();
        for (int i = 0; i < 3; ++i)
            CHECK (host.hold (juce::KeyPress (juce::KeyPress::downKey)));
        host.release();
        CHECK (knob->getValue() < knob->getMaximum());
        CHECK (history.undoSteps() == steps + 1);
        // To the bottom and past it.
        knob->setValue (knob->getMinimum(), juce::sendNotificationSync);
        CHECK (host.press (juce::KeyPress (juce::KeyPress::downKey)));
        CHECK (juce::exactlyEqual (knob->getValue(), knob->getMinimum()));
        knob->setValue (knob->getDoubleClickReturnValue(), juce::sendNotificationSync);
        everythingAvailable (host);
    }
}

TEST_CASE ("Space and Return toggle a toggle, and up and down step a choice, one undo step each")
{
    host::EditorHost host;
    everythingAvailable (host);
    auto& history = host.processor.session().editHistory();

    const juce::String toggle = GENERATE (as<juce::String> {}, "Auto Release", "Auto Gain");
    CAPTURE (toggle);
    auto& button = dynamic_cast<juce::Button&> (*controlsTitled (host, toggle).front());
    const bool was = button.getToggleState();
    int steps = history.undoSteps();
    pressIn (host, button, juce::KeyPress (juce::KeyPress::spaceKey));
    CHECK (button.getToggleState() != was);
    CHECK (history.undoSteps() == steps + 1);
    pressIn (host, button, juce::KeyPress (juce::KeyPress::returnKey));
    CHECK (button.getToggleState() == was);
    CHECK (history.undoSteps() == steps + 2);

    // Processing Mode last: its step back up is Zero Latency, where Oversampling is disabled.
    for (const juce::String choice : { "Character", "Detection Source", "Stereo Placement", "Oversampling", "Processing Mode" })
    {
        CAPTURE (choice);
        auto& id = choice == "Character"             ? parameters::characterId
                   : choice == "Stereo Placement"        ? parameters::stereoPlacementId
                   : choice == "Detection Source"        ? parameters::detectionSourceId
                   : choice == "Processing Mode"         ? parameters::processingModeId
                                                         : parameters::oversamplingId;
        auto& parameter = host.parameter (id);
        auto& control = *controlsTitled (host, choice).front();
        // From its first choice, down to the next and back up.
        host.edit (id, 0.0f);
        host.settle();
        steps = history.undoSteps();
        pressIn (host, control, juce::KeyPress (juce::KeyPress::downKey));
        CHECK (plainOf (parameter) == 1.0f);
        CHECK (history.undoSteps() == steps + 1);
        pressIn (host, control, juce::KeyPress (juce::KeyPress::upKey));
        CHECK (plainOf (parameter) == 0.0f);
        CHECK (history.undoSteps() == steps + 2);
    }
}

TEST_CASE ("Detection Source keeps Spectrum visible across Internal, External and back")
{
    host::EditorHost host;
    openDetection (host);
    auto& parameter = host.parameter (parameters::detectionSourceId);
    const auto controls = controlsTitled (host, "Detection Source");
    REQUIRE (controls.size() == 1);
    auto& control = *controls.front();

    // Start on Internal: the source the host ships, so the view stays.
    host.edit (parameters::detectionSourceId, 0.0f);
    host.settle();
    CHECK (plainOf (parameter) == 0.0f);
    CHECK (host.expandedView().display().spectrumDisplay().isShowing());

    // Internal to External: the source really changed and the view stays.
    pressIn (host, control, juce::KeyPress (juce::KeyPress::downKey));
    host.settle();
    CHECK (plainOf (parameter) == 1.0f);
    CHECK (host.expandedView().display().spectrumDisplay().isShowing());

    // External back to Internal: the source changed again and the view stays.
    pressIn (host, control, juce::KeyPress (juce::KeyPress::upKey));
    host.settle();
    CHECK (plainOf (parameter) == 0.0f);
    CHECK (host.expandedView().display().spectrumDisplay().isShowing());
}

TEST_CASE ("Character changes only the response and protects custom controls in both views")
{
    host::EditorHost host;
    host.showView (GENERATE (false, true));
    host.edit (parameters::thresholdId, -27.0f);
    host.edit (parameters::ratioId, 6.0f);
    host.edit (parameters::attackId, 32.0f);
    host.edit (parameters::colourEnabledId, 1.0f);
    host.edit (parameters::colourId, 0.75f);
    host.edit (parameters::detectionHighPassOnId, 1.0f);
    host.settle();
    auto& chip = host.footer().characterSelector().chip();
    auto& history = host.processor.session().editHistory();
    const auto steps = history.undoSteps();
    std::map<juce::AudioProcessorParameter*, float> before;
    for (auto* parameter : host.processor.getParameters())
        before.emplace (parameter, parameter->getValue());
    auto& character = host.parameter (parameters::characterId);
    const auto verify = [&] (int index) {
        CHECK (plainOf (character) == static_cast<float> (index));
        for (auto [parameter, value] : before)
            if (parameter != &character)
            {
                CAPTURE (parameter->getName (100));
                CHECK (parameter->getValue() == value);
            }
    };
    chip.pick (2);
    REQUIRE (history.undoSteps() == steps + 1);
    verify (2);
    chip.pick (2);
    CHECK (history.undoSteps() == steps + 1);
    history.undo();
    verify (0);
    chip.pick (0);
    CHECK (history.undoSteps() == steps);
    history.redo();
    verify (2);
}

TEST_CASE ("The detector uses node cards without a second toolbar and the main panel needs no Advanced switch")
{
    host::EditorHost host;
    everythingAvailable (host);
    for (const auto* title : { "Low Cut", "Free Band", "High Cut" })
        CHECK (controlsTitled (host, title).empty());
    CHECK (controlsTitled (host, "Detection Free Band Shape").empty());
    auto& sections = *host.expandedView().mainPanel().getParentComponent();
    const auto pills = host.findAll<staple::PillButton> ([&sections] (staple::PillButton& p) { return p.isShowing() && sections.isParentOf (&p); });
    juce::StringArray texts;
    for (auto* pill : pills) texts.add (pill->getButtonText());
    CHECK_FALSE (texts.contains ("Follow"));
    CHECK_FALSE (texts.contains ("Show advanced"));
    CHECK (host.findAll<juce::Button> ([] (juce::Button& button) { return button.getTitle() == "Advanced controls"; }).empty());
}

TEST_CASE ("Up and down held on a choice chip (the Processing Mode popover's Oversampling) step its choice, one undo step with their repeats, as on a choice; left and right don't step it")
{
    host::EditorHost host;
    everythingAvailable (host);
    auto& history = host.processor.session().editHistory();
    auto& parameter = host.parameter (parameters::oversamplingId);
    auto& chip = host.showing<staple::ChoiceChip> ("Oversampling");
    host.edit (parameters::oversamplingId, 0.0f);
    host.settle();
    chip.grabKeyboardFocus();
    REQUIRE (chip.hasKeyboardFocus (false));

    // Down, held with a repeat: two steps, one undo step.
    int steps = history.undoSteps();
    CHECK (host.hold (juce::KeyPress (juce::KeyPress::downKey)));
    CHECK (host.hold (juce::KeyPress (juce::KeyPress::downKey)));
    host.release();
    CHECK (plainOf (parameter) == 2.0f);
    CHECK (history.undoSteps() == steps + 1);
    // Then up, pressed and released: a step of its own.
    CHECK (host.press (juce::KeyPress (juce::KeyPress::upKey)));
    CHECK (plainOf (parameter) == 1.0f);
    CHECK (history.undoSteps() == steps + 2);

    // Left and right leave it.
    steps = history.undoSteps();
    host.press (juce::KeyPress (juce::KeyPress::rightKey));
    host.press (juce::KeyPress (juce::KeyPress::leftKey));
    CHECK (plainOf (parameter) == 1.0f);
    CHECK (history.undoSteps() == steps);
}

namespace
{

// The Compact View shown, by the footer's switch, in High Quality so Lookahead and Oversampling are enabled.
void showCompactView (host::EditorHost& host)
{
    host.edit (parameters::processingModeId, 1.0f);
    host::EditorHost::click (host.expandedView().viewSwitch());
    REQUIRE (host.settleUntil ([&] { return host.expandedView().shownView() == comp1::View::compact && ! host.processingModeReadout().isNotApplied(); }));
}

const std::set<juce::String> compactParameters { "Ratio", "Knee", "Release", "Hold", "Auto Release", "Auto Threshold", "Threshold", "Global Bypass",
    "Character", "Stereo Placement", "Detection Source", "Output Gain", "Mix", "Auto Gain", "Processing Mode", "Lookahead", "Oversampling", "Output Pan", "Pan Mode", "Phase Invert" };

} // namespace

TEST_CASE ("Compact offers direct control of dynamics, character, stereo placement, detection source and shared popovers")
{
    host::EditorHost host;
    showCompactView (host);
    host.openOutputPopover();
    host.openProcessingModePopover();
    std::set<juce::String> found;
    for (auto* each : host.processor.getParameters())
    {
        auto& parameter = dynamic_cast<juce::RangedAudioParameter&> (*each);
        const auto name = parameter.getName (100);
        CAPTURE (name);
        const auto controls = controlsTitled (host, name);
        if (! compactParameters.contains (name))
        {
            CHECK (controls.empty());
            continue;
        }
        found.insert (name);
        REQUIRE (controls.size() == 1);
        auto& control = *controls.front();
        REQUIRE (control.isEnabled());

        const float before = parameter.getValue();
        changeByMouse (control, parameter);
        CHECK_FALSE (juce::exactlyEqual (parameter.getValue(), before));
        host.settle();

        const float byMouse = parameter.getValue();
        if (changeByKeys (host, control, parameter))
            CHECK_FALSE (juce::exactlyEqual (parameter.getValue(), byMouse));
        // Back where it was for the next, in High Quality.
        host.edit (parameter.getParameterID(), parameter.convertFrom0to1 (before));
        host.edit (parameters::processingModeId, 1.0f);
        REQUIRE (host.settleUntil ([&] {
            return host.showing<juce::Component> ("Oversampling").isEnabled() && host.showing<plugkit::ui::OutputToggle> ("Auto Gain").isEnabled();
        }));
    }
    CHECK (found == compactParameters);
}

TEST_CASE ("Every control in the Compact View has an accessible name, its own title, none a word the glossary avoids, on stereo and on mono")
{
    host::EditorHost host;
    const auto channels = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    CAPTURE (channels.getDescription());
    host.editor.reset();
    harness::useLayout (host.processor, channels);
    host.reopen();
    showCompactView (host);
    // The Preset browser's names too, with a User Preset in it.
    auto& session = host.processor.session();
    REQUIRE (session.presetLibrary().save ("Lead Vocal", session.presetState()));
    auto& presets = host.showing<juce::Button> ("Presets");
    REQUIRE (presets.onClick != nullptr);
    presets.onClick();
    host.settleAnimations();
    auto names = accessibleNames (*host.editor);
    // And the output popover's, and the Processing Mode popover's.
    host.footer().inputReadout().onClick();
    host.settle();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    host.openOutputPopover();
    host.openProcessingModePopover();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;

    const auto glossary = readGlossary();
    std::vector<juce::String> listed;
    for (const auto& [name, components] : names)
    {
        CAPTURE (name, components.size());
        CHECK (name.isNotEmpty());
        if (! isFactoryGroup (name))
            CHECK (avoidedIn (name, glossary).isEmpty());
        // Titled on purpose, not by JUCE falling back to a button's text.
        for (auto* c : components)
            CHECK (c->getTitle() == name);
        listed.push_back (name);
    }
    // The shared output meter exposes a clip light per channel.
    std::vector<juce::String> expected { "A/B Compare",
                                               "Auto Gain",
                                               "Auto Release",
                                               "Auto Threshold",
                                               "Bass",
                                               "Close Preset browser",
                                               "Character", "Detection Source", "Key Listen", "Ratio", "Hold", "Threshold",

                                               "Copy A to B",
                                               "Drums",
                                               "Factory",
                                               "Gain Reduction",
                                               "Global Bypass",
                                               "Guitar",
                                               "Hide help",
                                               "Input",
                                               "Input Gain",
                                               "Keys",
                                               "Knee",
                                               "Learn Threshold",
                                               "Level and Gain Reduction Graph",
                                               juce::String (juce::CharPointer_UTF8 ("Load Preset File" "\xe2\x80\xa6")),
                                               "Lookahead",
                                               "Mix",
                                               "Mix Bus",
                                               "Next Preset",
                                               "Output",
                                               "Output Gain",
                                               "Oversampling",
                                               "Phase Invert",
                                               "Presets",
                                               "Previous Preset",
                                               "Processing Mode",
                                               "Redo",
                                               "Release",
                                               juce::String (juce::CharPointer_UTF8 ("Save as" "\xe2\x80\xa6")),
                                               "Search Presets",
                                               "Show User Presets Folder",
                                               "Switch to Full view",
                                               "Threshold Line",
                                               "UI Scale",
                                               "Undo",
                                               "User",
                                               "Utility",
                                               "Vocals",
    };
    if (channels == juce::AudioChannelSet::stereo())
        expected.insert (expected.end(), { "Stereo Placement", "Input Pan", "Output Pan", "Pan Mode" });
    std::sort (expected.begin(), expected.end());
    const auto beforeClose = std::find (expected.begin(), expected.end(), "Close Preset browser");
    if (channels == juce::AudioChannelSet::stereo())
        expected.insert (beforeClose, { "Clip Light Left", "Clip Light Right" });
    else
        expected.insert (beforeClose, "Clip Light");
    CHECK (listed == expected);
}

TEST_CASE ("Tab walks the Compact View: the header, the compact controls, and the footer, reaching every enabled control once with a focus ring; Shift+Tab walks it back")
{
    host::EditorHost host;
    showCompactView (host);
    juce::Component::unfocusAllComponents();
    std::vector<juce::Component*> walked;
    for (int i = 0; i < 100; ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey)));
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        REQUIRE (focused != nullptr);
        if (! walked.empty() && focused == walked.front())
            break;
        walked.push_back (focused);
    }
    juce::StringArray titles;
    for (auto* c : walked)
    {
        CAPTURE (c->getTitle());
        CHECK (c->isShowing());
        CHECK (c->hasFocusOutline());
        titles.add (c->getTitle());
    }
    CAPTURE (titles.joinIntoString (", "));
    // Each enabled control once; the Gain Reduction meter is no stop.
    for (auto* control : host.findAll<juce::Component> ([] (juce::Component& c) { return isControl (c) && c.isShowing() && c.isEnabled() && c.getWantsKeyboardFocus(); }))
    {
        CAPTURE (control->getTitle());
        CHECK (std::count (walked.begin(), walked.end(), control) == 1);
    }
    CHECK_FALSE (titles.contains ("Gain Reduction"));
    const juce::StringArray order { "Presets", "Global Bypass", "Input", "Key Listen", "Threshold Line", "Output Meter",
                                    "Ratio", "Knee", "Auto Threshold", "Learn Threshold", "Threshold", "Auto Release", "Release", "Hold",
                                    "Input", "Detection Source", "Character", "Stereo Placement", "Processing Mode", "Output",
                                    "Switch to Full view", "UI Scale", "Hide help" };
    int last = -1;
    for (const auto& title : order)
    {
        CAPTURE (title);
        const int at = titles.indexOf (title, false, last + 1);
        CHECK (at > last);
        last = std::max (last, at);
    }

    // Shift+Tab, backwards.
    std::vector<juce::Component*> back;
    for (size_t i = 0; i < walked.size(); ++i)
    {
        REQUIRE (host.press (juce::KeyPress (juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0)));
        back.push_back (juce::Component::getCurrentlyFocusedComponent());
    }
    CHECK (back == std::vector<juce::Component*> (walked.rbegin(), walked.rend()));
}

TEST_CASE ("The Expanded View's knob readouts write values as eq1 does: dB to a tenth with its sign, ms to a tenth under 100 ms and whole from there, seconds from 1 s, Ratio as 4:1, percent whole")
{
    host::EditorHost host;
    const auto readout = [&host] (const juce::String& id, double plain) { return comp1::controls::readoutValue (host.parameter (id), plain); };
    const juce::String minus { juce::CharPointer_UTF8 ("\xe2\x88\x92") };
    CHECK (readout (parameters::thresholdId, -18.0) == minus + "18.0 dB");
    CHECK (readout (parameters::attackId, 10.0) == "10.0 ms");
    CHECK (readout (parameters::releaseId, 250.0) == "250 ms");
    CHECK (readout (parameters::releaseId, 1200.0) == "1.20 s");
    CHECK (readout (parameters::ratioId, 4.0) == "4:1");
    CHECK (readout (parameters::colourId, 100.0) == "100%");
}

TEST_CASE ("Comp1 uses the refined main controls and independent hairline rings")
{
    host::EditorHost host;
    auto& panel = host.expandedView().mainPanel();
    auto& primary = panel.compControl().knob();
    CHECK (primary.getLook() == staple::Knob::Look::refined);
    CHECK (primary.getDiameter() == staple::tokens::knob::refined::wheelCompact);
    CHECK (primary.paintFaceContent != nullptr);
    CHECK_FALSE (primary.getGlyph().has_value());
    const auto centre = panel.getLocalArea (&primary, primary.getLocalBounds()).getCentre();
    CHECK (centre.x == panel.getWidth() / 2);
    CHECK (centre.y == panel.wheelCentreY());
    CHECK (panel.attackControl().getRight() <= panel.ratioControl().getX());
    CHECK (panel.ratioControl().getRight() <= panel.compControl().getX());
    CHECK (panel.compControl().getRight() <= panel.releaseControl().getX());
    for (auto* hero : { &panel.attackControl(), &panel.releaseControl() })
    {
        CHECK (hero->knob().getLook() == staple::Knob::Look::refined);
        CHECK (hero->knob().getGlyph().has_value());
    }
    CHECK (panel.holdRing().getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (panel.kneeRing().getStyle() == staple::ParameterRing::Style::hairline);
}

TEST_CASE ("Adjusting Ratio keeps Auto tracking on the dial and curve. Grabbing Threshold takes over")
{
    host::EditorHost host;
    host.processor.setDisplayTab (comp1::DisplayTab::curve);
    auto& inset = host.expandedView().display().transferCurveInset();
    REQUIRE (host.settleUntil ([&] { return inset.isShowing(); }));
    host.processor.setAutoThreshold (true);
    const auto before = host.value (parameters::ratioId);
    host::EditorHost::drag (host.knob ("Ratio"), 20.0f);
    REQUIRE (host.value (parameters::ratioId) > before);
    CHECK (host.processor.autoThresholdOn());
    const auto dial = host.value (parameters::ratioId);
    REQUIRE (pressIn (host, inset, juce::KeyPress (juce::KeyPress::upKey)));
    CHECK (host.value (parameters::ratioId) > dial);
    CHECK (host.processor.autoThresholdOn());
    REQUIRE (pressIn (host, inset, juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK_FALSE (host.processor.autoThresholdOn());
}
