#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include "Model.h"

/// Stereo delay buffer with fractional reads.
class DelayBuffer
{
public:
    void prepare (int maxSamples);
    void clear();
    void push (float l, float r);
    float readL (float delay) const { return read (left, delay); }
    float readR (float delay) const { return read (right, delay); }
    int size() const { return (int) left.size(); }

private:
    float read (const std::vector<float>& buffer, float delay) const;
    std::vector<float> left, right;
    int write = 0;
};

/// The three effects of one channel. Every effect is prepared in advance so that
/// changing an effect never allocates on the audio thread.
class ChannelEffects
{
public:
    void prepare (double sampleRate, int blockSize);
    /// Processes one block in place. bpm sets the delay time.
    void process (float* l, float* r, int n, const std::array<gk::EffectSlot, 3>& slots, int bpm);
    bool active (const std::array<gk::EffectSlot, 3>& slots) const;

private:
    struct Slot
    {
        int lastType = gk::fxNone;
        DelayBuffer chorus, delay, pitch;
        juce::Reverb reverb;
        float lfo = 0.0f;
        float feedbackL = 0.0f, feedbackR = 0.0f;   // delay tone
        std::vector<float> shimmerL, shimmerR;      // last block of the shimmer, fed back
        float pitchPhase = 0.0f;
        float holdL = 0.0f, holdR = 0.0f;
        int holdCount = 0;
    };
    void reset (Slot&, int type);
    void chorus (Slot&, float* l, float* r, int n, float mix);
    void delay (Slot&, float* l, float* r, int n, float mix, int bpm);
    void reverb (Slot&, float* l, float* r, int n, float mix);
    void shimmer (Slot&, float* l, float* r, int n, float mix);
    void crush (Slot&, float* l, float* r, int n, float mix);

    std::array<Slot, 3> slots;
    std::vector<float> wetL, wetR;
    double rate = 48000.0;
};
