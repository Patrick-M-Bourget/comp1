// The Expanded View's controls: one for each host parameter, what a screen reader and the tooltips read, Tab's order and
// the keys; and the Compact View's: its own host parameters' controls, the footer's and the output popover's, the
// names a screen reader reads and Tab's order.

#include "EditorHost.h"
#include "Footer.h"
#include "plugkit/ui/FooterPopoverFrame.h"
#include "plugkit/ui/FooterReadout.h"
#include "plugkit/ui/PopoverSlider.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"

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
// readout reads a setting, titled by it ("Saturation"), but isn't its control, so it is left out.
std::vector<juce::Component*> controlsTitled (host::EditorHost& host, const juce::String& title)
{
    return host.findAll<juce::Component> ([&title] (juce::Component& c) {
        return isControl (c) && c.isShowing() && c.getTitle() == title && (title.startsWith ("Detection ") || dynamic_cast<plugkit::ui::FooterReadout*> (&c) == nullptr);
    });
}

void openDetection (host::EditorHost& host)
{

    host.processor.setDisplayTab (comp1::DisplayTab::spectrum);
    REQUIRE (host.settleUntil ([&] { return host.expandedView().display().spectrumDisplay().isShowing(); }));
    host.settleAnimations();
}

using Band = comp1::DetectionHandles::Band;

void selectFor (host::EditorHost& host, const juce::String& name)
{
    if (name.startsWith ("Detection "))
        host.expandedView().display().spectrumDisplay().selectBand (
            name.startsWith ("Detection Free") ? Band::freeBand : name.startsWith ("Detection Low") ? Band::lowPass : Band::highPass);
}

void openGate (host::EditorHost& host)
{
    auto& tab = host.expandedView().gateTab();
    REQUIRE (tab.isShowing());
    tab.setOpen (true);
    host.settleAnimations();
    REQUIRE (host.showing<staple::ThresholdFader> ("Gate Threshold").isShowing());
}

// Every control can be: the output popover, the stereo popover and the Processing Mode popover open (so Output Gain,
// Auto Gain, the Limiter and Ceiling; Stereo Placement and Stereo Link; and Lookahead and Oversampling show),
// Spectrum selected (so Knee, Hold, Range, Saturation Position, the rest of the Gate and the
// Detection controls show), Comp Follow off (so Threshold and Ratio are set directly), High Quality (so Lookahead and
// Oversampling are), on a stereo track (so Stereo Placement and Stereo Link are). The Expanded View's Saturation and
// Drive are the Character section's.
void everythingAvailable (host::EditorHost& host)
{
    host.edit (parameters::saturationId, 1.0f);
    host.edit (parameters::detectionHighPassOnId, 1.0f);
    host.edit (parameters::detectionBandOnId, 1.0f);
    host.edit (parameters::detectionLowPassOnId, 1.0f);
    openDetection (host);
    host.edit (parameters::gateId, 1.0f);
    openGate (host);
    host.edit (parameters::limiterId, 1.0f);
    host.edit (parameters::dryId, -6.0f);
    host.openOutputPopover();
    host.openStereoPopover();
    host.openProcessingModePopover();
    host.edit (parameters::processingModeId, 1.0f);
    host.edit (parameters::compFollowId, 0.0f);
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
            if (auto* k = dynamic_cast<staple::Knob*> (&c); k != nullptr && top->getLocalArea (k, k->getLocalBounds()) == area)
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
    else if (auto* reading = dynamic_cast<plugkit::ui::FooterReadout*> (&control))
    {
        const auto start = reading->getLocalBounds().getCentre().toFloat();
        const auto end = start.translated (0, parameter.getValue() < 0.5f ? -65.0f : 65.0f);
        const auto mods = juce::ModifierKeys::leftButtonModifier;
        reading->mouseDown (harness::mouseEvent (*reading, start, mods));
        reading->mouseDrag (harness::mouseEvent (*reading, end, mods, start));
        reading->mouseUp (harness::mouseEvent (*reading, end, {}, start));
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

// Changes it by the keys: an arrow for a knob, a slider or a choice, Space for a button. The Style chip, which has no steps (each
// would write a Style's defaults), instead opens its menu on Return, where a pick is the mouse's: false then, once the
// menu has opened, and closed again.
bool changeByKeys (host::EditorHost& host, juce::Component& control, juce::RangedAudioParameter& parameter)
{
    if (dynamic_cast<staple::ChoiceChip*> (&control) != nullptr && control.getTitle() == "Style")
    {
        pressIn (host, control, juce::KeyPress (juce::KeyPress::returnKey));
        REQUIRE (host.settleUntil ([] { return harness::openMenu() != nullptr; }));
        juce::PopupMenu::dismissAllActiveMenus();
        REQUIRE (host.settleUntil ([] { return harness::openMenu() == nullptr; }));
        return false;
    }
    if (dynamic_cast<juce::Slider*> (&control) != nullptr || dynamic_cast<juce::ComboBox*> (&control) != nullptr
        || dynamic_cast<staple::ChoiceChip*> (&control) != nullptr || dynamic_cast<plugkit::ui::FooterReadout*> (&control) != nullptr)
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
        selectFor (host, name);
        // Comp Mode operates two parameters. The Level line and the wheel share Threshold.
        if (name == "Comp Follow" || name == "Threshold") continue;
        if (name == "Comp") { host.processor.followComp(); host.settle(); }
        const auto controls = controlsTitled (host, name == "Range" ? "Max GR" : name);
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
        // Back where it was for the next, so Comp Follow and Processing Mode leave the rest available.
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
    CHECK (names.count ("Detection Audition") == 1);
    // The opener changes its accessible name when the card opens.
    REQUIRE (names.count ("Show Gate") == 1);
    CHECK (names.at ("Show Gate").front()->getTitle() == "Show Gate");
    names.erase ("Show Gate");
    // Open, its controls too, Detection Audition among them.
    openDetection (host);
    openGate (host);
    for (auto band : { Band::highPass, Band::freeBand, Band::lowPass })
    {
        host.expandedView().display().spectrumDisplay().selectBand (band);
        for (const auto& [name, components] : accessibleNames (*host.editor))
            names[name] = components;
    }
    // The Curve view's insets, then the Level view again.
    auto& display = host.expandedView().display();
    host::EditorHost::click (display.viewSwitch().segment (1));
    host.settleAnimations();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    host::EditorHost::click (display.viewSwitch().segment (0));
    host.settleAnimations();
    // And the output popover's, the Saturation popover's, the stereo popover's and the Processing Mode popover's.
    host.edit (parameters::limiterId, 1.0f);
    host.edit (parameters::dryId, -6.0f);
    host.footer().inputReadout().onClick();
    host.settle();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    host.openOutputPopover();
    host.openSaturationPopover();
    host.openStereoPopover();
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
    expected.push_back ("Ceiling");
    if (channels == juce::AudioChannelSet::stereo())
    {
        expected.push_back ("Clip Light Left");
        expected.push_back ("Clip Light Right");
    }
    else
        expected.push_back ("Clip Light");
    expected.push_back ("Close Preset browser");
    expected.push_back ("Colour");
    expected.push_back ("Comp");
    expected.push_back ("Learn Threshold");
    expected.push_back ("Comp Control");
    expected.push_back ("Input");
    expected.push_back ("Input Gain");
    expected.push_back ("Input Pan");
    expected.push_back ("Mix");
    expected.push_back ("Detector Level");
    expected.push_back ("Copy A to B");
    expected.push_back ("Curve");
    expected.push_back ("Low Cut");
    expected.push_back ("Free Band");
    expected.push_back ("High Cut");
    expected.push_back ("Detection Audition");
    expected.push_back ("Detection Free Band");
    expected.push_back ("Detection Free Band Frequency");
    expected.push_back ("Detection Free Band Gain");
    expected.push_back ("Detection Free Band Q");
    expected.push_back ("Detection Free Band Shape");
    expected.push_back ("Detection High-Pass");
    expected.push_back ("Detection High-Pass Frequency");
    expected.push_back ("Detection High-Pass Slope");
    expected.push_back ("Detection Low-Pass");
    expected.push_back ("Detection Low-Pass Frequency");
    expected.push_back ("Detection Low-Pass Slope");
    expected.push_back ("Detection Source");
    expected.push_back ("Drive");
    expected.push_back ("Drums");
    expected.push_back ("Dry");
    expected.push_back ("Factory");
    expected.push_back ("Gain Reduction");
    expected.push_back ("Gate");
    expected.push_back ("Gate Attack");
    expected.push_back ("Gate Hold");
    expected.push_back ("Gate Position");
    expected.push_back ("Gate Range");
    expected.push_back ("Gate Release");
    expected.push_back ("Gate Threshold");
    expected.push_back ("Gate controls");
    expected.push_back ("Global Bypass");
    expected.push_back ("Guitar");
    expected.push_back ("Hide Gate");
    expected.push_back ("Hide help");
    expected.push_back ("Hold");
    expected.push_back ("Keys");
    expected.push_back ("Knee");
    expected.push_back ("Level");
    expected.push_back ("Level and Gain Reduction Graph");
    expected.push_back ("Limiter");
    expected.push_back (juce::String (juce::CharPointer_UTF8 ("Load Preset File" "\xe2\x80\xa6")));
    expected.push_back ("Lookahead");
    expected.push_back ("Master");
    expected.push_back ("Mix Bus");
    expected.push_back ("Next Preset");
    expected.push_back ("Output");
    expected.push_back ("Output Gain");
    expected.push_back ("Output Pan");
    expected.push_back ("Oversampling");
    expected.push_back ("Pan Mode");
    expected.push_back ("Phase Invert");
    expected.push_back ("Presets");
    expected.push_back ("Previous Preset");
    expected.push_back ("Processing Mode");
    expected.push_back ("Max GR");
    expected.push_back ("Ratio");
    expected.push_back ("Redo");
    expected.push_back ("Release");
    expected.push_back ("Saturation");
    expected.push_back ("Saturation Position");
    expected.push_back (juce::String (juce::CharPointer_UTF8 ("Save as" "\xe2\x80\xa6")));
    expected.push_back ("Search Presets");
    expected.push_back ("Show User Presets Folder");
    expected.push_back ("Detector");
    expected.push_back ("Stereo");
    expected.push_back ("Stereo Link");
    expected.push_back ("Stereo Placement");
    expected.push_back ("Style");
    expected.push_back ("Switch to Compact view");
    expected.push_back ("Threshold Line");
    expected.push_back ("Timing Response inset");
    expected.push_back ("Transfer Curve inset");
    expected.push_back ("UI Scale");
    expected.push_back ("Undo");
    expected.push_back ("User");
    expected.push_back ("Utility");
    expected.push_back ("Vocals");
    expected.push_back ("Wet");
    std::sort (expected.begin(), expected.end());
    CHECK (listed == expected);
}

TEST_CASE ("Multi-function knobs: Release carries Hold on its ring with Auto Release at its upper right, Drive carries Colour, Ratio carries Knee on the main row, and Gate Release carries Gate Hold; each ring is its own control, read as its parameter")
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

    CHECK (main.colourRing().getTitle() == "Colour");
    host.edit (parameters::colourId, 40.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (main.colourRing().getValue() - 40.0) < 0.5; }));

    openGate (host);
    // In the Gate section, Gate Hold next after Gate Release, over it.
    for (const auto& [knobTitle, ringTitle] : { std::pair { "Gate Release", "Gate Hold" } })
    {
        CAPTURE (ringTitle);
        const auto knobs = host.findAll<staple::Knob> ([&] (staple::Knob& k) { return k.getTitle() == knobTitle; });
        const auto rings = host.findAll<staple::ParameterRing> ([&] (staple::ParameterRing& r) { return r.getTitle() == ringTitle; });
        REQUIRE (knobs.size() == 1);
        REQUIRE (rings.size() == 1);
        CHECK (rings.front()->getBounds() == knobs.front()->getBounds());
        CHECK (rings.front()->getExplicitFocusOrder() == knobs.front()->getExplicitFocusOrder() + 1);
    }
    // Knee on Ratio's ring in the Compressor's panel, its one knob, next after Ratio in Tab's order.
    auto& ratio = host.knob ("Ratio");
    auto& knee = main.kneeRing();
    CHECK (knee.getTitle() == "Knee");
    CHECK (main.rangeRing().getBounds() == main.compControl().knob().getBounds());
    CHECK (knee.getBounds() == ratio.getBounds());
    CHECK (knee.getExplicitFocusOrder() == ratio.getExplicitFocusOrder() + 1);
    host.edit (parameters::kneeId, 12.0f);
    REQUIRE (host.settleUntil ([&] { return std::abs (knee.getValue() - 12.0) < 0.05; }));

    // Hold, Gate Range, Colour and Knee have no knobs of their own any more.
    CHECK (host.findAll<staple::Knob> ([] (staple::Knob& k) { return k.isShowing() && (k.getTitle() == "Hold" || k.getTitle() == "Gate Range" || k.getTitle() == "Colour" || k.getTitle() == "Knee"); }).empty());
}

TEST_CASE ("Each knob reads its value with its unit as its tooltip shows it: Ratio as 4:1 and infinity:1, Ceiling in dBFS")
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
    host.edit (parameters::ceilingId, -3.0f);
    // In the shared output popover, Ceiling reads as its parameter's text, as plugkit's knobs do across the suite.
    REQUIRE (host.settleUntil ([&] { return spoken ("Ceiling") == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "3.00 dBFS")); }));

    // What it reads, typed back, sets it.
    auto& ratio = host.knob ("Ratio");
    REQUIRE (ratio.commitTypedText ("2.5:1"));
    CHECK_THAT (host.value (parameters::ratioId), Catch::Matchers::WithinRel (2.5f, 1.0e-5f));
    REQUIRE (ratio.commitTypedText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1"))));
    CHECK (std::isinf (host.value (parameters::ratioId)));
    REQUIRE (host.knob ("Ceiling").commitTypedText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "6.00 dBFS"))));
    CHECK_THAT (host.value (parameters::ceilingId), Catch::Matchers::WithinAbs (-6.0f, 1.0e-4));
    REQUIRE (host.knob ("Ceiling").commitTypedText ("-9 dBFS"));
    CHECK_THAT (host.value (parameters::ceilingId), Catch::Matchers::WithinAbs (-9.0f, 1.0e-4));
}

TEST_CASE ("Tab walks the header, the display's view switch and Threshold Line, the Output Meter, the main panel with the gate, detector and footer, reaching every enabled control once with a focus ring; Shift+Tab walks it back")
{
    host::EditorHost host;
    everythingAvailable (host);
    // With Spectrum selected, so its controls and Detection Audition are reached too; and collapsed,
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
        walked.push_back (focused);
    }
    juce::StringArray titles;
    for (auto* c : walked)
    {
        CAPTURE (c->getTitle());
        CHECK (c->hasFocusOutline());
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
    // Timing comes before Comp. The Gate card owns a separate sequence from its opener.
    juce::StringArray order { "Presets", "Global Bypass", "Level", "Curve", "Detector", open ? "Detection Audition" : "Threshold Line", "Output Meter",
                              "Attack", "Auto Release", "Release", "Hold", "Auto Threshold", "Learn Threshold", "Comp", "Max GR",
                              "Ratio", "Knee", "Saturation", "Drive", "Colour", "Gate controls", "Hide Gate" };
    int lastGate = -1;
    for (const auto* title : { "Gate Threshold", "Gate Position", "Gate", "Gate Range", "Gate Attack", "Gate Release", "Gate Hold" })
    {
        CAPTURE (title);
        const int at = titles.indexOf (title);
        CHECK (at > lastGate);
        lastGate = std::max (lastGate, at);
    }
    CHECK (titles.contains ("Detection High-Pass") == open);
    CHECK (titles.contains ("Detection High-Pass Frequency") == open);
    order.addArray (juce::StringArray { "Input", "Style", "Comp Control", "Detection Source", "Saturation Position", "Processing Mode", "Stereo", "Output", "Switch to Compact view",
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
        CHECK (focused->getTitle() != "Drive");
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

    const juce::String toggle = GENERATE (as<juce::String> {}, "Gate", "Auto Release", "Saturation", "Auto Gain", "Limiter", "Detection High-Pass", "Detection Free Band");
    CAPTURE (toggle);
    selectFor (host, toggle);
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
    for (const juce::String choice : { "Gate Position", "Saturation Position", "Detection Source", "Detection Free Band Shape", "Stereo Placement", "Oversampling", "Processing Mode" })
    {
        CAPTURE (choice);
        selectFor (host, choice);
        auto& id = choice == "Gate Position"             ? parameters::gatePositionId
                   : choice == "Detection Free Band Shape" ? parameters::detectionBandShapeId
                   : choice == "Stereo Placement"        ? parameters::stereoPlacementId
                   : choice == "Saturation Position"     ? parameters::saturationPositionId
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

TEST_CASE ("Spectrum exposes one active band switch and the panel pills fit their labels")
{
    host::EditorHost host;
    everythingAvailable (host);
    for (const auto* title : { "Detection High-Pass", "Detection Low-Pass", "Detection Free Band" })
    {
        selectFor (host, title);
        auto& toggle = host.showing<staple::IconButton> (title);
        CHECK (toggle.getWidth() >= 16);
    }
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

// The host parameters with a control in the Compact View in Clean, the default Style: its Compact Slots' four and Comp,
// the footer's, then the output popover's, then the Processing Mode popover's.
const std::set<juce::String> compactParameters { "Attack",    "Knee",      "Release",         "Auto Release", "Auto Threshold", "Comp", "Global Bypass",
                                                 "Style",     "Output Gain", "Mix", "Auto Gain",       "Limiter",      "Ceiling", "Dry",
                                                 "Wet",       "Processing Mode", "Lookahead", "Oversampling", "Output Pan",
                                                 "Pan Mode",  "Phase Invert" };

} // namespace

TEST_CASE ("In the Compact View in Clean, its Compact Slots' four, Comp, the footer's two, the output popover's nine and the Processing Mode popover's three each have exactly one showing control, titled with its name, that changes it by mouse and by keys; no other host parameter has one")
{
    host::EditorHost host;
    showCompactView (host);
    host.edit (parameters::compFollowId, 0.0f);
    host.edit (parameters::limiterId, 1.0f);
    host.edit (parameters::dryId, -6.0f);
    host.openOutputPopover();
    host.openProcessingModePopover();
    std::set<juce::String> found;
    for (auto* each : host.processor.getParameters())
    {
        auto& parameter = dynamic_cast<juce::RangedAudioParameter&> (*each);
        const auto name = parameter.getName (100);
        CAPTURE (name);
        if (name == "Comp") { host.processor.followComp(); host.settle(); }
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
        // Back where it was for the next, in High Quality with Comp Follow off.
        host.edit (parameter.getParameterID(), parameter.convertFrom0to1 (before));
        host.edit (parameters::processingModeId, 1.0f);
        host.edit (parameters::compFollowId, 0.0f);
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
    // And the output popover's, the Saturation popover's and the Processing Mode popover's.
    host.edit (parameters::limiterId, 1.0f);
    host.edit (parameters::dryId, -6.0f);
    host.footer().inputReadout().onClick();
    host.settle();
    for (const auto& [name, components] : accessibleNames (*host.editor))
        names[name] = components;
    host.openOutputPopover();
    host.openSaturationPopover();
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
                                               "Attack",
                                               "Auto Gain",
                                               "Auto Release",
                                               "Auto Threshold",
                                               "Bass",
                                               "Ceiling",
                                               "Close Preset browser",
                                               "Comp",
                                               "Comp Control",
                                               "Copy A to B",
                                               "Drive",
                                               "Drums",
                                               "Dry",
                                               "Factory",
                                               "Gain Reduction",
                                               "Global Bypass",
                                               "Guitar",
                                               "Hide help",
                                               "Input",
                                               "Input Gain",
                                               "Input Pan",
                                               "Keys",
                                               "Knee",
                                               "Learn Threshold",
                                               "Level and Gain Reduction Graph",
                                               "Limiter",
                                               juce::String (juce::CharPointer_UTF8 ("Load Preset File" "\xe2\x80\xa6")),
                                               "Lookahead",
                                               "Master",
                                               "Mix",
                                               "Mix Bus",
                                               "Next Preset",
                                               "Output",
                                               "Output Gain",
                                               "Output Pan",
                                               "Oversampling",
                                               "Pan Mode",
                                               "Phase Invert",
                                               "Presets",
                                               "Previous Preset",
                                               "Processing Mode",
                                               "Redo",
                                               "Release",
                                               "Saturation",
                                               "Saturation Position",
                                               juce::String (juce::CharPointer_UTF8 ("Save as" "\xe2\x80\xa6")),
                                               "Search Presets",
                                               "Show User Presets Folder",
                                               "Stereo",
                                               "Style",
                                               "Switch to Full view",
                                               "Threshold Line",
                                               "UI Scale",
                                               "Undo",
                                               "User",
                                               "Utility",
                                               "Vocals",
                                               "Wet" };
    const auto beforeClose = std::find (expected.begin(), expected.end(), "Close Preset browser");
    if (channels == juce::AudioChannelSet::stereo())
        expected.insert (beforeClose, { "Clip Light Left", "Clip Light Right" });
    else
        expected.insert (beforeClose, "Clip Light");
    CHECK (listed == expected);
}

TEST_CASE ("Tab walks the Compact View: the header, the Compact Slots and Comp, and the footer, reaching every enabled control once with a focus ring; Shift+Tab walks it back")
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
    // In order: the header's first, then these, the body's seven (Clean's) one after another.
    const juce::StringArray order { "Presets", "Global Bypass", "Input", "Threshold Line", "Output Meter",
                                    "Knee", "Attack", "Comp", "Auto Threshold", "Learn Threshold", "Release",      "Auto Release",
                                    "Input", "Style", "Comp Control", "Processing Mode", "Stereo", "Saturation", "Output",
                                    "Switch to Full view", "UI Scale", "Hide help" };
    int last = -1;
    for (const auto& title : order)
    {
        CAPTURE (title);
        const int at = titles.indexOf (title, false, last + 1);
        CHECK (at > last);
        last = std::max (last, at);
    }
    CHECK (titles.indexOf ("Style") == titles.indexOf ("Knee") + 8);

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
    CHECK (readout (parameters::driveId, 6.0) == "+6.0 dB");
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
    CHECK (panel.attackControl().getRight() <= panel.releaseControl().getX());
    CHECK (panel.releaseControl().getRight() <= panel.compControl().getX());
    for (auto* hero : { &panel.attackControl(), &panel.releaseControl() })
    {
        CHECK (hero->knob().getLook() == staple::Knob::Look::refined);
        CHECK (hero->knob().getGlyph().has_value());
    }
    CHECK (panel.holdRing().getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (panel.colourRing().getStyle() == staple::ParameterRing::Style::hairline);
}
