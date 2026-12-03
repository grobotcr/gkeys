#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <map>
#include <vector>

namespace gk
{
/// Where a layer's sound comes from.
/// kind: "builtin" (GKeys.sf2, preset 0-2), "sf2" (file + preset index),
/// "sfz" (file) or "wav" (folder of WAV/AIFF/FLAC samples).
struct SoundRef
{
    juce::String kind = "builtin";
    juce::String path;
    int preset = 0;
    juce::String name;

    bool operator== (const SoundRef& o) const { return kind == o.kind && path == o.path && preset == o.preset; }
    bool operator!= (const SoundRef& o) const { return ! (*this == o); }
};

constexpr int builtinCount = 3;
juce::String builtinName (int preset);
SoundRef builtinSound (int preset);
juce::String soundName (const SoundRef&);
juce::String formatLabel (const juce::String& kind); // "SF2", "SFZ", "WAV"

struct Layer
{
    SoundRef sound;
    double volume = 0.0;
    int lowKey = 0;
    int highKey = 127;
    int transpose = 0;
    bool muted = false;
};

struct Song
{
    juce::String id;
    juce::String title;
    int key = 0;
    std::array<Layer, 8> layers;
    juce::String notes;
    int octave = 0;     // -3..+3, shifts every layer
    int transpose = 0;  // -12..+12 semitones
};

extern const char* const stripNames[8];
juce::String noteName (int pitchClass);
juce::String midiName (int note);

// MIDI Learn actions, same set and order as the iPad app.
constexpr int actionCount = 17;
extern const char* const actionIds[actionCount];
juce::String actionLabel (const juce::String& id);

struct Session
{
    std::vector<Song> songs;
    juce::String selected;
    std::map<juce::String, int> assignments;
    double master = 0.8;
    double padVolume = 0.18;
    double reverb = 0.12;
    double cutoff = 18000.0;
    juce::StringArray libraryFolders;
    SoundRef padSound = builtinSound (2);
};

Song makeSong (const juce::String& title, int key, Layer first, Layer second);
Session starterSession();

juce::File dataFolder();
Session loadSession();
bool saveSession (const Session&);
} // namespace gk
