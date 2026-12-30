#pragma once

#include "LevelHistory.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Wheel.h"

#include <utility>

namespace comp1
{

// Both views observe the same capture. The existing wheel readout temporarily
// shows progress, leaving its actual value and attachment alone.
struct LearnAction
{
    LearnAction (staple::Knob& dial, LevelHistory& levels, PluginProcessor& p) : knob (dial), history (levels), processor (p)
    {
        automatic.setTitle ("Auto Threshold");
        automatic.setIconSize (13.0f);
        automatic.setLitColour (staple::tokens::colour::curveMain);
        automatic.setClickingTogglesState (true);
        staple::setHelp (automatic, "Track the detector continuously. Switch off to keep the current threshold.", "Auto Threshold");
        automatic.onClick = [this] {
            if (history.learning()) history.toggleLearn();
            processor.setAutoThreshold (automatic.getToggleState());
            refresh();
        };
        button.setTitle ("Learn Threshold");
        button.setIconSize (15.0f);
        button.setLitColour (staple::tokens::colour::curveMain);
        button.onClick = [this] {
            history.toggleLearn();
            refresh();
        };
        knob.spokenValue = [&p, normal = std::move (dial.spokenValue)] (double value) {
            return p.autoThresholdOn() ? "Auto " + plugkit::ui::valueText::signedDb (p.effectiveThresholdDb()) : normal (value);
        };
        knob.paintFaceContent = [&dial, &levels, &p, normal = std::move (dial.paintFaceContent)]
            (juce::Graphics& g, juce::Rectangle<float> face, juce::Colour ink) {
                if (const auto preview = levels.previewValue(); preview.isNotEmpty())
                    return staple::paintWheelReadout (g, face.getCentre(), dial.getDiameter(), ink, preview, "Preview");
                if (! levels.learning() && p.autoThresholdOn())
                    return staple::paintWheelReadout (g, face.getCentre(), dial.getDiameter(), ink,
                                                       plugkit::ui::valueText::signedDb (p.effectiveThresholdDb()), "Auto");
                if (! levels.learning())
                    return normal (g, face, ink);
                const auto percent = juce::String (juce::roundToInt (levels.learnProgress() * 100.0)) + "%";
                staple::paintWheelReadout (g, face.getCentre(), dial.getDiameter(), ink, percent, levels.waitingForSignal() ? "Waiting" : "Learn");
            };
        refresh();
    }

    void refresh()
    {
        const bool tracking = processor.autoThresholdOn();
        automatic.setToggleState (tracking, juce::dontSendNotification);
        const int tenth = tracking ? juce::roundToInt (processor.effectiveThresholdDb() * 10.0) : 1;
        if (tenth != shownThreshold)
        {
            shownThreshold = tenth;
            knob.repaint();
        }
        const bool active = history.learning();
        if (active != button.getToggleState())
        {
            button.setIcon (active ? staple::Icon::close : staple::Icon::learn);
            button.setToggleState (active, juce::dontSendNotification);
        }
        const int progress = active ? juce::roundToInt (history.learnProgress() * 100.0) : -1;
        if (progress != shown || waiting != history.waitingForSignal())
        {
            shown = progress;
            waiting = history.waitingForSignal();
            knob.repaint();
        }
        const auto settings = processor.heldSettings();
        const bool missing = processor.missingExternalKey (settings);
        button.setEnabled (! missing);
        const auto help = missing ? juce::String ("Enable the sidechain in your DAW or select Internal to learn.")
                                  : history.learnHelp (settings);
        if (help != previous)
        {
            previous = help;
            knob.repaint();
            button.setDescription (help);
            staple::setHelp (button, help, "Learn Threshold");
            // The pointer may remain still for the entire capture. Refresh only
            // our own help line, without taking it back from another control.
            if (button.isShowing())
                if (auto* shell = button.findParentComponentOfClass<plugkit::ui::EditorShell>();
                    shell && shell->helpStrip().shown().title == button.getTitle())
                    shell->helpStrip().showHelpOf (&button);
        }
    }

    staple::IconButton automatic { "Auto Threshold", staple::Icon::automatic };
    staple::IconButton button { "Learn Threshold", staple::Icon::learn };

private:
    staple::Knob& knob;
    LevelHistory& history;
    PluginProcessor& processor;
    int shownThreshold = 1;
    int shown = -1;
    bool waiting = false;
    juce::String previous;
};

} // namespace comp1
