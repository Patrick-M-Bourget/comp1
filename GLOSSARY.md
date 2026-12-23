# comp1

One compressor engine serves Full and Compact. The main controls, meters and detector share the same live state across both views.

## Character and harmonics

**Character**:
The compressor response selected in the footer beside Processing Mode. Clean uses peak detection, VCA uses RMS detection, FET uses feedback and Opto adds optical timing. Changing Character preserves the other controls.
_Avoid_: Model, engine, topology, Style (when only these four are meant)

**Colour**:
Harmonics added after compression, shaped by the selected Character and the amount of gain reduction. All four characters support Colour. Zero is transparent. Click the centre or press Space or Return to toggle Colour while keeping its amount. Changing the amount by dragging, scrolling, arrow keys or F2 entry turns Colour on. Resetting with Home or a rim double-click leaves power unchanged.

## Compressor

**Threshold**:
The Detection Level above which the compressor starts reducing gain.
_Avoid_: Trigger level

**Ratio**:
How many dB the input must rise above Threshold for the output to rise by 1 dB, up to ∞:1.

**Knee**:
The width of the region around Threshold over which compression fades in.

**Transfer Curve**:
The output level the compressor gives for each steady input level, set by Threshold, Ratio and Knee.
_Avoid_: Static curve, curve (unqualified), Comp Curve

**Attack**:
How quickly the compressor reduces gain once the Detection Level exceeds Threshold.

**Release**:
How quickly the compressor gives gain back once the Detection Level falls below Threshold.

**Auto Release**:
Release that follows the material: short after transients, longer after sustained compression.
_Avoid_: Program-dependent release, adaptive release

**Hold**:
How long gain reduction is held before Release begins.

**Gain Reduction**:
How much the compressor is turning down the signal, in dB. The GR meter and Threshold ring show the applied reduction.

**Auto Gain**:
Output compensation estimated from the stored threshold, ratio, knee, timing and character. It acts on the processed path before Mix.
_Avoid_: Make-up gain, gain compensation

**Timing Offset**:
How much higher than each reference level Auto Gain's estimate reads the Transfer Curve, in dB, for the Attack, Release, Auto Release, Hold and Character: what the timing does to the level the Transfer Curve alone predicts.

**Dry** / **Wet**:
Dry is the time-aligned input. Wet is the compressed signal after Colour and Auto Gain.

**Mix**:
The processed share of the time-aligned blend, from 0% dry to 100% processed.

**Learn Threshold**:
The sparkle measures three seconds of active detector signal and sets a fixed threshold for about 3 dB of reduction on louder material. The wheel shows Waiting when the selected Key has been quiet for half a second. Progress resumes with the audio. A successful measurement turns off Auto Threshold.

**Auto Threshold**:
A on Threshold tracks the detector continuously. Switching it off in the editor holds the current threshold. Adjusting Ratio leaves tracking on.

## Detection

**Sidechain**:
The plugin's separate audio input, used as an external signal for detection rather than for processing.
_Avoid_: Key input, SC

**Detection Source**:
The Key selector after Input in the footer chooses Internal for the track or External for the host sidechain. No bus means the external bus is disabled. An enabled bus can still be silent.
_Avoid_: Trigger, key

**Detection EQ**:
The high-pass, low-pass and one free band that shape what the detector hears, without changing the processed sound. Use Detector in Full to edit the filters. Hold Key Listen in either view to check their effect.
_Avoid_: Sidechain EQ, key filter, SC EQ

**High-pass**:
The Detection EQ's band that takes out what lies below its Frequency, at its Slope, so low notes push the compressor less.
_Avoid_: Low cut (for the Detection EQ), HPF

**Low-pass**:
The Detection EQ's band that takes out what lies above its Frequency, at its Slope.
_Avoid_: High cut (for the Detection EQ), LPF

**Free band**:
The Detection EQ's third band, a Bell, Low Shelf or High Shelf with its own Frequency, Gain and Q.
_Avoid_: Mid band, peak band

**Key Listen**:
Hold the headphones button or press and hold Space while it has focus to hear the detector signal. Release to return to the mix.
_Avoid_: Sidechain solo, Detection Audition

**Detection Level**:
The signal level measured through the detection filters. Clean and VCA compare it with Threshold. FET and Opto also account for feedback.
_Avoid_: Input level, sidechain level

**Stereo Placement**:
The footer selector between Character and Out, available on stereo tracks. Stereo shares gain reduction, Dual Mono treats each channel independently, and Mid or Side processes only that component. Output Pan Mode remains independent.
_Avoid_: Channel mode, M/S mode

## Whole-plugin

**Processing Mode**:
How the whole plugin trades latency against quality: Zero Latency, or High Quality with Oversampling and Lookahead. Set in the Processing Mode popover (Processing Mode readout).
_Avoid_: Phase mode, quality setting

**Oversampling**:
Running the nonlinear part of Colour at 1x, 2x, 4x or 8x the host rate in High Quality, subject to the sample rate limit. See ADR 0001 and ADR 0009.
_Avoid_: Upsampling, HQ factor

**Lookahead**:
How far the compressor sees ahead of the audio it processes, in High Quality only. Set in the Processing Mode popover.
_Avoid_: Pre-delay, latency

**Processing Mode readout**:
The footer's reading of the Processing Mode, in both views, first of the readouts on the footer's right: "High Quality 4x", with the Oversampling in force, or "Zero Latency"; dimmed under Global Bypass, as the other readouts are. A click opens the Processing Mode popover, which holds Processing Mode, Lookahead and Oversampling, the last two disabled, not hidden, in Zero Latency. Narrow windows abbreviate the current mode to Zero Lat. or HQ with its factor. The popover shows the delay reported to the host in samples and, during playback, time.
_Avoid_: High Quality readout, HQ readout, Oversampling readout, quality menu

**Compact View**:
The smaller editor keeps Ratio to the left of Threshold and Release to its right, just as in Full. It retains the Level graph, Key Listen, meters and footer. Switching back to Full restores its last tab and window size.
_Avoid_: Simple view, mini view, basic mode

**Expanded View**:
The Full editor with Attack, Ratio, Threshold, Release and Colour. Ratio has Knee on its ring. Release has Hold on its ring and Auto Release at the upper right. Level shows signal history, Curve shows the transfer and timing graphs, and Detector shows the trigger spectrum and filters.
_Avoid_: Advanced view, pro mode

**Level and Gain Reduction Graph**:
Both views share a scrolling graph of the last 5 seconds of Input Level, Output Level and the compressor's Gain Reduction, on one dB scale, the newest at its right edge.
_Avoid_: Scope, waveform, history view

**Transfer Curve Graph**:
The graph of the Transfer Curve the Engine plays, output level over input level from -60 to 0 dB, with the Detection Level as a dot moving along it, which the Transfer Curve inset draws.
_Avoid_: I/O graph, transfer function plot

**Transfer Curve inset**:
The left graph on the Curve tab. Drag Threshold sideways, Ratio vertically and the knee marks along the curve. Alt-drag Threshold vertically to adjust Knee. Arrows adjust Threshold and Ratio, and Alt with up or down changes Knee.
_Avoid_: Mini curve, transfer widget

**Timing Response inset**:
The right graph on the Curve tab. It shows how gain reduction develops and recovers for a burst 20 dB above Threshold, capped at 0 dBFS. Drag the handles to edit Attack and Release.
_Avoid_: Envelope graph, timing graph, response curve (unqualified)

**Attack handle** / **Release handle**:
The Timing Response inset's two drag handles: the Attack handle on the rise at Attack, the Release handle on the recovery at Hold plus Release, as Release begins once Hold is over. Only they take the mouse.
_Avoid_: Attack grabber, Release grabber

**Auto Release band**:
With Auto Release on, the Timing Response inset's recovery, drawn as a band rather than one curve: from the recovery at Release, its fast edge, where the Release handle sits, to the recovery at 5 × Release, as long as Auto Release makes it after sustained compression. One curve would show a single sustain level and hide what Auto Release does.
_Avoid_: Auto Release range, release spread

**Opto attack band**:
On Opto, the band behind the Timing Response inset's rise: from the rise at Attack × 0.5 to the rise at Attack × 2, the range Opto's overshoot scales Attack across. The rise drawn lies within it.
_Avoid_: Attack range

**Slow part**:
The 40% of Opto's Gain Reduction that releases at a time of Opto's own, from 500 ms to 5000 ms as Opto's history grows, which Release doesn't move; the fast part, the rest, releases at Release. The Timing Response inset shades those times on its Release half, after Hold, labelled "slow, fixed", and the Release handle stays on the fast part.
_Avoid_: Opto tail, slow release

**Spectrum (display)**:
The Expanded View's Detector tab (saved as `spectrum`) displays the filtered key and the Detection EQ response. Drag Low Cut (Detection High-Pass) or High Cut (Detection Low-Pass) horizontally to change its frequency. Drag Free Band across for frequency and vertically for gain, or scroll over it for Q. Moving a dimmed node switches its filter on. Hover for the EQ card to edit exact values, change Free Band shape or turn a filter off. Hold Key Listen to hear the filtered key.
_Avoid_: Analyzer (for the whole display), FFT view, spectrogram

**Threshold handle** / **Ratio handle**:
The Threshold handle sits on the curve at the threshold input level. The Ratio handle sits at the right end. Hold Alt over Threshold to reveal the knee region.
_Avoid_: Knee handle (for the Threshold handle), dot (the Detection Level's)

**Output Gain**:
The gain applied to the complete blend after Mix, from silence to +36 dB.
_Avoid_: Master gain, Gain (unqualified)

**Output Pan**:
The balance of the whole plugin's output between the two sides of its Pan Mode, as eq1's; the centre leaves both alone. Unavailable on mono.
_Avoid_: Balance, Pan (unqualified)

**Pan Mode**:
What Output Pan balances: Left against Right (L/R), or Mid against Side (M/S), as eq1's.
_Avoid_: Stereo mode, Channel mode

**Phase Invert**:
Flipping the polarity of the whole plugin's output, as eq1's.
_Avoid_: Polarity flip, phase flip, invert

**Output readout**:
The footer shows the manual output trim. Hover over Out or focus it to read any Auto Gain correction in the help strip. Open Out to adjust Output Gain, Pan, Mix, Pan Mode, Phase Invert and Auto Gain.
_Avoid_: Output display, gain readout

**Global Bypass**:
comp1's own click-free switch that passes the input through unprocessed, separate from the host's bypass.
_Avoid_: Bypass (unqualified) for the whole plugin

**Preset**:
A saved set of processing settings. Factory presets ship with the plugin. Users can save their own. Preset recall keeps the current input and output trims, pan settings, polarity and global bypass.
_Avoid_: Patch, program, snapshot, Style

**Loaded Preset**:
The Preset last loaded onto, or saved from, an A/B Compare side, shown by name. Each side has its own, or none until a Preset is loaded or saved on it.
_Avoid_: Current preset, active preset, selected preset

**Modified**:
An A/B Compare side whose settings differ from its Loaded Preset's; returning to the Preset's settings, by edits or undo, makes it unmodified again.
_Avoid_: Dirty, edited, changed (as a state)

**A/B Compare**:
Switching between two independent sets of the settings a Preset holds, in one plugin instance, to compare them.
_Avoid_: Snapshot, compare slots

**Host Automation**:
Parameter changes recorded and played back by the DAW hosting the plugin.
_Avoid_: Automation (unqualified)

**UI Scale**:
How large the whole editor is drawn, per instance; it changes the view, never the sound.
_Avoid_: Zoom, size

**Input Level**:
The main input's sample peak as the plugin receives it, before any stage, in dBFS. Not what the detector hears, which is the Detection Level.
_Avoid_: Input meter, pre level, Detection Level

**Output Level**:
What the plugin sends on, after every stage, per channel: its sample peak and its RMS over 300 ms, in dBFS.
_Avoid_: Output meter (for the level itself), post level, output volume

**Input tap**:
The Engine's mono copy of the main input as the plugin receives it, before any stage.
_Avoid_: Pre tap, Input Level (which is its peak, in dBFS)

**Output tap**:
A mono copy of the compressed path before Colour, Auto Gain, Mix and Output Gain.
_Avoid_: Post tap, Output Level (which is after every stage)

**Output Meter**:
The display of the output's sample peak and RMS per channel, with a Clip Light.
_Avoid_: Meter (unqualified), level meter, VU

**Clip Light**:
A per-channel indicator that lights when the output peaks above 0 dBFS and stays lit until clicked.
_Avoid_: Clip indicator, over light
