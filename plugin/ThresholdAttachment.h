#pragma once

#include "plugkit/ui/EditHistory.h"
#include "plugkit/ui/EditorTick.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <optional>

namespace comp1
{

// Show the live auto threshold without writing automation. Grabbing captures it in the same undo transaction as the edit.
class LiveThresholdAttachment final : private juce::Slider::Listener, private plugkit::ui::EditorTick::Client
{
public:
    LiveThresholdAttachment (juce::Slider& knob,
                          juce::RangedAudioParameter& parameter,
                          plugkit::ui::EditHistory& history,
                          std::function<void()> grab,
                          std::function<std::optional<double>()> shownInstead = {});
    ~LiveThresholdAttachment() override;

    // Shows the value the knob follows (above), unless it is being edited.
    void show();
    bool isEditing() const { return editing; }

private:
    void tick (double) override { show(); }
    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;
    void write();

    juce::Slider& knob;
    juce::RangedAudioParameter& parameter;
    plugkit::ui::EditHistory& history;
    std::function<void()> grab;
    std::function<std::optional<double>()> shownInstead;
    bool editing = false, showing = false;
};

} // namespace comp1
