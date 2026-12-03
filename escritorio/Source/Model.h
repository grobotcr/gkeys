#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <map>
#include <vector>

namespace gk
{
// Sounds in GKeys.sf2 (bank 0): Warm Grand, Soft Electric, Air Pad.
constexpr int instrumentCount = 3;
juce::String instrumentLabel (int instrument);

struct Layer
{
    int instrument = 0;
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
};

extern const char* const stripNames[8];
juce::String noteName (int pitchClass);
juce::String midiName (int note);

// MIDI Learn actions, same set and order as the iPad app.
extern const char* const actionIds[13];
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
};

Song makeSong (const juce::String& title, int key, Layer first, Layer second);
Session starterSession();

juce::File dataFolder();
Session loadSession();
bool saveSession (const Session&);
} // namespace gk
