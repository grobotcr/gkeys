#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>
#include "Model.h"

struct tsf;

/// One playable instrument loaded into a layer. All calls except the
/// constructor happen with the engine's lock held, on the audio or MIDI thread.
class LayerSource
{
public:
    virtual ~LayerSource() = default;
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void noteOn (int note, float velocity) = 0;
    virtual void noteOff (int note) = 0;
    virtual void setSustain (bool down) = 0;
    virtual void setPitchBend (int value14bit) = 0;
    virtual void allNotesOff (bool immediately) = 0;
    /// Adds this source's output to left/right, multiplied by gain.
    virtual void renderAdd (float* left, float* right, int numSamples, float gain) = 0;
    virtual bool isSilent() const = 0;
};

/// A sound decoded once and shared by every layer that uses it.
struct LoadedSample
{
    juce::AudioBuffer<float> data;
    double sampleRate = 44100.0;
    int loopStart = -1, loopEnd = -1; // from the file's own loop markers
};

/// One SFZ region (or one WAV file of a sample folder).
struct Zone
{
    std::shared_ptr<LoadedSample> sample;
    int loKey = 0, hiKey = 127, loVel = 1, hiVel = 127, root = 60;
    double tuneCents = 0.0;
    float gain = 1.0f, pan = 0.0f;
    float attack = 0.001f, decay = 0.0f, sustain = 1.0f, release = 0.25f;
    int loopMode = 0; // 0 no loop, 1 one shot, 2 continuous, 3 until release
    int loopStart = -1, loopEnd = -1, offset = 0;
    int seqLength = 1, seqPosition = 1;
    float loRand = 0.0f, hiRand = 1.0f;
    bool onRelease = false;
    int loPedal = 0, hiPedal = 127;
};

/// Information shown in the library before a sound is loaded.
struct SoundInfo
{
    int zones = 0, velocityLayers = 0, lowKey = 127, highKey = 0;
    juce::int64 bytes = 0;
};

namespace sources
{
/// Builds a playable source. Runs on a background thread; returns nullptr and
/// fills error when the sound cannot be used.
std::unique_ptr<LayerSource> create (const gk::SoundRef&, juce::String& error);

/// Parses an SFZ file into zones without loading audio (samples left empty).
std::vector<Zone> parseSfz (const juce::File&, juce::String& error, std::vector<juce::File>* sampleFiles = nullptr);

/// Maps a folder of samples by the note names in their file names.
std::vector<Zone> mapSampleFolder (const juce::File& folder, std::vector<juce::File>& files);

/// Presets inside an SF2 file, read from its header only.
/// SoundRef.preset stores bank * 128 + program.
struct Sf2Preset { int bank = 0, program = 0; juce::String name; };
std::vector<Sf2Preset> readSf2Presets (const juce::File&);

SoundInfo describe (const std::vector<Zone>&);
bool isAudioFile (const juce::File&);
int parseNoteName (const juce::String& text); // "c#4" -> 61, "60" -> 60, -1 if none
} // namespace sources
