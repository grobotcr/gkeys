#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <set>
#include "Model.h"
#include "Sources.h"
#include "Effects.h"

/// Audio + MIDI engine. Each of the eight layers plays its own source (SF2,
/// SFZ or a sample folder); the tonic pad is separate. Then low-pass, reverb
/// and master gain.
class Engine : private juce::AudioIODeviceCallback,
               private juce::MidiInputCallback,
               private juce::Timer
{
public:
    Engine();
    ~Engine() override;

    juce::AudioDeviceManager deviceManager;

    void loadSong (const gk::Song&);
    void updateSong (const gk::Song&);
    void setMaster (double);
    void setPadLevel (double);

    // Sound-effect pads (claps, cymbal swells, rain…).
    void loadFx (int pad, const juce::File& file);   // empty file clears the pad
    void playFx (int pad, bool loops);
    void stopFx (int pad, double fadeSeconds);
    void setFxPadVolume (int pad, double);
    void setFxLevel (double v) { fxLevel = (float) v; }
    bool fxIsPlaying (int pad) const { return fxPlayingFlags[(size_t) pad].load(); }
    std::function<void()> onFxChanged; // called on the message thread when a pad loads or starts
    void setReverb (double);
    void setCutoff (double);
    void setDrone (int midiNote); // -1 stops it
    void panic();
    void previewNote (int note);
    void auditionSound (const gk::SoundRef&); // plays a short chord with any sound
    void setPadSound (const gk::SoundRef&);
    void setDrumSound (const gk::SoundRef&); // kind "" removes the kit
    void setDrumVolume (double);
    /// Notes taken by MIDI assignments (channel * 128 + note; channel 16 = any),
    /// learning mode, keyboard channel (-1 = all) and percussion channel.
    void setRouting (std::set<int> boundNotes, bool learning, int keyboardChannel, int drumChannel);
    /// Octave corrections per sound for the 8 layers, the tonic pad and the kit.
    void setSoundShifts (std::array<int, 8> layers, int pad, int drum);
    juce::String padStatus() const { return padState; }
    void saveDeviceState();

    int midiInputCount() const;
    juce::String outputName() const;
    juce::String errorText;
    float cpuPercent() const;
    float outputLevel() const { return meter.load(); }

    /// Status per layer: empty when ready, "loading" while loading, or an error.
    juce::String layerStatus (int layer) const { return status[(size_t) layer]; }
    std::function<void()> onStatusChanged;
    /// Controls, assigned notes and pads, delivered on the message thread.
    std::function<void (const gk::MidiEventInfo&)> onEvent;

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs,
                                           float* const* outputs, int numOutputs, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void timerCallback() override;
    void handle (const juce::MidiMessage&);
    void enableMidiInputs();
    void requestSound (int slot, const gk::SoundRef&); // slot 8 = audition, 9 = tonic pad, 10 = percussion
    void post (const juce::String& kind, int channel, int number, int value);
    void install (int slot, int generation, std::unique_ptr<LayerSource>, const juce::String& error,
                  std::unique_ptr<LayerSource> secondPad = {});

    static constexpr int slots = 11;
    juce::SpinLock lock;
    std::array<std::unique_ptr<LayerSource>, slots> sources;
    std::array<gk::SoundRef, slots> requested;
    std::array<int, slots> generation {};
    std::array<juce::String, 8> status;
    juce::String padState;
    std::array<int, 128> noteShift {}; // shift used when each key went down
    /// Sounds replaced by a song change. Keys still held on them keep sounding, through
    /// their channel's effects, until released; then they ring out and are freed.
    struct Retired
    {
        std::unique_ptr<LayerSource> source;
        int layer = -1; // channel 0-7, or -1 for the pad and the percussion
        float gain = 1.0f;
    };
    std::array<float, 8> renderedGain {};

    // Channel volume envelope (AHDSR). While it releases, the notes keep sounding;
    // they are let go when the envelope reaches silence.
    struct Envelope
    {
        int held = 0;           // keys held on the channel
        int stage = 0;          // 0 idle, 1 attack, 2 hold, 3 decay/sustain, 4 release
        float gain = 0.0f;
        double holdLeft = 0.0;
        std::array<bool, 128> pending {};  // notes waiting for the release to end
    };
    std::array<Envelope, 8> envelopes;
    bool sustainDown = false;
    void envelopeNoteOn (int layer);
    void envelopeNoteOff (int layer);
    void flushPending (int layer);
    void renderEnvelope (int layer, float* l, float* r, int n);

    struct FxVoice
    {
        std::shared_ptr<juce::AudioBuffer<float>> sample;  // stereo
        double sampleRate = 44100.0, position = -1.0;        // -1: silent
        bool loops = false;
        float volume = 0.8f, fade = 1.0f, fadeStep = 0.0f;  // fadeStep > 0 while stopping
    };
    std::array<FxVoice, 12> fx;
    std::array<std::atomic<bool>, 12> fxPlayingFlags {};
    std::atomic<float> fxLevel { 0.8f };
    juce::AudioBuffer<float> fxWork;
    std::vector<std::shared_ptr<juce::AudioBuffer<float>>> fxGarbage;
    std::vector<Retired> retired;
    void retire (std::unique_ptr<LayerSource> source, int layer, bool release);
    std::unique_ptr<LayerSource> drums;
    /// Two pad voices so a new key fades in while the previous one fades out.
    struct PadVoice
    {
        std::unique_ptr<LayerSource> source;
        int base = -1;            // note played (key + pad shift), -1 when silent
        float gain = 0.0f, from = 0.0f, to = 0.0f, progress = 1.0f, step = 0.0f;
        bool stopWhenSilent = false;
    };
    std::array<PadVoice, 2> pads;
    int padVoice = 0;
    juce::AudioBuffer<float> padWork;
    void startPad (int voice, int key, bool fade);
    void stopPad (int voice);
    void fadePad (int voice, float target, double seconds, bool stopAfter);
    std::set<int> boundNotes;
    bool learning = false;
    int keyboardChannel = -1, drumChannel = 9;
    std::array<int, 8> soundShifts {};
    int padShift = 0, drumShift = 0;
    std::atomic<float> drumLevel { 0.8f };
    juce::ThreadPool loader { 1 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    gk::Song song;
    bool hasSong = false;
    int droneNote = -1;
    double sampleRate = 48000.0;
    int blockSize = 512;

    std::atomic<float> master { 0.8f }, padLevel { 0.18f }, reverbAmount { 0.12f }, cutoff { 18000.0f }, meter { 0.0f };
    float appliedCutoff = -1.0f, appliedReverb = -1.0f;
    juce::Reverb reverb;
    juce::IIRFilter lowL, lowR;
    juce::AudioBuffer<float> work, droneWork, layerWork;
    std::array<ChannelEffects, 8> effects;

    // MIDI effects (all guarded by lock).
    struct Arpeggio
    {
        std::array<int, 16> held {};  // notes held, in press order
        int count = 0;
        std::array<int, 128> fromInput; // input key → held note, -1 if none
        int playing = -1, step = 0;
        float velocity = 0.7f;
        double untilNext = 0.0;       // samples to the next step
        Arpeggio() { fromInput.fill (-1); }
    };
    std::array<Arpeggio, 8> arps;
    std::array<std::array<std::array<int, 3>, 128>, 8> soundingNotes {};
    std::array<std::array<int, 128>, 8> soundingCount {};
    int expand (int played, int note, int effect, std::array<int, 3>& out) const;
    void arpPress (int layer, int note, int played, float velocity);
    void arpRelease (int layer, int note);
    void arpAdvance (int samples);
    void stopMidiEffects();
};
