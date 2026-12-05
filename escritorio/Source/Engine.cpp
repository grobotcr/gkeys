#include "Engine.h"
#include <algorithm>

Engine::Engine()
{
    auto saved = juce::XmlDocument::parse (gk::dataFolder().getChildFile ("audio.xml"));
    auto result = deviceManager.initialise (0, 2, saved.get(), true);
    if (result.isNotEmpty()) errorText = "Audio: " + result;
    deviceManager.addAudioCallback (this);
    deviceManager.addMidiInputDeviceCallback ({}, this);
    enableMidiInputs();
    startTimer (500);
}

Engine::~Engine()
{
    alive->store (false);
    stopTimer();
    loader.removeAllJobs (true, 4000);
    saveDeviceState();
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
}

void Engine::saveDeviceState()
{
    if (auto xml = deviceManager.createStateXml())
        xml->writeTo (gk::dataFolder().getChildFile ("audio.xml"));
}

void Engine::enableMidiInputs()
{
    for (auto& device : juce::MidiInput::getAvailableDevices())
        if (! deviceManager.isMidiInputDeviceEnabled (device.identifier))
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);
}

void Engine::timerCallback()
{
    static int ticks = 0;
    if (++ticks % 4 == 0) enableMidiInputs();

    // Free sources that finished their release tails, outside the audio lock.
    std::vector<std::unique_ptr<LayerSource>> done;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto it = retired.begin(); it != retired.end();)
        {
            if (it->source->isSilent()) { done.push_back (std::move (it->source)); it = retired.erase (it); }
            else ++it;
        }
    }
}

int Engine::midiInputCount() const { return juce::MidiInput::getAvailableDevices().size(); }

juce::String Engine::outputName() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getName();
    return "Sin salida de audio";
}

float Engine::cpuPercent() const { return (float) deviceManager.getCpuUsage() * 100.0f; }

// MARK: - Loading sounds

void Engine::requestSound (int slot, const gk::SoundRef& ref)
{
    if (slot < 8 && requested[(size_t) slot] == ref && (sources[(size_t) slot] != nullptr || status[(size_t) slot] == "loading"))
        return;
    if ((slot == 9 || slot == 10) && requested[(size_t) slot] == ref) return;
    requested[(size_t) slot] = ref;
    const int gen = ++generation[(size_t) slot];
    if (ref.kind.isEmpty()) // no sound: the slot stays silent
    {
        std::unique_ptr<LayerSource> old;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            if (slot == 9)
            {
                for (int v = 0; v < 2; ++v) { pads[(size_t) v].base = -1; pads[(size_t) v].gain = 0.0f; }
                old = std::move (pads[0].source);
                if (pads[1].source != nullptr) retire (std::move (pads[1].source), -1, true);
            }
            else
            {
                auto& target = slot == 10 ? drums : sources[(size_t) slot];
                old = std::move (target);
            }
        }
        if (slot < 8) status[(size_t) slot] = {};
        if (slot == 9) padState = {};
        if (onStatusChanged) onStatusChanged();
        return;
    }
    if (slot < 8) status[(size_t) slot] = "loading";
    if (slot == 9) padState = "loading";
    if (onStatusChanged) onStatusChanged();

    const double rate = sampleRate;
    const int block = blockSize;
    auto stillAlive = alive;
    loader.addJob ([this, slot, gen, ref, rate, block, stillAlive]
    {
        juce::String error;
        auto source = std::make_shared<std::unique_ptr<LayerSource>> (sources::create (ref, error));
        if (*source != nullptr) (*source)->prepare (rate, block);
        auto second = std::make_shared<std::unique_ptr<LayerSource>>();
        if (slot == 9 && *source != nullptr)
        {
            juce::String ignored;
            *second = sources::create (ref, ignored);
            if (*second != nullptr) (*second)->prepare (rate, block);
        }
        juce::MessageManager::callAsync ([this, slot, gen, source, second, error, stillAlive]
        {
            if (stillAlive->load()) install (slot, gen, std::move (*source), error, std::move (*second));
        });
    });
}

void Engine::install (int slot, int gen, std::unique_ptr<LayerSource> source, const juce::String& error,
                      std::unique_ptr<LayerSource> secondPad)
{
    if (gen != generation[(size_t) slot]) return; // a newer request replaced this one
    if (slot == 10)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (drums != nullptr)
        {
            drums->allNotesOff (false);
            retire (std::move (drums), -1, true);
        }
        drums = std::move (source);
        return;
    }
    if (slot == 9)
    {
        padState = source != nullptr ? juce::String() : error;
        if (source != nullptr)
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            for (int v = 0; v < 2; ++v)
            {
                auto& voice = pads[(size_t) v];
                if (voice.source != nullptr)
                {
                    voice.source->allNotesOff (false);
                    retire (std::move (voice.source), -1, true);
                }
                voice.base = -1;
                voice.gain = 0.0f;
                voice.progress = 1.0f;
            }
            pads[0].source = std::move (source);
            pads[1].source = std::move (secondPad);
            padVoice = 0;
            if (droneNote >= 0) startPad (0, droneNote, false); // keep the pad sounding on the new sound
        }
        if (onStatusChanged) onStatusChanged();
        return;
    }
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (sources[(size_t) slot] != nullptr)
            retire (std::move (sources[(size_t) slot]), slot < 8 ? slot : -1, slot >= 8);
        sources[(size_t) slot] = std::move (source);
    }
    if (slot < 8) status[(size_t) slot] = sources[(size_t) slot] != nullptr ? juce::String() : error;
    if (slot == 8 && sources[8] != nullptr)
    {
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            for (int note : { 60, 64, 67 }) sources[8]->noteOn (note, 0.7f);
        }
        juce::Timer::callAfterDelay (1400, [this]
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            if (sources[8] != nullptr) sources[8]->allNotesOff (false);
        });
    }
    if (onStatusChanged) onStatusChanged();
}

void Engine::setPadSound (const gk::SoundRef& ref) { requestSound (9, ref); }

void Engine::setDrumSound (const gk::SoundRef& ref)
{
    if (ref.kind.isEmpty())
    {
        requested[10] = ref;
        ++generation[10];
        std::unique_ptr<LayerSource> old;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            old = std::move (drums);
        }
        return;
    }
    requestSound (10, ref);
}

void Engine::setDrumVolume (double v) { drumLevel = (float) v; }

void Engine::setRouting (std::set<int> notes, bool isLearning, int keyboard, int drum)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    boundNotes = std::move (notes);
    learning = isLearning;
    keyboardChannel = keyboard;
    drumChannel = drum;
}

void Engine::setSoundShifts (std::array<int, 8> layers, int pad, int drum)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    soundShifts = layers;
    drumShift = drum;
    const bool changed = pad != padShift;
    padShift = pad;
    if (changed && droneNote >= 0)
    {
        fadePad (padVoice, 0.0f, 2.6, true);
        padVoice = 1 - padVoice;
        stopPad (padVoice);
        startPad (padVoice, droneNote, true);
    }
}

void Engine::post (const juce::String& kind, int channel, int number, int value)
{
    gk::MidiEventInfo e { kind, channel, number, value };
    auto stillAlive = alive;
    juce::MessageManager::callAsync ([this, e, stillAlive] { if (stillAlive->load() && onEvent) onEvent (e); });
}

void Engine::auditionSound (const gk::SoundRef& ref)
{
    requestSound (8, ref);
}

// MARK: - Song and levels

void Engine::loadSong (const gk::Song& next)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (song.id != next.id) stopMidiEffects();
        song = next;
        hasSong = true;
    }
    for (int i = 0; i < 8; ++i) requestSound (i, next.layers[(size_t) i].sound);
}

void Engine::updateSong (const gk::Song& updated) { loadSong (updated); }

void Engine::setMaster (double v) { master = (float) v; }
void Engine::setPadLevel (double v) { padLevel = (float) v; }

void Engine::loadFx (int pad, const juce::File& file)
{
    auto alive = this->alive;
    loader.addJob ([this, pad, file, alive]
    {
        std::shared_ptr<juce::AudioBuffer<float>> sample;
        double rate = 44100.0;
        if (file.existsAsFile())
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (file) })
            {
                const int length = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600));
                sample = std::make_shared<juce::AudioBuffer<float>> (2, juce::jmax (1, length));
                reader->read (sample.get(), 0, length, 0, true, true);
                if (reader->numChannels == 1) sample->copyFrom (1, 0, *sample, 0, 0, length);
                rate = reader->sampleRate;
            }
        }
        juce::MessageManager::callAsync ([this, pad, sample, rate, alive]
        {
            if (! alive->load()) return;
            std::shared_ptr<juce::AudioBuffer<float>> old;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                auto& v = fx[(size_t) pad];
                old = std::move (v.sample);
                v.sample = sample;
                v.sampleRate = rate;
                v.position = -1.0;
            }
            fxPlayingFlags[(size_t) pad] = false;
            if (onFxChanged) onFxChanged();
        });
    });
}

void Engine::playFx (int pad, bool loops)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        auto& v = fx[(size_t) pad];
        if (v.sample == nullptr) return;
        v.position = 0.0;
        v.loops = loops;
        v.fade = 1.0f;
        v.fadeStep = 0.0f;
    }
    fxPlayingFlags[(size_t) pad] = true;
    if (onFxChanged) onFxChanged();
}

void Engine::stopFx (int pad, double fadeSeconds)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    auto& v = fx[(size_t) pad];
    if (v.position >= 0.0) v.fadeStep = (float) (1.0 / juce::jmax (1.0, fadeSeconds * sampleRate));
}

void Engine::setFxPadVolume (int pad, double value)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    fx[(size_t) pad].volume = (float) value;
}
void Engine::setReverb (double v) { reverbAmount = (float) juce::jlimit (0.0, 1.0, v); }
void Engine::setCutoff (double v) { cutoff = (float) juce::jlimit (500.0, 18000.0, v); }

void Engine::setDrone (int midiNote)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (midiNote == droneNote) return;
    // The sounding key fades out while the new one fades in on the other voice.
    if (droneNote >= 0) fadePad (padVoice, 0.0f, 2.6, true);
    droneNote = midiNote;
    if (droneNote >= 0)
    {
        padVoice = 1 - padVoice;
        stopPad (padVoice);
        startPad (padVoice, droneNote, true);
    }
}

void Engine::envelopeNoteOn (int layer)
{
    auto& e = envelopes[(size_t) layer];
    if (e.held == 0 || e.stage == 4 || e.stage == 0)
    {
        flushPending (layer);   // notes still releasing are let go now
        e.stage = 1;            // attack, from the current level
    }
    ++e.held;
}

void Engine::envelopeNoteOff (int layer)
{
    auto& e = envelopes[(size_t) layer];
    e.held = juce::jmax (0, e.held - 1);
    const bool pedal = sustainDown && ! song.layers[(size_t) layer].noPedal;
    if (e.held == 0 && ! pedal) e.stage = 4;
}

void Engine::flushPending (int layer)
{
    auto& e = envelopes[(size_t) layer];
    auto& source = sources[(size_t) layer];
    for (int n = 0; n < 128; ++n)
        if (e.pending[(size_t) n])
        {
            e.pending[(size_t) n] = false;
            if (source != nullptr) source->noteOff (n);
        }
}

void Engine::renderEnvelope (int layer, float* l, float* r, int n)
{
    const auto& lp = song.layers[(size_t) layer];
    auto& e = envelopes[(size_t) layer];
    if (! lp.envelopeOn)
    {
        if (e.stage != 0) { flushPending (layer); e = Envelope(); }
        return;
    }
    const double attack = gk::envelopeSeconds (lp.attack, 0.002, 4.0);
    const double decay = gk::envelopeSeconds (lp.decay, 0.01, 4.0);
    const double release = gk::envelopeSeconds (lp.release, 0.02, 6.0);
    const float sustain = (float) lp.sustain;
    const float attackStep = (float) (1.0 / (attack * sampleRate));
    const float decayRate = (float) (1.0 - std::exp (-1.0 / (decay * sampleRate * 0.25)));
    const float releaseRate = (float) (1.0 - std::exp (-1.0 / (release * sampleRate * 0.25)));
    for (int i = 0; i < n; ++i)
    {
        switch (e.stage)
        {
            case 1:
                e.gain += attackStep;
                if (e.gain >= 1.0f) { e.gain = 1.0f; e.stage = 2; e.holdLeft = lp.hold * 2.0 * sampleRate; }
                break;
            case 2:
                if (--e.holdLeft <= 0.0) e.stage = 3;
                break;
            case 3:
                e.gain += (sustain - e.gain) * decayRate;
                break;
            case 4:
                e.gain -= e.gain * releaseRate;
                if (e.gain < 0.0005f) { e.gain = 0.0f; e.stage = 0; flushPending (layer); }
                break;
            default:
                e.gain = 0.0f;
                break;
        }
        l[i] *= e.gain;
        r[i] *= e.gain;
    }
}

void Engine::retire (std::unique_ptr<LayerSource> source, int layer, bool release)
{
    // Called with the lock held.
    if (source == nullptr) return;
    if (release) source->allNotesOff (false);
    if (layer >= 0)
    {
        // Notes waiting for the envelope to release are let go on the old sound.
        auto& e = envelopes[(size_t) layer];
        for (int n = 0; n < 128; ++n)
            if (e.pending[(size_t) n]) { e.pending[(size_t) n] = false; source->noteOff (n); }
    }
    retired.push_back ({ std::move (source), layer, layer >= 0 ? renderedGain[(size_t) layer] : 1.0f });
}

void Engine::startPad (int v, int key, bool fade)
{
    auto& voice = pads[(size_t) v];
    if (voice.source == nullptr) return;
    voice.base = key + padShift * 12;
    voice.source->noteOn (juce::jlimit (0, 127, voice.base), 82.0f / 127.0f);
    voice.source->noteOn (juce::jlimit (0, 127, voice.base + 7), 40.0f / 127.0f);
    voice.source->noteOn (juce::jlimit (0, 127, voice.base + 12), 53.0f / 127.0f);
    voice.stopWhenSilent = false;
    if (fade) fadePad (v, 1.0f, 1.4, false);
    else { voice.gain = voice.to = 1.0f; voice.progress = 1.0f; }
}

void Engine::stopPad (int v)
{
    auto& voice = pads[(size_t) v];
    if (voice.source != nullptr && voice.base >= 0)
        for (int offset : { 0, 7, 12 }) voice.source->noteOff (juce::jlimit (0, 127, voice.base + offset));
    voice.base = -1;
    voice.gain = voice.to = 0.0f;
    voice.progress = 1.0f;
    voice.stopWhenSilent = false;
}

void Engine::fadePad (int v, float target, double seconds, bool stopAfter)
{
    auto& voice = pads[(size_t) v];
    voice.from = voice.gain;
    voice.to = target;
    voice.progress = 0.0f;
    voice.step = (float) (1.0 / juce::jmax (1.0, seconds * sampleRate));
    voice.stopWhenSilent = stopAfter;
}

void Engine::panic()
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto& e : envelopes) e = Envelope();
    }
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto& v : fx) v.position = -1.0;
    }
    for (auto& f : fxPlayingFlags) f = false;
    const juce::SpinLock::ScopedLockType sl (lock);
    for (auto& s : sources) if (s != nullptr) s->allNotesOff (true);
    for (auto& s : retired) s.source->allNotesOff (true);
    for (int v = 0; v < 2; ++v)
    {
        if (pads[(size_t) v].source != nullptr) pads[(size_t) v].source->allNotesOff (true);
        pads[(size_t) v].base = -1;
        pads[(size_t) v].gain = pads[(size_t) v].to = 0.0f;
        pads[(size_t) v].progress = 1.0f;
    }
    if (drums != nullptr) drums->allNotesOff (true);
    droneNote = -1;
    stopMidiEffects();
    for (auto& layer : soundingCount) layer.fill (0);
}

// MARK: - MIDI effects

int Engine::expand (int played, int note, int effect, std::array<int, 3>& out) const
{
    int count = 0;
    auto add = [&] (int n) { if (n >= 0 && n <= 127 && count < 3) out[(size_t) count++] = n; };
    add (played);
    if (effect == gk::midiOctaveUp) add (played + 12);
    else if (effect == gk::midiOctaveDown) add (played - 12);
    else if (effect == gk::midiEasyChord)
    {
        // A triad that belongs to the song's key (major scale); outside it, a major triad.
        static const int scale[7] = { 0, 2, 4, 5, 7, 9, 11 };
        const int degree = ((note - song.key) % 12 + 12) % 12;
        int index = -1;
        for (int k = 0; k < 7; ++k) if (scale[k] == degree) index = k;
        if (index >= 0)
        {
            add (played + (scale[(index + 2) % 7] - degree + 12) % 12);
            add (played + (scale[(index + 4) % 7] - degree + 12) % 12);
        }
        else
        {
            add (played + 4);
            add (played + 7);
        }
    }
    return count;
}

void Engine::arpPress (int layer, int note, int played, float velocity)
{
    auto& a = arps[(size_t) layer];
    a.fromInput[(size_t) note] = played;
    bool present = false;
    for (int k = 0; k < a.count; ++k) present = present || a.held[(size_t) k] == played;
    if (! present && a.count < (int) a.held.size()) a.held[(size_t) a.count++] = played;
    a.velocity = velocity;
    if (a.count == 1) { a.step = 0; a.untilNext = 0.0; } // the first note sounds right away
}

void Engine::arpRelease (int layer, int note)
{
    auto& a = arps[(size_t) layer];
    const int played = a.fromInput[(size_t) note];
    if (played < 0) return;
    a.fromInput[(size_t) note] = -1;
    for (int k = 0; k < 128; ++k) if (a.fromInput[(size_t) k] == played) return; // still held by another key
    int kept = 0;
    for (int k = 0; k < a.count; ++k) if (a.held[(size_t) k] != played) a.held[(size_t) kept++] = a.held[(size_t) k];
    a.count = kept;
    if (a.count == 0 && a.playing >= 0)
    {
        if (sources[(size_t) layer] != nullptr) sources[(size_t) layer]->noteOff (a.playing);
        a.playing = -1;
    }
}

void Engine::arpAdvance (int samples)
{
    static const double beats[4] = { 1.0, 0.5, 1.0 / 3.0, 0.25 }; // 1/4, 1/8, 1/8 T, 1/16
    for (int layer = 0; layer < 8; ++layer)
    {
        auto& a = arps[(size_t) layer];
        if (a.count == 0) continue;
        const double stepSamples = sampleRate * 60.0 / juce::jlimit (40, 220, song.tempo)
                                   * beats[juce::jlimit (0, 3, song.layers[(size_t) layer].midiEffect.rate)];
        a.untilNext -= samples;
        if (a.untilNext > 0.0) continue;
        a.untilNext += stepSamples;
        if (a.untilNext < 0.0) a.untilNext = stepSamples;
        // Up through the held notes, then the same an octave higher.
        std::array<int, 16> sorted = a.held;
        std::sort (sorted.begin(), sorted.begin() + a.count);
        int pattern[32];
        int length = 0;
        for (int k = 0; k < a.count; ++k) pattern[length++] = sorted[(size_t) k];
        for (int k = 0; k < a.count; ++k) if (sorted[(size_t) k] + 12 <= 127) pattern[length++] = sorted[(size_t) k] + 12;
        const int next = pattern[a.step % length];
        ++a.step;
        auto& source = sources[(size_t) layer];
        if (source == nullptr) continue;
        if (a.playing >= 0) source->noteOff (a.playing);
        source->noteOn (next, a.velocity);
        a.playing = next;
    }
}

void Engine::stopMidiEffects()
{
    for (int layer = 0; layer < 8; ++layer)
    {
        auto& a = arps[(size_t) layer];
        if (a.playing >= 0 && sources[(size_t) layer] != nullptr) sources[(size_t) layer]->noteOff (a.playing);
        a = Arpeggio();
    }
}

void Engine::previewNote (int note)
{
    handle (juce::MidiMessage::noteOn (1, note, (juce::uint8) 96));
    juce::Timer::callAfterDelay (450, [this, note] { handle (juce::MidiMessage::noteOff (1, note)); });
}

// MARK: - MIDI

void Engine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) { handle (m); }

void Engine::handle (const juce::MidiMessage& m)
{
    const int ch = juce::jlimit (0, 15, m.getChannel() - 1);
    if (m.isController())
    {
        const int cc = m.getControllerNumber(), value = m.getControllerValue();
        if (cc == 64)
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            const bool down = value >= 64;
            sustainDown = down;
            for (int i = 0; i < 8; ++i)
            {
                // "Sin pedal" channels ignore it.
                const bool ignore = hasSong && song.layers[(size_t) i].noPedal;
                if (sources[(size_t) i] != nullptr) sources[(size_t) i]->setSustain (down && ! ignore);
                if (! down && hasSong && song.layers[(size_t) i].envelopeOn && envelopes[(size_t) i].held == 0
                    && envelopes[(size_t) i].stage != 0 && envelopes[(size_t) i].stage != 4)
                    envelopes[(size_t) i].stage = 4;
            }
            for (auto& old : retired) if (old.layer >= 0) old.source->setSustain (down);
        }
        else if (cc != 0 && cc != 32 && cc != 120 && cc != 123)
        {
            post ("cc", ch, cc, value);
        }
        return;
    }

    if (m.isNoteOn() || m.isNoteOff())
    {
        const int note = m.getNoteNumber();
        const bool on = m.isNoteOn();
        const int velocity = on ? juce::jmax (1, (int) m.getVelocity()) : 0;
        bool forward = false;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            if (learning || boundNotes.count (ch * 128 + note) > 0 || boundNotes.count (16 * 128 + note) > 0)
            {
                forward = true; // an assigned control: it does not play
            }
            else if (ch == drumChannel)
            {
                // Percussion pads never play the piano.
                if (drums != nullptr)
                {
                    const int played = juce::jlimit (0, 127, note + drumShift * 12);
                    if (on) drums->noteOn (played, m.getFloatVelocity());
                    else drums->noteOff (played);
                }
                forward = on;
            }
            else if (on)
            {
                if ((keyboardChannel < 0 || keyboardChannel == ch) && hasSong)
                {
                    noteShift[(size_t) note] = song.octave * 12 + song.transpose;
                    for (int i = 0; i < 8; ++i)
                    {
                        auto& layer = song.layers[(size_t) i];
                        auto& source = sources[(size_t) i];
                        if (source == nullptr || layer.muted || layer.volume <= 0.0 || note < layer.lowKey || note > layer.highKey) continue;
                        const int played = note + noteShift[(size_t) note] + layer.transpose + soundShifts[(size_t) i] * 12;
                        const int effect = layer.midiEffect.on ? layer.midiEffect.type : gk::midiNone;
                        if (effect == gk::midiArpeggiator)
                        {
                            if (played >= 0 && played <= 127) arpPress (i, note, played, m.getFloatVelocity());
                            continue;
                        }
                        auto& count = soundingCount[(size_t) i][(size_t) note];
                        auto& notes = soundingNotes[(size_t) i][(size_t) note];
                        for (int k = 0; k < count; ++k)
                        {
                            source->noteOff (notes[(size_t) k]);
                            for (auto& old : retired) if (old.layer == i) old.source->noteOff (notes[(size_t) k]);
                        }
                        if (layer.mono)
                        {
                            // One note at a time: the new key replaces the others.
                            for (int other = 0; other < 128; ++other)
                            {
                                auto& c = soundingCount[(size_t) i][(size_t) other];
                                if (other == note || c == 0) continue;
                                for (int k = 0; k < c; ++k) source->noteOff (soundingNotes[(size_t) i][(size_t) other][(size_t) k]);
                                c = 0;
                                if (layer.envelopeOn) envelopes[(size_t) i].held = juce::jmax (0, envelopes[(size_t) i].held - 1);
                            }
                            flushPending (i);
                        }
                        if (layer.envelopeOn) envelopeNoteOn (i);
                        // Touch sensitivity: 0 plays every note at the same level.
                        const float velocity = (float) (layer.touch * m.getFloatVelocity() + (1.0 - layer.touch) * 0.8);
                        count = expand (played, note, effect, notes);
                        for (int k = 0; k < count; ++k) source->noteOn (notes[(size_t) k], velocity);
                    }
                }
                forward = true; // shown in the MIDI monitor
            }
            else if (hasSong)
            {
                for (int i = 0; i < 8; ++i)
                {
                    arpRelease (i, note);
                    auto& source = sources[(size_t) i];
                    auto& count = soundingCount[(size_t) i][(size_t) note];
                    if (count > 0)
                    {
                        const bool envelope = song.layers[(size_t) i].envelopeOn && source != nullptr;
                        for (int k = 0; k < count; ++k)
                        {
                            const int played = soundingNotes[(size_t) i][(size_t) note][(size_t) k];
                            // With an envelope the note waits for the release to end.
                            if (envelope) envelopes[(size_t) i].pending[(size_t) played] = true;
                            else if (source != nullptr) source->noteOff (played);
                            for (auto& old : retired) if (old.layer == i) old.source->noteOff (played);
                        }
                        count = 0;
                        if (envelope) envelopeNoteOff (i);
                        continue;
                    }
                    const int played = note + noteShift[(size_t) note] + song.layers[(size_t) i].transpose + soundShifts[(size_t) i] * 12;
                    if (played >= 0 && played <= 127 && source != nullptr) source->noteOff (played);
                }
            }
        }
        if (forward) post ("note", ch, note, velocity);
        return;
    }

    if (m.isPitchWheel())
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (int i = 0; i < 8; ++i)
            if (sources[(size_t) i] != nullptr) sources[(size_t) i]->setPitchBend (m.getPitchWheelValue());
    }
    // Program changes never alter a live patch by accident.
}

// MARK: - Audio

void Engine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    sampleRate = device->getCurrentSampleRate();
    blockSize = juce::jmax (512, device->getCurrentBufferSizeSamples());
    work.setSize (2, blockSize);
    droneWork.setSize (2, blockSize);
    fxWork.setSize (2, blockSize);
    padWork.setSize (2, blockSize);
    layerWork.setSize (2, blockSize);
    for (auto& e : effects) e.prepare (sampleRate, blockSize);
    for (auto& s : sources) if (s != nullptr) s->prepare (sampleRate, blockSize);
    for (auto& s : retired) s.source->prepare (sampleRate, blockSize);
    for (auto& voice : pads) if (voice.source != nullptr) voice.source->prepare (sampleRate, blockSize);
    if (drums != nullptr) drums->prepare (sampleRate, blockSize);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    lowL.reset();
    lowR.reset();
    appliedCutoff = appliedReverb = -1.0f;
}

void Engine::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs,
                                               int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOutputs; ++c)
        if (outputs[c] != nullptr) juce::FloatVectorOperations::clear (outputs[c], numSamples);
    if (numOutputs == 0) return;

    const float cut = cutoff.load();
    if (cut != appliedCutoff)
    {
        auto coeffs = juce::IIRCoefficients::makeLowPass (sampleRate, juce::jmin ((double) cut, sampleRate * 0.45));
        lowL.setCoefficients (coeffs);
        lowR.setCoefficients (coeffs);
        appliedCutoff = cut;
    }
    const float rv = reverbAmount.load();
    if (rv != appliedReverb)
    {
        juce::Reverb::Parameters p;
        p.roomSize = 0.72f;
        p.damping = 0.45f;
        p.width = 1.0f;
        p.wetLevel = rv * 0.55f;
        p.dryLevel = 1.0f - rv * 0.45f;
        reverb.setParameters (p);
        appliedReverb = rv;
    }

    float peak = 0.0f;
    int done = 0;
    while (done < numSamples)
    {
        const int n = juce::jmin (numSamples - done, work.getNumSamples());
        auto* l = work.getWritePointer (0);
        auto* r = work.getWritePointer (1);
        auto* dl = droneWork.getWritePointer (0);
        auto* dr = droneWork.getWritePointer (1);
        juce::FloatVectorOperations::clear (l, n);
        juce::FloatVectorOperations::clear (r, n);
        juce::FloatVectorOperations::clear (dl, n);
        juce::FloatVectorOperations::clear (dr, n);
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            arpAdvance (n);
            for (int i = 0; i < 8; ++i)
            {
                auto& s = sources[(size_t) i];
                const auto& layer = song.layers[(size_t) i];
                const float gain = layer.muted ? 0.0f : (float) layer.volume;
                auto& fx = effects[(size_t) i];
                bool any = s != nullptr;
                for (auto& old : retired) any = any || old.layer == i;
                if (! any && ! fx.active (layer.effects)) continue;
                layerWork.clear (0, n);
                auto* left = layerWork.getWritePointer (0);
                auto* right = layerWork.getWritePointer (1);
                renderedGain[(size_t) i] = gain;
                if (s != nullptr) s->renderAdd (left, right, n, gain);
                renderEnvelope (i, left, right, n);
                // A replaced sound keeps the level it had, so held notes don't jump.
                for (auto& old : retired)
                    if (old.layer == i) old.source->renderAdd (left, right, n, old.gain);
                fx.process (left, right, n, layer.effects, song.tempo);
                juce::FloatVectorOperations::add (l, left, n);
                juce::FloatVectorOperations::add (r, right, n);
            }
            for (auto& s : retired) if (s.layer < 0) s.source->renderAdd (l, r, n, 1.0f);
            if (sources[8] != nullptr) sources[8]->renderAdd (l, r, n, 0.8f);
            if (drums != nullptr) drums->renderAdd (l, r, n, drumLevel.load());
            for (int v = 0; v < 2; ++v)
            {
                auto& voice = pads[(size_t) v];
                if (voice.source == nullptr) continue;
                padWork.clear (0, n);
                auto* pl = padWork.getWritePointer (0);
                auto* pr = padWork.getWritePointer (1);
                voice.source->renderAdd (pl, pr, n, 1.0f);
                for (int k = 0; k < n; ++k)
                {
                    if (voice.progress < 1.0f)
                    {
                        voice.progress = juce::jmin (1.0f, voice.progress + voice.step);
                        const float curve = 0.5f - 0.5f * std::cos (voice.progress * juce::MathConstants<float>::pi);
                        voice.gain = voice.from + (voice.to - voice.from) * curve;
                    }
                    dl[k] += pl[k] * voice.gain;
                    dr[k] += pr[k] * voice.gain;
                }
                if (voice.stopWhenSilent && voice.progress >= 1.0f && voice.to <= 0.0f) stopPad (v);
            }
        }
        if (appliedCutoff < 17999.0f)
        {
            lowL.processSamples (l, n);
            lowR.processSamples (r, n);
        }
        reverb.processStereo (l, r, n);

        // Sound-effect pads, after the room reverb so they sound as recorded.
        fxWork.clear (0, n);
        auto* fl = fxWork.getWritePointer (0);
        auto* fr = fxWork.getWritePointer (1);
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            for (size_t p = 0; p < fx.size(); ++p)
            {
                auto& v = fx[p];
                if (v.position < 0.0 || v.sample == nullptr) continue;
                const auto& buf = *v.sample;
                const int length = buf.getNumSamples();
                const float* sl0 = buf.getReadPointer (0);
                const float* sr0 = buf.getReadPointer (1);
                const double step = v.sampleRate / sampleRate;
                for (int k = 0; k < n; ++k)
                {
                    int index = (int) v.position;
                    if (index >= length - 1)
                    {
                        if (! v.loops) { v.position = -1.0; break; }
                        v.position -= (double) (length - 1);
                        index = (int) v.position;
                    }
                    const float t = (float) (v.position - index);
                    const float g = v.volume * v.fade;
                    fl[k] += (sl0[index] + (sl0[index + 1] - sl0[index]) * t) * g;
                    fr[k] += (sr0[index] + (sr0[index + 1] - sr0[index]) * t) * g;
                    v.position += step;
                    if (v.fadeStep > 0.0f)
                    {
                        v.fade -= v.fadeStep;
                        if (v.fade <= 0.0f) { v.position = -1.0; break; }
                    }
                }
                if (v.position < 0.0) fxPlayingFlags[p] = false; // the window notices on its timer
            }
        }

        const float pad = padLevel.load(), gain = master.load(), fxGain = fxLevel.load();
        for (int i = 0; i < n; ++i)
        {
            const float outL = (l[i] + dl[i] * pad + fl[i] * fxGain) * gain;
            const float outR = (r[i] + dr[i] * pad + fr[i] * fxGain) * gain;
            peak = juce::jmax (peak, std::abs (outL), std::abs (outR));
            if (numOutputs == 1)
            {
                if (outputs[0] != nullptr) outputs[0][done + i] = 0.5f * (outL + outR);
            }
            else
            {
                if (outputs[0] != nullptr) outputs[0][done + i] = outL;
                if (outputs[1] != nullptr) outputs[1][done + i] = outR;
            }
        }
        done += n;
    }
    meter = juce::jmax (peak, meter.load() * 0.85f);
}
