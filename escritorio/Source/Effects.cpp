#include "Effects.h"
#include <cmath>

void DelayBuffer::prepare (int maxSamples)
{
    left.assign ((size_t) juce::jmax (4, maxSamples), 0.0f);
    right.assign (left.size(), 0.0f);
    write = 0;
}

void DelayBuffer::clear()
{
    std::fill (left.begin(), left.end(), 0.0f);
    std::fill (right.begin(), right.end(), 0.0f);
}

void DelayBuffer::push (float l, float r)
{
    left[(size_t) write] = l;
    right[(size_t) write] = r;
    write = (write + 1) % (int) left.size();
}

float DelayBuffer::read (const std::vector<float>& buffer, float delay) const
{
    const int count = (int) buffer.size();
    delay = juce::jlimit (1.0f, (float) (count - 2), delay);
    float position = (float) write - delay;
    while (position < 0.0f) position += (float) count;
    const int a = (int) position % count;
    const int b = (a + 1) % count;
    const float t = position - std::floor (position);
    return buffer[(size_t) a] + (buffer[(size_t) b] - buffer[(size_t) a]) * t;
}

void ChannelEffects::prepare (double sampleRate, int blockSize)
{
    rate = sampleRate;
    wetL.assign ((size_t) blockSize, 0.0f);
    wetR.assign ((size_t) blockSize, 0.0f);
    tailL.assign ((size_t) blockSize, 0.0f);
    tailR.assign ((size_t) blockSize, 0.0f);
    for (auto& pair : slots)
    for (auto& s : pair.procs)
    {
        s.chorus.prepare ((int) (sampleRate * 0.05));
        s.delay.prepare ((int) (sampleRate * 1.6));
        s.pitch.prepare ((int) (sampleRate * 0.1));
        s.shimmerL.assign ((size_t) blockSize, 0.0f);
        s.shimmerR.assign ((size_t) blockSize, 0.0f);
        s.reverb.setSampleRate (sampleRate);
        reset (s, s.lastType);
    }
}

bool ChannelEffects::active (const std::array<gk::EffectSlot, 3>& wanted) const
{
    for (size_t i = 0; i < 3; ++i)
        if ((wanted[i].type != gk::fxNone && wanted[i].on) || slots[i].procs[(size_t) slots[i].active].lastType != gk::fxNone
            || slots[i].tailLeft > 0) return true;
    return false;
}

void ChannelEffects::reset (Slot& s, int type)
{
    s.lastType = type;
    s.chorus.clear();
    s.delay.clear();
    s.pitch.clear();
    s.reverb.reset();
    s.feedbackL = s.feedbackR = 0.0f;
    std::fill (s.shimmerL.begin(), s.shimmerL.end(), 0.0f);
    std::fill (s.shimmerR.begin(), s.shimmerR.end(), 0.0f);
    s.holdL = s.holdR = 0.0f;
    s.holdCount = 0;
    for (auto& f : s.filters) f.reset();
    for (auto& f : s.shelves) f.reset();
    s.lastA = s.lastB = s.lastC = -1.0;
    s.envelope = 0.0f;
    s.crossover = 0.0f;
    s.pulsePhase = 0.0;
    s.pulseGain = 1.0f;
    s.hornSpeed = 0.8;
    s.drumSpeed = 0.7;
    juce::Reverb::Parameters p;
    p.dryLevel = 0.0f;
    p.width = 1.0f;
    if (type == gk::fxHall) { p.roomSize = 0.82f; p.damping = 0.45f; }
    else if (type == gk::fxSpace) { p.roomSize = 0.96f; p.damping = 0.22f; }
    else { p.roomSize = 0.93f; p.damping = 0.3f; } // shimmer
    p.wetLevel = type == gk::fxShimmer ? 0.3f : 0.5f;
    s.reverb.setParameters (p);
}

void ChannelEffects::process (float* l, float* r, int n, const std::array<gk::EffectSlot, 3>& wanted, int bpm)
{
    n = juce::jmin (n, (int) wetL.size());
    for (size_t i = 0; i < 3; ++i)
    {
        auto& pair = slots[i];
        const auto& slot = wanted[i];
        const int type = slot.on ? slot.type : gk::fxNone;
        auto* current = &pair.procs[(size_t) pair.active];
        if (type != current->lastType)
        {
            // The old effect becomes a tail that fades out over a few seconds.
            const bool ringing = current->lastType != gk::fxNone && current->lastType != gk::fxBitcrusher
                                 && current->lastType != gk::fxChorus && ! gk::effectIsSerial (current->lastType);
            pair.tailLength = juce::jmax (1, (int) (rate * (current->lastType == gk::fxDelay ? 2.5 : 4.0)));
            pair.tailLeft = ringing ? pair.tailLength : 0;
            pair.tailMix = current->mix;
            tailParams[i] = slot;
            pair.active = 1 - pair.active;
            current = &pair.procs[(size_t) pair.active];
            reset (*current, type);
            current->mix = 0.0f; // fades in
        }
        // Smooth the amount so turning a knob never clicks.
        const float target = (float) juce::jlimit (0.0, 1.0, slot.mix);
        current->mix += (target - current->mix) * juce::jmin (1.0f, (float) n / (float) (rate * 0.05));
        run (*current, slot, type, l, r, n, current->mix, bpm);

        if (pair.tailLeft > 0)
        {
            auto& tail = pair.procs[(size_t) (1 - pair.active)];
            std::fill (tailL.begin(), tailL.begin() + n, 0.0f);
            std::fill (tailR.begin(), tailR.begin() + n, 0.0f);
            run (tail, tailParams[i], tail.lastType, tailL.data(), tailR.data(), n, pair.tailMix, bpm);
            for (int k = 0; k < n; ++k)
            {
                const float fade = (float) juce::jmax (0, pair.tailLeft - k) / (float) pair.tailLength;
                l[k] += tailL[(size_t) k] * fade;
                r[k] += tailR[(size_t) k] * fade;
            }
            pair.tailLeft -= n;
            if (pair.tailLeft <= 0) reset (tail, gk::fxNone);
        }
    }
}

void ChannelEffects::run (Slot& s, const gk::EffectSlot& p, int type, float* l, float* r, int n, float mix, int bpm)
{
    switch (type)
    {
        case gk::fxTone: tone (s, p, l, r, n, mix); break;
        case gk::fxCutoff: cutoff (s, p, l, r, n, mix); break;
        case gk::fxRotator: rotator (s, p, l, r, n, mix); break;
        case gk::fxEq: equalize (s, p, l, r, n, mix); break;
        case gk::fxCompressor: compress (s, p, l, r, n, mix); break;
        case gk::fxChorus: chorus (s, p, l, r, n, mix); break;
        case gk::fxPulse: pulse (s, p, l, r, n, bpm); break;
        case gk::fxDelay: delay (s, p, l, r, n, mix, bpm); break;
        case gk::fxHall:
        case gk::fxSpace: reverb (s, l, r, n, mix); break;
        case gk::fxShimmer: shimmer (s, l, r, n, mix); break;
        case gk::fxBitcrusher: crush (s, l, r, n, mix); break;
        default: break;
    }
}

void ChannelEffects::chorus (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix)
{
    // Two voices swept around 12 ms, one per side. Velocidad 0.1-4 Hz, Profundidad 0.5-6 ms.
    const float speed = 0.1f * std::pow (40.0f, (float) juce::jlimit (0.0, 1.0, p.a));
    const float base = (float) rate * 0.012f, depth = (float) rate * (0.0005f + 0.0055f * (float) juce::jlimit (0.0, 1.0, p.b));
    const float step = juce::MathConstants<float>::twoPi * speed / (float) rate;
    for (int i = 0; i < n; ++i)
    {
        s.chorus.push (l[i], r[i]);
        const float a = s.chorus.readL (base + depth * std::sin (s.lfo));
        const float b = s.chorus.readR (base + depth * std::sin (s.lfo + 1.9f));
        s.lfo += step;
        if (s.lfo > juce::MathConstants<float>::twoPi) s.lfo -= juce::MathConstants<float>::twoPi;
        l[i] += a * mix;
        r[i] += b * mix;
    }
}

void ChannelEffects::delay (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix, int bpm)
{
    // Time in beats of the song's tempo (a dotted eighth by default), softened repeats.
    const float time = juce::jmin ((float) s.delay.size() - 4.0f,
                                   (float) (rate * 60.0 / juce::jlimit (40, 220, bpm) * gk::delayDivisionBeats (p.a)));
    const float feedback = (float) juce::jlimit (0.0, 1.0, p.b) * 0.9f;
    for (int i = 0; i < n; ++i)
    {
        const float echoL = s.delay.readL (time), echoR = s.delay.readR (time);
        s.feedbackL += 0.35f * (echoL - s.feedbackL);
        s.feedbackR += 0.35f * (echoR - s.feedbackR);
        // Ping-pong: each side feeds the other.
        s.delay.push (l[i] + s.feedbackR * feedback, r[i] + s.feedbackL * feedback);
        l[i] += echoL * mix;
        r[i] += echoR * mix;
    }
}

void ChannelEffects::reverb (Slot& s, float* l, float* r, int n, float mix)
{
    std::copy (l, l + n, wetL.begin());
    std::copy (r, r + n, wetR.begin());
    s.reverb.processStereo (wetL.data(), wetR.data(), n);
    for (int i = 0; i < n; ++i)
    {
        l[i] += wetL[(size_t) i] * mix * 1.2f;
        r[i] += wetR[(size_t) i] * mix * 1.2f;
    }
}

void ChannelEffects::shimmer (Slot& s, float* l, float* r, int n, float mix)
{
    // An octave up (two crossfaded read heads) fed into a long reverb, with some of
    // the reverb going back into the octave so the shimmer builds.
    const float window = (float) rate * 0.06f;
    const float step = 1.0f / window;
    for (int i = 0; i < n; ++i)
    {
        s.pitch.push (l[i] + s.shimmerL[(size_t) i] * 0.3f, r[i] + s.shimmerR[(size_t) i] * 0.3f);
        float outL = 0.0f, outR = 0.0f;
        for (float offset : { 0.0f, 0.5f })
        {
            float phase = s.pitchPhase + offset;
            if (phase >= 1.0f) phase -= 1.0f;
            const float delayTime = (1.0f - phase) * window + 2.0f;
            const float gain = std::sin (juce::MathConstants<float>::pi * phase);
            outL += s.pitch.readL (delayTime) * gain;
            outR += s.pitch.readR (delayTime) * gain;
        }
        s.pitchPhase += step;
        if (s.pitchPhase >= 1.0f) s.pitchPhase -= 1.0f;
        wetL[(size_t) i] = outL * 0.6f + l[i] * 0.4f;
        wetR[(size_t) i] = outR * 0.6f + r[i] * 0.4f;
    }
    s.reverb.processStereo (wetL.data(), wetR.data(), n);
    for (int i = 0; i < n; ++i)
    {
        s.shimmerL[(size_t) i] = wetL[(size_t) i];
        s.shimmerR[(size_t) i] = wetR[(size_t) i];
        l[i] += wetL[(size_t) i] * mix * 1.6f;
        r[i] += wetR[(size_t) i] * mix * 1.6f;
    }
}

void ChannelEffects::blend (const float* wl, const float* wr, float* l, float* r, int n, float mix)
{
    for (int i = 0; i < n; ++i)
    {
        l[i] += (wl[i] - l[i]) * mix;
        r[i] += (wr[i] - r[i]) * mix;
    }
}

void ChannelEffects::tone (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix)
{
    // 0 = dark (low-pass down to 800 Hz), 0.5 = neutral, 1 = bright (+9 dB above 3 kHz).
    if (p.a != s.lastA)
    {
        s.lastA = p.a;
        const double dark = juce::jmax (0.0, 0.5 - p.a) * 2.0;
        const double bright = juce::jmax (0.0, p.a - 0.5) * 2.0;
        const double cutoff = juce::jmin (rate * 0.45, 20000.0 * std::pow (800.0 / 20000.0, dark));
        const auto low = juce::IIRCoefficients::makeLowPass (rate, cutoff, 0.707);
        const auto shelf = juce::IIRCoefficients::makeHighShelf (rate, 3000.0, 0.707, juce::Decibels::decibelsToGain (bright * 9.0));
        s.filters[0].setCoefficients (low);
        s.filters[1].setCoefficients (low);
        s.shelves[0].setCoefficients (shelf);
        s.shelves[1].setCoefficients (shelf);
    }
    std::copy (l, l + n, wetL.begin());
    std::copy (r, r + n, wetR.begin());
    s.filters[0].processSamples (wetL.data(), n);
    s.filters[1].processSamples (wetR.data(), n);
    s.shelves[0].processSamples (wetL.data(), n);
    s.shelves[1].processSamples (wetR.data(), n);
    blend (wetL.data(), wetR.data(), l, r, n, mix);
}

void ChannelEffects::cutoff (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix)
{
    // A resonant low-pass: Cutoff 80 Hz to 20 kHz, Resonancia from flat to a strong peak.
    if (p.a != s.lastA || p.b != s.lastB)
    {
        // Move gently towards the knob so sweeping it never clicks.
        const double target = p.a;
        const double from = s.lastA < 0.0 ? target : s.lastA;
        const double now = std::abs (target - from) < 0.02 ? target : from + (target - from) * 0.35;
        s.lastA = now;
        s.lastB = p.b;
        const double hz = juce::jmin (rate * 0.45, gk::cutoffHz (now));
        const auto c = juce::IIRCoefficients::makeLowPass (rate, hz, 0.707 + juce::jlimit (0.0, 1.0, p.b) * 7.0);
        s.filters[0].setCoefficients (c);
        s.filters[1].setCoefficients (c);
    }
    // Low filter: removes lows below 20 Hz to 2 kHz.
    const bool lowCut = p.c >= 0.01;
    if (lowCut && p.c != s.lastC)
    {
        s.lastC = p.c;
        const auto h = juce::IIRCoefficients::makeHighPass (rate, gk::lowCutHz (p.c), 0.707);
        s.filters[2].setCoefficients (h);
        s.filters[3].setCoefficients (h);
    }
    std::copy (l, l + n, wetL.begin());
    std::copy (r, r + n, wetR.begin());
    s.filters[0].processSamples (wetL.data(), n);
    s.filters[1].processSamples (wetR.data(), n);
    if (lowCut)
    {
        s.filters[2].processSamples (wetL.data(), n);
        s.filters[3].processSamples (wetR.data(), n);
    }
    // Resonance raises the level around the cutoff; keep the overall level steady.
    const float trim = 1.0f / (1.0f + (float) juce::jlimit (0.0, 1.0, p.b) * 1.2f);
    for (int i = 0; i < n; ++i) { wetL[(size_t) i] *= trim; wetR[(size_t) i] *= trim; }
    blend (wetL.data(), wetR.data(), l, r, n, mix);
}

void ChannelEffects::rotator (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix)
{
    // A rotary speaker: the sound is split at 800 Hz into a horn (highs) and a drum
    // (lows) that spin at their own speeds. Each one moves the pitch slightly (Doppler),
    // the level (closer and farther) and the side it is heard from. "Rápida" speeds both
    // up gradually, as a real cabinet does: the horn in about a second, the drum slower.
    const bool fast = p.a >= 0.5;
    const double hornTarget = fast ? 6.7 : 0.8, drumTarget = fast ? 5.9 : 0.7;
    const double hornRate = 1.0 - std::exp (-1.0 / (rate * 0.6));
    const double drumRate = 1.0 - std::exp (-1.0 / (rate * 2.2));
    const float balance = (float) juce::jlimit (0.0, 1.0, p.b);
    const float hornGain = juce::jmin (1.0f, 2.0f * balance), drumGain = juce::jmin (1.0f, 2.0f * (1.0f - balance));
    const float distance = (float) juce::jlimit (0.0, 1.0, p.c);
    const float hornDepth = (float) rate * 0.0009f * (1.0f - 0.6f * distance);   // samples
    const float drumDepth = (float) rate * 0.0004f * (1.0f - 0.6f * distance);
    const float hornAm = 0.45f * (1.0f - 0.7f * distance), drumAm = 0.25f * (1.0f - 0.7f * distance);
    const float base = (float) rate * 0.003f;
    const float split = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 800.0f / (float) rate);
    const double twoPi = juce::MathConstants<double>::twoPi;
    for (int i = 0; i < n; ++i)
    {
        s.hornSpeed += (hornTarget - s.hornSpeed) * hornRate;
        s.drumSpeed += (drumTarget - s.drumSpeed) * drumRate;
        s.hornPhase += twoPi * s.hornSpeed / rate;
        s.drumPhase += twoPi * s.drumSpeed / rate;
        if (s.hornPhase > twoPi) s.hornPhase -= twoPi;
        if (s.drumPhase > twoPi) s.drumPhase -= twoPi;

        const float mono = 0.5f * (l[i] + r[i]);
        s.crossover += split * (mono - s.crossover);
        const float low = s.crossover, high = mono - low;
        s.pitch.push (high, low);

        const float hs = (float) std::sin (s.hornPhase), hc = (float) std::cos (s.hornPhase);
        const float ds = (float) std::sin (s.drumPhase), dc = (float) std::cos (s.drumPhase);
        // Two microphones, left and right, a quarter turn apart.
        const float hornL = s.pitch.readL (base + hornDepth * (1.0f + hs)) * (1.0f - hornAm * (0.5f + 0.5f * hc));
        const float hornR = s.pitch.readL (base + hornDepth * (1.0f - hs)) * (1.0f - hornAm * (0.5f - 0.5f * hc));
        const float drumL = s.pitch.readR (base + drumDepth * (1.0f + ds)) * (1.0f - drumAm * (0.5f + 0.5f * dc));
        const float drumR = s.pitch.readR (base + drumDepth * (1.0f - ds)) * (1.0f - drumAm * (0.5f - 0.5f * dc));

        const float room = 0.3f * distance;
        wetL[(size_t) i] = (hornL * hornGain + drumL * drumGain) * (1.0f - room) + mono * room;
        wetR[(size_t) i] = (hornR * hornGain + drumR * drumGain) * (1.0f - room) + mono * room;
    }
    blend (wetL.data(), wetR.data(), l, r, n, mix);
}

void ChannelEffects::pulse (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, int bpm)
{
    // Cuts the sound in rhythm at the song's tempo: on for half of each step, then down
    // by Profundidad. Suavidad rounds the edges (0 = hard gate, 1 = gentle wave).
    const double beats = gk::delayDivisionBeats (p.a);
    const double step = (double) juce::jlimit (40, 220, bpm) / 60.0 / beats / rate; // cycles per sample
    const float depth = (float) juce::jlimit (0.0, 1.0, p.b);
    const float soft = (float) juce::jlimit (0.0, 1.0, p.c);
    const float glide = 1.0f - std::exp (-1.0f / (float) (rate * (0.001 + 0.03 * soft)));
    for (int i = 0; i < n; ++i)
    {
        s.pulsePhase += step;
        if (s.pulsePhase >= 1.0) s.pulsePhase -= 1.0;
        const float gate = s.pulsePhase < 0.5 ? 1.0f : 1.0f - depth;
        s.pulseGain += (gate - s.pulseGain) * glide;
        l[i] *= s.pulseGain;
        r[i] *= s.pulseGain;
    }
}

void ChannelEffects::equalize (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix)
{
    // Graves 120 Hz, medios 1 kHz, agudos 6 kHz, each -12 to +12 dB.
    if (p.a != s.lastA || p.b != s.lastB || p.c != s.lastC)
    {
        s.lastA = p.a; s.lastB = p.b; s.lastC = p.c;
        auto gain = [] (double v) { return (float) juce::Decibels::decibelsToGain ((v - 0.5) * 24.0); };
        const auto low = juce::IIRCoefficients::makeLowShelf (rate, 120.0, 0.707, gain (p.a));
        const auto mid = juce::IIRCoefficients::makePeakFilter (rate, 1000.0, 0.8, gain (p.b));
        const auto high = juce::IIRCoefficients::makeHighShelf (rate, 6000.0, 0.707, gain (p.c));
        s.filters[0].setCoefficients (low);  s.filters[1].setCoefficients (low);
        s.filters[2].setCoefficients (mid);  s.filters[3].setCoefficients (mid);
        s.filters[4].setCoefficients (high); s.filters[5].setCoefficients (high);
    }
    std::copy (l, l + n, wetL.begin());
    std::copy (r, r + n, wetR.begin());
    for (int k = 0; k < 6; k += 2)
    {
        s.filters[(size_t) k].processSamples (wetL.data(), n);
        s.filters[(size_t) k + 1].processSamples (wetR.data(), n);
    }
    blend (wetL.data(), wetR.data(), l, r, n, mix);
}

void ChannelEffects::compress (Slot& s, const gk::EffectSlot& p, float* l, float* r, int n, float mix)
{
    // Intensidad lowers the threshold and raises the ratio; Cantidad blends it with
    // the original (parallel compression).
    const float intensity = (float) juce::jlimit (0.0, 1.0, p.a);
    const float threshold = -4.0f - 30.0f * intensity;     // dB
    const float ratio = 1.5f + 6.5f * intensity;
    const float makeup = juce::Decibels::decibelsToGain (-threshold * (1.0f - 1.0f / ratio) * 0.5f);
    const float attack = std::exp (-1.0f / (float) (rate * 0.008));
    const float release = std::exp (-1.0f / (float) (rate * 0.15));
    for (int i = 0; i < n; ++i)
    {
        const float level = juce::jmax (std::abs (l[i]), std::abs (r[i]));
        s.envelope = level > s.envelope ? attack * s.envelope + (1.0f - attack) * level
                                        : release * s.envelope + (1.0f - release) * level;
        const float db = juce::Decibels::gainToDecibels (s.envelope + 1.0e-9f);
        const float over = db - threshold;
        const float reduction = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
        const float gain = juce::Decibels::decibelsToGain (-reduction) * makeup;
        wetL[(size_t) i] = l[i] * gain;
        wetR[(size_t) i] = r[i] * gain;
    }
    blend (wetL.data(), wetR.data(), l, r, n, mix);
}

void ChannelEffects::crush (Slot& s, float* l, float* r, int n, float mix)
{
    const int hold = juce::jmax (1, (int) (rate / 8000.0));
    const float steps = 32.0f; // about 6 bits
    for (int i = 0; i < n; ++i)
    {
        if (s.holdCount-- <= 0)
        {
            s.holdL = std::round (l[i] * steps) / steps;
            s.holdR = std::round (r[i] * steps) / steps;
            s.holdCount = hold - 1;
        }
        l[i] += (s.holdL - l[i]) * mix;
        r[i] += (s.holdR - r[i]) * mix;
    }
}
