#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <map>
#include <cmath>
#include <vector>

namespace gk
{
/// Where a layer's sound comes from.
/// kind: "" (no sound: the channel is silent), "sf2" (file + preset index),
/// "sfz" (file) or "wav" (folder of WAV/AIFF/FLAC samples).
/// Sessions from earlier versions may say "builtin": it is read as no sound.
struct SoundRef
{
    juce::String kind;
    juce::String path;
    int preset = 0;
    juce::String name;

    bool operator== (const SoundRef& o) const { return kind == o.kind && path == o.path && preset == o.preset; }
    bool operator!= (const SoundRef& o) const { return ! (*this == o); }
};

inline bool hasSound (const SoundRef& s) { return s.kind.isNotEmpty(); }
juce::String soundName (const SoundRef&);
juce::String formatLabel (const juce::String& kind); // "SF2", "SFZ", "WAV"

/// Audio effects, in the same order and with the same ids as the iPad app.
enum EffectType { fxNone = 0, fxTone, fxCutoff, fxEq, fxCompressor, fxChorus, fxDelay, fxHall, fxSpace, fxShimmer, fxBitcrusher, fxRotator, fxPulse, effectTypeCount };
extern const char* const effectIds[effectTypeCount];
juce::String effectLabel (int type);
juce::String effectShortLabel (int type); // fits a channel strip
double effectDefaultMix (int type);
int effectFromId (const juce::String&);

enum MidiEffectType { midiNone = 0, midiOctaveUp, midiOctaveDown, midiEasyChord, midiArpeggiator, midiEffectTypeCount };
extern const char* const midiEffectIds[midiEffectTypeCount];
juce::String midiEffectLabel (int type);
juce::String midiEffectDetail (int type);
int midiEffectFromId (const juce::String&);

struct EffectSlot
{
    int type = fxNone;
    bool on = true;
    double mix = 0.35;
    double a = 0.5, b = 0.5, c = 0.5; // meaning depends on the effect (see effectParams)
};

/// A starting point for each effect.
EffectSlot effectDefaults (int type);
/// Effects that change the sound itself (in series) rather than adding to it.
inline bool effectIsSerial (int type) { return type == fxTone || type == fxCutoff || type == fxEq || type == fxCompressor || type == fxRotator || type == fxPulse; }

/// The knobs of an effect; the first one is the knob on the channel strip.
struct EffectParam
{
    enum Field { mix, a, b, c };
    enum Format { percent, decibels, tone, division, hertz, speed, balance, lowCut };
    Field field;
    juce::String name;
    Format format;
};
std::vector<EffectParam> effectParams (int type);
double effectValue (const EffectSlot&, EffectParam::Field);
void setEffectValue (EffectSlot&, EffectParam::Field, double);
juce::String effectValueText (const EffectParam&, double value);
/// Delay times in beats of the song's tempo.
constexpr int delayDivisionCount = 7;
double delayDivisionBeats (double value);
/// Cutoff knob (0-1) to Hz, 80 Hz to 20 kHz.
double cutoffHz (double value);
/// Low filter knob (0-1) to Hz, 20 Hz to 2 kHz (0 = off).
double lowCutHz (double value);
/// Envelope knobs (0-1) to seconds.
inline double envelopeSeconds (double v, double shortest, double longest) { return shortest * std::pow (longest / shortest, juce::jlimit (0.0, 1.0, v)); }
int delayDivisionIndex (double value);

struct MidiEffectSlot
{
    int type = midiNone;
    bool on = true;
    int rate = 3; // arpeggiator: 0 = 1/4, 1 = 1/8, 2 = 1/8 tresillo, 3 = 1/16
};
extern const char* const arpRateNames[4];

/// A sound-effect pad (claps, cymbal swell, rain…): an audio file copied into the
/// G-KEYS "Efectos" folder.
struct FxPad
{
    juce::String path, name;
    bool loops = false;   // keeps going until tapped again, else plays once
    double volume = 0.8;
    bool isEmpty() const { return path.isEmpty(); }
};
juce::File effectsFolder();

struct Layer
{
    SoundRef sound;
    double volume = 0.0;
    std::array<EffectSlot, 3> effects; // three audio effects in series
    MidiEffectSlot midiEffect;
    int lowKey = 0;
    int highKey = 127;
    // Playing options of the channel.
    bool mono = false;        // one note at a time
    bool noPedal = false;     // ignores the sustain pedal
    double touch = 1.0;       // velocity sensitivity: 0 = every note at the same level
    // Volume envelope of the channel, over the sound's own (AHDSR, each 0-1).
    bool envelopeOn = false;
    double attack = 0.0, hold = 0.0, decay = 0.5, sustain = 1.0, release = 0.55;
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
    int tempo = 72;     // BPM for the delay and the arpeggiator
};

extern const char* const stripNames[8];
juce::String noteName (int pitchClass);
juce::String midiName (int note);

// MIDI actions, same set as the iPad app.
constexpr int actionCount = 43;
extern const char* const actionIds[actionCount];
juce::String actionLabel (const juce::String& id);
juce::String actionGroup (const juce::String& id); // section shown in the MIDI panel
bool actionIsContinuous (const juce::String& id);  // faders and knobs
int actionLayer (const juce::String& id);          // 0-7 for layer volumes, else -1
int actionMute (const juce::String& id);           // 0-7 for channel on/off, else -1
int actionFx (const juce::String& id);             // 0-11 for the sound-effect pads, else -1

/// One control of the keyboard tied to an action. channel -1 = any channel.
struct MidiBinding
{
    juce::String kind; // "cc" or "note"
    int channel = -1, number = 0;
    juce::String action;
    bool matches (const juce::String& k, int ch, int n) const { return kind == k && number == n && (channel < 0 || channel == ch); }
    juce::String controlLabel() const;
};

/// A message from the keyboard, for the monitor and for learning.
struct MidiEventInfo
{
    juce::String kind;
    int channel = 0, number = 0, value = 0;
    juce::String label() const;
};

/// Key used to remember per-sound settings (octave correction, hidden).
juce::String soundKey (const SoundRef&);

struct Session
{
    std::vector<Song> songs;
    juce::String selected;
    double master = 0.8;
    double padVolume = 0.18;
    double reverb = 0.12;
    double cutoff = 18000.0;
    juce::StringArray libraryFolders;
    SoundRef padSound;
    std::vector<MidiBinding> bindings;
    int keyboardChannel = -1;          // -1: every channel plays (except percussion)
    SoundRef drumSound { "", {}, 0, {} }; // kind "" = no kit chosen
    int drumChannel = 9;               // channel 10
    double drumVolume = 0.8;
    std::map<juce::String, int> soundOctaves;
    juce::StringArray hiddenSounds;    // sound keys removed from the library
    std::map<juce::String, juce::String> soundCategories; // categories chosen by hand
    juce::StringArray libraryFiles;    // sounds added one by one, outside the folders
    std::array<FxPad, 12> fxPads;      // the pad panel's second mode
    double fxVolume = 0.8;
    int padPanelMode = 0;              // 0 pads de tonalidad, 1 efectos
    int interfaceScale = 0;            // percent; 0 = fit the screen automatically
};

Song makeSong (const juce::String& title, int key, Layer first, Layer second);
Session starterSession();

juce::File dataFolder();
Session loadSession();
bool saveSession (const Session&);
Session loadSessionFrom (const juce::File&);
juce::String sessionToJson (const Session&);
} // namespace gk
