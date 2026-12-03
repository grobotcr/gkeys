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
    void setReverb (double);
    void setCutoff (double);
    void setDrone (int midiNote); // -1 stops it
    void panic();
    void previewNote (int note);
    void auditionSound (const gk::SoundRef&); // plays a short chord with any sound
    void setPadSound (const gk::SoundRef&);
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
    /// Control changes not used for playing, delivered on the message thread.
    std::function<void (int cc, int value)> onControl;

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
    void requestSound (int slot, const gk::SoundRef&); // slot 8 = audition, slot 9 = tonic pad
    void install (int slot, int generation, std::unique_ptr<LayerSource>, const juce::String& error);

    static constexpr int slots = 10;
    juce::SpinLock lock;
    std::array<std::unique_ptr<LayerSource>, slots> sources;
    std::array<gk::SoundRef, slots> requested;
    std::array<int, slots> generation {};
    std::array<juce::String, 8> status;
    juce::String padState;
    std::array<int, 128> noteShift {}; // shift used when each key went down
    std::vector<std::unique_ptr<LayerSource>> retired;
    std::unique_ptr<LayerSource> drone;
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
    juce::AudioBuffer<float> work, droneWork;
};
