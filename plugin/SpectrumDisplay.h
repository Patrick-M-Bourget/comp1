#pragma once

#include "PluginProcessor.h"
#include "plugkit/ui/DetectorActions.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/eq/EqDisplay.h"

namespace comp1
{
// A single filtered detector spectrum, independent of output gain and compression.
// The audition button lives on Display's toolbar and stays available in every view.
class SpectrumDisplay final : public juce::Component, private plugkit::ui::EditorTick::Client, private plugkit::ui::eq::EqHost
{
public:
    explicit SpectrumDisplay (PluginProcessor&);
    ~SpectrumDisplay() override;
    staple::IconButton& detectionAudition() { return audition; }
    void letGoOfDetectionAudition();
    void visibilityChanged() override;
    plugkit::ui::eq::EqDisplay& detectorDisplay() { return detector; }
    void resized() override;

private:
    void tick (double) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    plugkit::ui::EditHistory& editHistory() override { return processor.session().editHistory(); }
    double sampleRate() const override;
    int displayRangeDb() const override { return 30; }
    const std::atomic<float>* globalBypass() const override;
    plugkit::ui::AnalyzerSettings analyzerSettings() const override;
    int analysisCapacity() const override;
    int readAnalysis (plugkit::ui::eq::Tap, float*, int) override;
    void skipAnalysis (plugkit::ui::eq::Tap) override;

    PluginProcessor& processor;
    plugkit::ui::eq::BandParameters bands;
    plugkit::ui::eq::BandEditing editing;
    staple::IconButton audition { "Key Listen", staple::Icon::headphones };
    plugkit::ui::eq::EqDisplay detector;
};
} // namespace comp1
