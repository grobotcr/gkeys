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
        float mix = 0.0f;   // smoothed amount
        DelayBuffer chorus, delay, pitch;
        juce::Reverb reverb;
        float lfo = 0.0f;
        float feedbackL = 0.0f, feedbackR = 0.0f;   // delay tone
        std::vector<float> shimmerL, shimmerR;      // last block of the shimmer, fed back
        float pitchPhase = 0.0f;
        float holdL = 0.0f, holdR = 0.0f;
        int holdCount = 0;
        // Series effects.
        std::array<juce::IIRFilter, 6> filters;   // tone: 0-1, EQ: 0-5 (pairs L/R)
        std::array<juce::IIRFilter, 2> shelves;   // tone: brighter
        double lastA = -1.0, lastB = -1.0, lastC = -1.0;
        float envelope = 0.0f;
        // Rotator (rotary speaker): horn and drum phases and speeds.
        double hornPhase = 0.0, drumPhase = 0.0, hornSpeed = 0.8, drumSpeed = 0.7;
        float crossover = 0.0f;
        double pulsePhase = 0.0;
        float pulseGain = 1.0f;
    };
    void reset (Slot&, int type);
    void chorus (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix);
    void pulse (Slot&, const gk::EffectSlot&, float* l, float* r, int n, int bpm);
    void delay (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix, int bpm);
    void reverb (Slot&, float* l, float* r, int n, float mix);
    void shimmer (Slot&, float* l, float* r, int n, float mix);
    void crush (Slot&, float* l, float* r, int n, float mix);

    /// Each slot has two processors: when the effect changes, the old one keeps
    /// ringing (with no new input) while the new one starts.
    struct SlotPair
    {
        std::array<Slot, 2> procs;
        int active = 0;
        int tailLeft = 0, tailLength = 1;
        float tailMix = 0.0f;
    };
    void run (Slot&, const gk::EffectSlot& params, int type, float* l, float* r, int n, float mix, int bpm);
    void tone (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix);
    void cutoff (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix);
    void rotator (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix);
    void equalize (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix);
    void compress (Slot&, const gk::EffectSlot&, float* l, float* r, int n, float mix);
    void blend (const float* wl, const float* wr, float* l, float* r, int n, float mix);
    std::array<gk::EffectSlot, 3> tailParams;
    std::array<SlotPair, 3> slots;
    std::vector<float> tailL, tailR;
    std::vector<float> wetL, wetR;
    double rate = 48000.0;
};
