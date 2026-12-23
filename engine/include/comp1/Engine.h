#pragma once

#include "comp1/Settings.h"

#include <plugkit/AudioBlock.h>
#include <plugkit/OutputLevel.h>

#include <memory>

namespace comp1
{

// A piece of audio to change in place, and one to read: plugkit's, so comp1's Engine and plugkit's stages pass audio
// the same way.
using AudioBlock = plugkit::AudioBlock;
using ConstAudioBlock = plugkit::ConstAudioBlock;

// One of the Engine's analysis taps. The Detector view reads the filtered key.
enum class Tap
{
    input,
    output,
    key
};

// The levels of one completed run of the Engine's 16-sample grid, each in dB, the floor (plugkit::levelFloorDb) for
// silence. The level history holds one per run. Each level is the run's as its stage meets it: in High Quality, the
// Input Level is current, while output reflects the reported processing latency.
struct LevelRecord
{
    double inputDb = plugkit::levelFloorDb;          // the Input Level's sample peak, the louder channel's
    double outputDb = plugkit::levelFloorDb;         // the Output Level's sample peak, the louder channel's
    double gainReductionDb = 0.0;                    // the compressor's most Gain Reduction, the larger channel's
    double detectionLevelDb = plugkit::levelFloorDb; // the loudest Detection Level, the louder channel's
};

// The DSP Engine: plain C++, with no JUCE. prepare() may allocate; setSettings() and process() never allocate,
// lock or do I/O. process() flushes subnormal numbers to zero, whatever the caller's floating-point mode, and
// leaves that mode as it found it.
//
// Threads: process() runs on the audio thread. setSettings() may run on another thread, but only one thread at a
// time may call it; the newest settings are taken at the start of each process().
//
// Latency: in High Quality the output is delayed by comp1/Latency.h's latencySamples() for the sample rate, the same
// whatever the other settings; what is said of the output below holds of it delayed so. Zero Latency has none.
//
// The level taps: the Output Level is read with readOutputLevel(), the level history with readLevels() and
// skipLevels(), and the sample taps (the input tap and the output tap) with their read and skip, each
// from one reader thread while process() runs on the audio thread. Reading never allocates, locks or does I/O, and
// stays safe through any prepare(), at any sample rate or channel count: nothing a reader touches is freed or moved
// while the Engine lives. In the levels, silence, anything quieter than plugkit::levelFloorDb, and NaN read the floor.
class Engine
{
public:
    Engine();
    ~Engine();

    void prepare (double sampleRate, int maxBlockSize, int numChannels);

    // Every setting at once, replacing the last ones.
    void setSettings (const Settings& settings);
    void clearAuditionFade() noexcept;

    // Last rendered Auto threshold for the UI. NaN until playback and when Auto is inactive.
    double effectiveThresholdDb() const;

    // Processes main in place. sidechain may be null when nothing is connected. Blocks may be of any size, changing
    // from call to call. The output doesn't depend on how the host cuts the audio into blocks, sample for sample: the
    // Engine moves on a grid of 16-sample runs that starts at prepare() and carries across calls. While Detection
    // Audition isn't held, the dry input and processed path are blended by Mix, after time alignment.
    // With External selected each main channel
    // detects from the Sidechain channel of its own index, a mono Sidechain is detected from by every main channel,
    // and a mono main detects from the louder of a stereo Sidechain's two channels at each sample. A Sidechain contributes its first
    // two channels. A null one, one with no channels, or one with fewer samples than main counts as none connected,
    // and the detector then hears silence. A non-finite Sidechain sample is heard as silence too.
    //
    // The Detection EQ filters what the detector hears, and Detection Audition plays, never the processed sound.
    void process (AudioBlock main, const ConstAudioBlock* sidechain = nullptr);

    // How many channels the Output Level has: one per channel the Engine was prepared with, up to two.
    int outputLevelChannels() const;

    // The Output Level of a channel (0 to outputLevelChannels() - 1): what process() sends on, after everything, so
    // after Output Gain. Its peak is the sample peak since the last read, and reading resets it, so a peak between two
    // reads is reported once, by the next; its RMS is over the last 300 ms on the run grid. Another channel reads the
    // floor.
    plugkit::OutputLevel readOutputLevel (int channel);

    // Copies up to maxRecords of the level history, oldest first, and returns how many were copied: a record per run
    // process() has completed since the last read, the same record for record however the host cuts the audio into
    // blocks. When the reader falls behind, the history holds levelHistoryCapacity() records and drops new ones.
    int readLevels (LevelRecord* destination, int maxRecords);

    // Drops what the level history holds, so the next readLevels() copies only runs completed after this: a reader
    // starting afresh, the editor opening, sees current levels rather than what piled up while nothing read them. From
    // readLevels()'s reader thread.
    void skipLevels();

    // How many records the level history holds between reads, at least 150 ms of runs: the reader's buffer is this
    // big. Safe to call from any thread.
    int levelHistoryCapacity() const;

    // Each tap carries one mono signal, a sample per input sample at the prepared rate, the
    // same sample for sample however the host cuts the audio into blocks.
    //
    // A read copies up to maxSamples, oldest first, and returns how many were copied; when the reader falls behind, the
    // tap holds its capacity's samples and drops new ones. A skip drops what the tap holds, so the next read copies
    // only samples played after it; reads and skips come from the tap's one reader thread. The capacity, at least
    // 150 ms of samples, is the reader's buffer size, safe to ask from any thread.
    //
    // The input tap carries the main input as process() receives it, before any stage: non-finite samples silenced, as
    // they play, and not delayed in either Processing Mode.
    //
    // The output tap follows compression, before Colour, Auto Gain and Mix. In High Quality
    // its delay is the lookahead budget.
    //
    // The key tap follows source selection and Detection EQ, before lookahead. Stereo and Dual Mono use
    // the channel mean, while Mid and Side carry their respective detector signal on stereo tracks.
    int read (Tap tap, float* destination, int maxSamples);
    void skip (Tap tap);
    int capacity (Tap tap) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace comp1
