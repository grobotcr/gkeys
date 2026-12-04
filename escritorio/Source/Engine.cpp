#include "Engine.h"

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
            if ((*it)->isSilent()) { done.push_back (std::move (*it)); it = retired.erase (it); }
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
            auto& target = slot == 9 ? drone : slot == 10 ? drums : sources[(size_t) slot];
            old = std::move (target);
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
        juce::MessageManager::callAsync ([this, slot, gen, source, error, stillAlive]
        {
            if (stillAlive->load()) install (slot, gen, std::move (*source), error);
        });
    });
}

void Engine::install (int slot, int gen, std::unique_ptr<LayerSource> source, const juce::String& error)
{
    if (gen != generation[(size_t) slot]) return; // a newer request replaced this one
    if (slot == 10)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (drums != nullptr)
        {
            drums->allNotesOff (false);
            retired.push_back (std::move (drums));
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
            if (drone != nullptr)
            {
                drone->allNotesOff (false);
                retired.push_back (std::move (drone));
            }
            drone = std::move (source);
            if (droneNote >= 0) // keep the pad sounding on the new sound
            {
                const int base = droneNote + padShift * 12;
                drone->noteOn (juce::jlimit (0, 127, base), 82.0f / 127.0f);
                drone->noteOn (juce::jlimit (0, 127, base + 7), 40.0f / 127.0f);
                drone->noteOn (juce::jlimit (0, 127, base + 12), 53.0f / 127.0f);
            }
        }
        if (onStatusChanged) onStatusChanged();
        return;
    }
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (sources[(size_t) slot] != nullptr)
        {
            sources[(size_t) slot]->allNotesOff (false);
            retired.push_back (std::move (sources[(size_t) slot]));
        }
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
    if (pad != padShift && drone != nullptr && droneNote >= 0)
    {
        for (int offset : { 0, 7, 12 }) drone->noteOff (juce::jlimit (0, 127, droneNote + padShift * 12 + offset));
        const int base = droneNote + pad * 12;
        drone->noteOn (juce::jlimit (0, 127, base), 82.0f / 127.0f);
        drone->noteOn (juce::jlimit (0, 127, base + 7), 40.0f / 127.0f);
        drone->noteOn (juce::jlimit (0, 127, base + 12), 53.0f / 127.0f);
    }
    padShift = pad;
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
        song = next;
        hasSong = true;
    }
    for (int i = 0; i < 8; ++i) requestSound (i, next.layers[(size_t) i].sound);
}

void Engine::updateSong (const gk::Song& updated) { loadSong (updated); }

void Engine::setMaster (double v) { master = (float) v; }
void Engine::setPadLevel (double v) { padLevel = (float) v; }
void Engine::setReverb (double v) { reverbAmount = (float) juce::jlimit (0.0, 1.0, v); }
void Engine::setCutoff (double v) { cutoff = (float) juce::jlimit (500.0, 18000.0, v); }

void Engine::setDrone (int midiNote)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (drone == nullptr) return;
    if (droneNote >= 0)
        for (int offset : { 0, 7, 12 }) drone->noteOff (juce::jlimit (0, 127, droneNote + padShift * 12 + offset));
    droneNote = midiNote;
    if (droneNote >= 0)
    {
        const int base = droneNote + padShift * 12;
        drone->noteOn (juce::jlimit (0, 127, base), 82.0f / 127.0f);
        drone->noteOn (juce::jlimit (0, 127, base + 7), 40.0f / 127.0f);
        drone->noteOn (juce::jlimit (0, 127, base + 12), 53.0f / 127.0f);
    }
}

void Engine::panic()
{
    const juce::SpinLock::ScopedLockType sl (lock);
    for (auto& s : sources) if (s != nullptr) s->allNotesOff (true);
    for (auto& s : retired) s->allNotesOff (true);
    if (drone != nullptr) drone->allNotesOff (true);
    if (drums != nullptr) drums->allNotesOff (true);
    droneNote = -1;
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
            for (int i = 0; i < 8; ++i) if (sources[(size_t) i] != nullptr) sources[(size_t) i]->setSustain (value >= 64);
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
                        if (played >= 0 && played <= 127) source->noteOn (played, m.getFloatVelocity());
                    }
                }
                forward = true; // shown in the MIDI monitor
            }
            else if (hasSong)
            {
                for (int i = 0; i < 8; ++i)
                {
                    const int played = note + noteShift[(size_t) note] + song.layers[(size_t) i].transpose + soundShifts[(size_t) i] * 12;
                    if (played >= 0 && played <= 127 && sources[(size_t) i] != nullptr) sources[(size_t) i]->noteOff (played);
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
    insertWork.setSize (2, blockSize);
    for (auto& effect : insertReverbs) { effect.setSampleRate (sampleRate); effect.reset(); }
    for (auto& s : sources) if (s != nullptr) s->prepare (sampleRate, blockSize);
    for (auto& s : retired) s->prepare (sampleRate, blockSize);
    if (drone != nullptr) drone->prepare (sampleRate, blockSize);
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
            for (int i = 0; i < 8; ++i)
            {
                auto& s = sources[(size_t) i];
                if (s == nullptr) continue;
                const auto& layer = song.layers[(size_t) i];
                if (layer.insertReverb <= 0.0 || layer.muted)
                {
                    s->renderAdd (l, r, n, layer.muted ? 0.0f : (float) layer.volume);
                    continue;
                }
                insertWork.clear (0, n);
                auto* left = insertWork.getWritePointer (0);
                auto* right = insertWork.getWritePointer (1);
                s->renderAdd (left, right, n, 1.0f);
                juce::Reverb::Parameters parameters;
                parameters.wetLevel = (float) layer.insertReverb * 0.5f;
                parameters.dryLevel = 1.0f - parameters.wetLevel;
                auto& effect = insertReverbs[(size_t) i];
                effect.setParameters (parameters);
                effect.processStereo (left, right, n);
                juce::FloatVectorOperations::addWithMultiply (l, left, (float) layer.volume, n);
                juce::FloatVectorOperations::addWithMultiply (r, right, (float) layer.volume, n);
            }
            for (auto& s : retired) s->renderAdd (l, r, n, 1.0f);
            if (sources[8] != nullptr) sources[8]->renderAdd (l, r, n, 0.8f);
            if (drums != nullptr) drums->renderAdd (l, r, n, drumLevel.load());
            if (drone != nullptr) drone->renderAdd (dl, dr, n, 1.0f);
        }
        if (appliedCutoff < 17999.0f)
        {
            lowL.processSamples (l, n);
            lowR.processSamples (r, n);
        }
        reverb.processStereo (l, r, n);

        const float pad = padLevel.load(), gain = master.load();
        for (int i = 0; i < n; ++i)
        {
            const float outL = (l[i] + dl[i] * pad) * gain;
            const float outR = (r[i] + dr[i] * pad) * gain;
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
