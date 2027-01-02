#include "PluginEditor.h"
#include "learn/PreviewMeter.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <utility>

namespace comp1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "comp1", parameters::globalBypassId }), history (*this, p), displaySlot (p, history),
      outputMeter (p), main (p, history),
      footer (p, history), compactBody (p, history)
{
    editorTick().add (history);
    sections.setName ("Sections");
    // Behind the sections, painting only.
    sections.addAndMakeVisible (slab);
    sections.addAndMakeVisible (main);
    content().addChildComponent (inputMeter);
    content().addChildComponent (keyMeter);
    content().addChildComponent (inputLabel);
    displaySlot.onTabChanged = [this] { updateInputMeter(); };
    staple::setHelp (inputMeter, "Input peak before processing. Click or press Space to reset the peak.", "Input");
    staple::setHelp (keyMeter, "Detector level after key filtering. Click or press Space to reset the peak.", "Key");
    content().addAndMakeVisible (gainReduction);
    for (auto& [meter, label] : labelledMeters())
        content().addAndMakeVisible (*label);
    // Tab's order, after the header: the display's tabs, the Output Meter, then the sections in signal order. The Gain
    // Reduction meters are read, not operated: they are no stops.
    int order = firstFocusOrder;
    inputMeter.setExplicitFocusOrder (order);
    keyMeter.setExplicitFocusOrder (order++);
    for (juce::Component* child : std::initializer_list<juce::Component*> { &displaySlot, &outputMeter, &sections })
    {
        content().addAndMakeVisible (*child);
        child->setExplicitFocusOrder (order++);
    }
    // A UI Scale, or a view from the menu's View section (plugkit's, as in every plugin with a Compact view).
    footer.uiScaleMenu().onPicked = [this] (int) {
        applyUiScale();
        followView();
    };
    content().addChildComponent (compactBody);
    compactBody.setExplicitFocusOrder (order);
    // The footer's view icon (plugkit's ViewSwitch) has set the session's view, as the menu's View section
    // does.
    footer.views().onPicked = [this] {
        applyUiScale();
        followView();
    };
    content().addChildComponent (review);
    review.addAndMakeVisible (details);
    review.addAndMakeVisible (apply);
    review.addAndMakeVisible (dismiss);
    details.setJustificationType (juce::Justification::centredLeft);
    details.setMinimumHorizontalScale (0.85f);
    apply.setTitle ("Apply Learn");
    dismiss.setTitle ("Discard Learn");
    staple::setHelp (apply, "Apply the displayed peak-control settings as one undoable edit.", "Apply Learn");
    staple::setHelp (dismiss, "Discard this preview without changing any settings.", "Discard Learn");
    apply.onClick = [this] {
        if (shownProposal == history.previewToken()) history.applyPreview();
        refreshReview();
    };
    dismiss.onClick = [this] { history.discardPreview(); refreshReview(); };
    // Along the bottom, last in Tab's order.
    open (footer);
    updateInputMeter();
    followView();
}

void PluginEditor::followView()
{
    auto& owner = static_cast<PluginProcessor&> (processor);
    const auto view = owner.view();
    if (view != shown || compactBody.isVisible() != (view == View::compact))
    {
        // The shell takes the Session's view first (its size and limits), so the size the window writes back is
        // that view's.
        if (showsCompactView() != (view == View::compact))
            applyUiScale();
        show (view);
    }
    outputLabel.setKeyListen (outputMeter, owner.detectionAudition());
    applyViewWindow();
}

void PluginEditor::updateInputMeter()
{
    const bool detector = displaySlot.shownTab() == DisplayTab::spectrum;
    inputLabel.setText (detector ? "KEY" : "IN");
    inputLabel.setVisible (true);
    inputMeter.setVisible (! detector);
    keyMeter.setVisible (detector);
}

void PluginEditor::show (View view)
{
    shown = view;
    const bool expanded = view == View::expanded;
    displaySlot.setCompact (! expanded);
    sections.setVisible (expanded);
    compactBody.setVisible (! expanded);
}

void PluginEditor::applyViewWindow()
{
    const auto& [defaultSize, windowMinimum, maximum] = PluginProcessor::windowOf (shown);
    const juce::Point<int> minimum { windowMinimum.x, windowMinimum.y + (shown == View::expanded ? extraMinimumHeight() : 0) };
    auto& session = static_cast<PluginProcessor&> (processor).session();
    const float scale = static_cast<float> (session.uiScalePercent()) / 100.0f;
    const auto scaled = [scale] (int logical) { return juce::roundToInt (static_cast<float> (logical) * scale); };
    if (const auto* limits = getConstrainer();
        limits != nullptr && limits->getMinimumWidth() == scaled (minimum.x) && limits->getMinimumHeight() == scaled (minimum.y)
        && limits->getMaximumWidth() == scaled (maximum.x) && limits->getMaximumHeight() == scaled (maximum.y))
        return;
    // Taken before the new limits can resize the window on the way to its size.
    const auto stored = session.editorSize (shown == View::compact ? plugkit::ui::Session::View::compact : plugkit::ui::Session::View::full);
    const juce::Point<int> size { juce::jlimit (minimum.x, maximum.x, stored.x), juce::jlimit (minimum.y, maximum.y, stored.y) };
    setResizeLimits (scaled (minimum.x), scaled (minimum.y), scaled (maximum.x), scaled (maximum.y));
    // The resize writes the Session's size (EditorShell::resized), over whatever the new limits wrote on the way.
    setSize (scaled (size.x), scaled (size.y));
}

void PluginEditor::refreshReview()
{
    const auto* proposal = history.review();
    if (proposal == nullptr)
    {
        review.setVisible (false);
        return;
    }
    if (review.isVisible() && shownProposal == history.previewToken()) return;
    shownProposal = history.previewToken();
    details.setColour (juce::Label::backgroundColourId,
                       staple::LookAndFeel::surface (details, staple::tokens::colour::bg0));
    details.setColour (juce::Label::textColourId,
                       staple::LookAndFeel::ink (details, staple::tokens::colour::text1));
    const auto layoutName = processor.getMainBusNumInputChannels() == 2 ? "Linked stereo" : "Mono";
    details.setText (history.learnHelp (Settings{}) + "\n" + layoutName + "   |   " + proposal->summary,
                     juce::dontSendNotification);
    apply.setEnabled (history.canApply());
    review.setVisible (true);
    review.toFront (false);
}

namespace
{
// Session history outlives an editor. Retain only processor-owned parameter
// pointers and a private list of the changes still owned by this action.
struct LearnEdit
{
    using Direction = plugkit::ui::EditHistory::Direction;
    PluginProcessor& p;
    std::vector<learn::Proposal::Change> owned;
    Settings original, target;
    learn::Token claim;
    int slot;
    double rate;
    int channels;

    bool operator() (Direction direction)
    {
        const bool initial = direction == Direction::initial;
        auto expected = initial ? claim : p.learnCapture.clock().value.load();
        const auto side = initial ? slot : p.session().compareRevision();
        const auto current = [&]
        {
            return p.learnCapture.clock().current (expected) && p.session().compareRevision() == side
                && (! initial || (! p.isNonRealtime() && ! p.detectionAudition()
                    && p.preparedSampleRateHz() == rate && p.getMainBusNumInputChannels() == channels));
        };
        if (! current() || (p.learnEdit.load() & 1u) != 0) return false;
        auto edits = owned;
        if (direction == Direction::undo)
            for (auto& c : edits) std::swap (c.before, c.after);

        const auto& listener = p.learnListener;
        const auto revision = [&] (size_t i)
        {
            const auto index = edits[i].parameter->getParameterIndex();
            return listener.revisions[static_cast<size_t> (index)].load();
        };
        std::vector<learn::Token> revisions;
        revisions.reserve (edits.size());
        for (const auto& c : edits)
        {
            const auto index = c.parameter->getParameterIndex();
            if (index < 0 || index >= listener.count || ! juce::exactlyEqual (c.parameter->getValue(), c.before))
                return false;
            revisions.push_back (revision (revisions.size()));
        }
        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        if (saved.getSize() == 0 || ! current()) return false;
        p.beginLearnEdit (saved);
        struct Finish
        {
            PluginProcessor& owner;
            ~Finish() { owner.endLearnEdit(); }
        } finish { p };

        size_t opened = 0, written = 0;
        for (const auto& c : edits)
        {
            if (! current()) break;
            c.parameter->beginChangeGesture();
            ++opened;
            ++expected;
        }
        if (opened == edits.size() && (! initial || original == p.heldSettings()))
            for (const auto& c : edits)
            {
                if (! current() || ! juce::exactlyEqual (c.parameter->getValue(), c.before)) break;
                c.parameter->setValueNotifyingHost (c.after);
                ++written;
                ++expected;
            }

        // Before the last value returns, a conflict aborts the write. Only
        // retract our own notifications, even on a same-value reassertion.
        const auto ours = [&] (size_t i)
        {
            return revision (i) == revisions[i] + 1
                && juce::exactlyEqual (edits[i].parameter->getValue(), edits[i].after);
        };
        const bool complete = written == edits.size() && current() && (! initial || p.heldSettings() == target);
        if (! complete)
            while (written > 0 && p.session().compareRevision() == side)
            {
                --written;
                if (ours (written)) edits[written].parameter->setValueNotifyingHost (edits[written].before);
            }

        // Once all values committed, a gesture-end callback is a newer edit.
        // Balance every gesture before deciding what history may ever replay.
        for (size_t i = 0; i < opened; ++i) edits[i].parameter->endChangeGesture();
        if (! complete || p.session().compareRevision() != side) return false;
        for (size_t i = owned.size(); i-- > 0;)
            if (! ours (i)) owned.erase (owned.begin() + static_cast<std::ptrdiff_t> (i));
        return ! owned.empty();
    }
};
} // namespace

void LevelHistory::applyPreview()
{
    if (! juce::MessageManager::existsAndIsCurrentThread() || ! decision || ! decision->preview()
        || ! decision->rendered || ! proposal || proposal->changes.empty())
        return;

    auto& history = processor.session().editHistory();
    const auto stale = [this] { finish ("Preview expired. Learn again."); };
    const auto target = *decision->rendered;
    const auto changes = proposal->changes;
    const auto baseline = original;
    if (history.isEditing() || ! current() || decision->version != generation
        || ! proposal->project || proposal->project (decision->requested) != target)
        return stale();
    // Consume all pending audio, including a louder block since the last UI tick.
    if (! processor.learnCapture.readRange (generation, observed)
        || observed.outside (decision->capture.peak, decision->capture.anchor)
        || ! current() || history.isEditing() || ! processor.learnCapture.claim (generation))
        return stale();

    const bool applied = history.performGuarded (LearnEdit { processor, changes, baseline, target,
        generation + 1, processor.captureRevision.load(), static_cast<double> (rate), capturedChannels })
        && processor.heldSettings() == target;
    finish (applied ? "Applied Clean peak control. Undo restores the previous settings."
                    : "Edit interrupted. Check host automation and Learn again.");
}

bool LevelHistory::current() const
{
    return processor.learnCurrent (generation) && processor.heldSettings() == original
        && processor.preparedSampleRateHz() == rate && processor.learnCapture.sampleRate() == rate
        && processor.getMainBusNumInputChannels() == capturedChannels && ! processor.isNonRealtime()
        && ! processor.detectionAudition();
}

void LevelHistory::finish (const char* message)
{
    job.cancel (generation);
    processor.learnCapture.reject (generation);
    generation = 0;
    capturing = false;
    decision.reset();
    proposal.reset();
    observed = {};
    result = message;
}

void LevelHistory::toggleLearn()
{
    if (capturing) return finish ("Cancelled. No changes.");
    finish ("");
    original = processor.heldSettings();
    rate = processor.preparedSampleRateHz();
    capturedChannels = processor.getMainBusNumInputChannels();
    if (! comp1::learn::supportedRate (rate) || processor.learnCapture.sampleRate() != rate
        || ! comp1::learn::Observe::supported (original, capturedChannels))
        return finish ("Preview requires mono or linked stereo at 44.1, 48 or 96 kHz.");
    if (original.globalBypass || processor.isNonRealtime() || processor.detectionAudition()
        || original.detectionSource != DetectionSource::Internal)
        return finish ("Use live playback, Internal key and no bypass or audition.");
    // Deliver the existing backlog to every subscriber while disarmed.
    plugkit::ui::LevelHistory<LevelRecord>::tick (0.0);
    generation = processor.armLearnCapture();
    if (! generation || ! current()) return finish ("Capture expired. Learn again.");
    elapsed = lastProgressAt = 0;
    capturing = true;
}

juce::String LevelHistory::previewValue() const
{
    if (! decision || ! current() || ! decision->preview()) return {};
    return plugkit::ui::valueText::signedDb (decision->threshold, { .unit = false, .plus = false });
}

juce::String LevelHistory::learnHelp (const Settings&) const
{
    if (generation && ! current()) return "Capture expired. Learn again.";
    if (capturing)
    {
        if (job.busy()) return "Checking Clean 4:1 on a private copy. Click to cancel.";
        if (waitingForSignal()) return "Waiting for playback. Click to cancel.";
        return "Preview only. Play four seconds of representative audio. Click to cancel.";
    }
    if (result.isNotEmpty()) return result;
    if (! decision) return "Preview Clean 4:1 peak control. Mono or linked stereo, 44.1, 48 or 96 kHz, Internal. No settings change until Apply.";
    const auto& d = *decision;
    if (! d.preview())
    {
        if (d.capture.status == comp1::learn::Status::Invalid) return "Clipped input. No change.";
        if (d.capture.status != comp1::learn::Status::Valid) return "Insufficient signal or level contrast. No change.";
        if (d.capture.activePeak <= -18) return "Below peak-control range. No change.";
        return "Outside safe preview range. No change.";
    }
    const auto db = [] (double x) { return plugkit::ui::valueText::signedDb (x, { .unit = false, .plus = false }); };
    return juce::String ("Preview Clean 4:1 ") + (d.method == "stock" ? "stock " : "")
        + db (d.threshold) + " dB | max GR " + db (d.measured->gr) + " dB | out "
        + db (d.measured->outPeak) + " dBFS | active " + plugkit::ui::valueText::time (d.capture.active * 20.0)
        + " of 4 s, RMS P10-90 " + db (d.capture.p10) + " to " + db (d.capture.p90)
        + " dBFS. Capture only.";
}

void LevelHistory::tick (double seconds)
{
    elapsed += seconds;
    if (generation && ! current()) finish ("Capture expired. Learn again.");
    plugkit::ui::LevelHistory<LevelRecord>::tick (seconds);
    try
    {
        auto ready = job.poll ([this] (comp1::learn::Token t) { return t == generation && current(); });
        if (generation && processor.learnCapture.readRange (generation, observed) && current())
        {
            const auto* candidate = ready ? &*ready : decision ? &*decision : nullptr;
            if (candidate && candidate->preview()
                && observed.outside (candidate->capture.peak, candidate->capture.anchor))
                finish ("Input exceeds captured peak or sustained level by over 1 dB. Learn again.");
            else if (ready)
            {
                decision = std::move (ready);
                capturing = false;
                if (decision->preview())
                    proposal.emplace (processor, original, decision->requested);
            }
        }
        if (capturing && elapsed >= 15) finish ("Capture timed out. Check playback.");
        if (capturing && ! job.busy())
            if (auto* c = processor.learnCapture.end(); c && current())
            {
                auto audio = c->view (processor.learnCapture.clock());
                if (audio.size() == static_cast<size_t> (capturedChannels) * comp1::learn::captureSamples (static_cast<int> (rate)))
                {
                    const auto projection = comp1::learn::Proposal (processor, original, -18).project;
                    job.start (audio, generation,
                       #if defined (COMP1_LEARN_TESTS)
                        [projection, stereo = capturedChannels == 2, hz = static_cast<int> (rate), release = std::exchange (testRelease, std::shared_future<void> {})] (comp1::learn::Audio x, comp1::learn::Token t, const std::atomic<bool>& stop) {
                        if (release.valid()) release.wait();
                       #else
                        [projection, stereo = capturedChannels == 2, hz = static_cast<int> (rate)] (comp1::learn::Audio x, comp1::learn::Token t, const std::atomic<bool>& stop) {
                       #endif
                        if (stop.load()) return comp1::learn::Decision {};
                        const comp1::learn::Stop cancelled = [&stop] { return stop.load(); };
                        const auto meter = [&cancelled] (const float* data, int n) {
                            return comp1::learn::peakUntil (data, n, cancelled);
                        };
                        // Token zero can never publish through PreviewJob.
                        return comp1::learn::evaluateUntil (x, t, meter, cancelled, hz, stereo, projection)
                            .value_or (comp1::learn::Decision {});
                    });
                }
            }
    }
    catch (...) { finish ("Preview unavailable. No change."); }
    const auto progress = learnProgress();
    if (progress > lastFraction) lastProgressAt = elapsed;
    lastFraction = progress;
}


static int curveHeight()
{
    return staple::ControlStrip::bulgeHeightFor (staple::tokens::knob::refined::wheelCompact);
}

std::array<std::pair<juce::Component*, MeterLabel*>, 2> PluginEditor::labelledMeters()
{
    return { { { &gainReduction, &reductionLabel }, { &outputMeter, &outputLabel } } };
}

int PluginEditor::slabHeight()
{
    // The wheel sits inside the crown. Only the side controls need to clear the shoulders.
    return main.idealHeight() + layout::gap;
}

int PluginEditor::extraMinimumHeight()
{
    if (bodyArea.isEmpty())
        return 0;
    // With Detection open the display ends where the slab's bell starts.
    const int displayAtMinimum = PluginProcessor::expandedWindow.minimum.y - chromeHeight - (slabHeight() - curveHeight());
    // Rounded up to whole 4 px, so the window's height is whole at every UI Scale (75 %, 125 %, 150 %).
    const int extra = std::max (0, minimumDisplayHeight - displayAtMinimum);
    return (extra + 3) / 4 * 4;
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyArea = area;
    review.setBounds (area.withSizeKeepingCentre (std::min (area.getWidth(), 620), std::min (area.getHeight(), 246)));
    details.setBounds (review.getLocalBounds());
    auto actions = review.getLocalBounds().reduced (layout::gap).removeFromBottom (32);
    apply.setBounds (actions.removeFromRight (110));
    actions.removeFromRight (layout::gap);
    dismiss.setBounds (actions.removeFromRight (110));
    chromeHeight = std::max (0, content().getHeight() - area.getHeight());

    const auto meters = labelledMeters();
    const int count = static_cast<int> (meters.size());
    const int metersWidth = count * layout::meterWidth + (count - 1) * layout::gap;
    const int bell = curveHeight();
    const int height = slabHeight();

    const auto slabBounds = area.withHeight (height).withBottomY (area.getBottom());
    sections.setBounds (slabBounds);
    compactBody.setBounds (slabBounds);

    auto top = area.withBottom (slabBounds.getY() + bell);
    auto inputArea = top.removeFromLeft (layout::meterWidth);
    inputLabel.place (inputMeter, inputArea.withTrimmedBottom (bell + layout::gap));
    inputMeter.setBounds (inputMeter.getBounds().withTrimmedBottom (outputMeter.paddingBottom));
    keyMeter.setBounds (inputMeter.getBounds());
    top.removeFromLeft (layout::gap);
    auto meterArea = top.removeFromRight (metersWidth);
    meterArea.removeFromBottom (bell + layout::gap);
    top.removeFromRight (layout::gap);
    // Each meter's label on the line under it: the meters give up only that line.
    for (auto& [meter, label] : meters)
    {
        label->place (*meter, meterArea.removeFromLeft (layout::meterWidth));
        meterArea.removeFromLeft (layout::gap);
    }
    // Match the painted endpoints, allowing for the half labels at 0 and 24 dB.
    constexpr int halfLabel = GainReductionMeter::labelHeight / 2;
    gainReduction.setBounds (gainReduction.getBounds().withTrimmedTop (outputMeter.paddingTop - halfLabel)
                                                     .withTrimmedBottom (outputMeter.paddingBottom - halfLabel));
    // The scale occupies the left of the GR column. Centre its caption on the rail.
    const int railX = gainReduction.getX() + juce::roundToInt (gainReduction.barArea().getCentreX());
    reductionLabel.setBounds (reductionLabel.getBounds().withSizeKeepingCentre (reductionLabel.textWidth(), MeterLabel::lineHeight)
                                  .withCentre ({ railX, reductionLabel.getBounds().getCentreY() }));
    // The slab floats over the display: it comes after it among the content's children.
    displaySlot.setBounds (top);

    const auto bounds = sections.getLocalBounds();
    const int w = std::min (main.idealWidth(), bounds.getWidth());
    const int y = bounds.getBottom() - main.idealHeight() - layout::gap;
    main.setBounds (bounds.getCentreX() - w / 2, y, w, main.idealHeight());
    slab.setBounds (bounds);
    slab.setBulge (static_cast<float> (main.getX() + main.wheelCentreX()), staple::tokens::knob::refined::wheelCompact);
}

} // namespace comp1
