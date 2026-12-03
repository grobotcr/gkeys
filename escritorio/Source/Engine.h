#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <set>
#include <functional>
#include "Model.h"

struct tsf;

/// Audio + MIDI engine. Eight layer channels and a separate tonic pad, played
/// from GKeys.sf2 with TinySoundFont, then low-pass, reverb and master gain.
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
    void saveDeviceState();

    int midiInputCount() const;
    juce::String outputName() const;
    juce::String errorText;

    /// Control changes not used for playing, delivered on the message thread.
    std::function<void (int cc, int value)> onControl;

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs,
                                           float* const* outputs, int numOutputs, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void timerCallback() override;
    void handle (const juce::MidiMessage&);
    void applyLayers();
    void enableMidiInputs();

    tsf* inst = nullptr;
    tsf* drone = nullptr;
    juce::SpinLock lock;
    gk::Song song;
    bool hasSong = false;
    int droneNote = -1;
    double sampleRate = 48000.0;

    std::atomic<float> master { 0.8f }, padLevel { 0.18f }, reverbAmount { 0.12f }, cutoff { 18000.0f };
    float appliedCutoff = -1.0f, appliedReverb = -1.0f;
    juce::Reverb reverb;
    juce::IIRFilter lowL, lowR;
    std::vector<float> interleaved, droneBuffer;
    juce::AudioBuffer<float> work;
};
