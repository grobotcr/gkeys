#include "Engine.h"
#include "tsf.h"
#include "BinaryData.h"

Engine::Engine()
{
    inst = tsf_load_memory (BinaryData::GKeys_sf2, BinaryData::GKeys_sf2Size);
    if (inst == nullptr)
    {
        errorText = juce::String::fromUTF8 ("No se encontró el banco de sonidos.");
    }
    else
    {
        drone = tsf_copy (inst);
        tsf_channel_set_bank_preset (drone, 0, 0, 2);
    }

    auto saved = juce::XmlDocument::parse (gk::dataFolder().getChildFile ("audio.xml"));
    auto result = deviceManager.initialise (0, 2, saved.get(), true);
    if (result.isNotEmpty()) errorText = "Audio: " + result;
    deviceManager.addAudioCallback (this);
    deviceManager.addMidiInputDeviceCallback ({}, this);
    enableMidiInputs();
    startTimer (2000);
}

Engine::~Engine()
{
    stopTimer();
    saveDeviceState();
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
    if (drone != nullptr) tsf_close (drone);
    if (inst != nullptr) tsf_close (inst);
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

void Engine::timerCallback() { enableMidiInputs(); }

int Engine::midiInputCount() const { return juce::MidiInput::getAvailableDevices().size(); }

juce::String Engine::outputName() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getName();
    return "Sin salida de audio";
}

// MARK: - Song and levels

void Engine::applyLayers()
{
    if (inst == nullptr || ! hasSong) return;
    for (int i = 0; i < 8; ++i)
    {
        auto& layer = song.layers[(size_t) i];
        tsf_channel_set_volume (inst, i, layer.muted ? 0.0f : (float) layer.volume);
    }
}

void Engine::loadSong (const gk::Song& next)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    song = next;
    hasSong = true;
    if (inst == nullptr) return;
    // Notes already sounding keep their old preset; new notes use the new one.
    for (int i = 0; i < 8; ++i)
        tsf_channel_set_bank_preset (inst, i, 0, song.layers[(size_t) i].instrument);
    applyLayers();
}

void Engine::updateSong (const gk::Song& updated)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    bool presetsChanged = false;
    for (int i = 0; i < 8; ++i)
        presetsChanged = presetsChanged || song.layers[(size_t) i].instrument != updated.layers[(size_t) i].instrument;
    song = updated;
    hasSong = true;
    if (inst != nullptr && presetsChanged)
        for (int i = 0; i < 8; ++i)
            tsf_channel_set_bank_preset (inst, i, 0, song.layers[(size_t) i].instrument);
    applyLayers();
}

void Engine::setMaster (double v) { master = (float) v; }
void Engine::setPadLevel (double v) { padLevel = (float) v; }
void Engine::setReverb (double v) { reverbAmount = (float) juce::jlimit (0.0, 1.0, v); }
void Engine::setCutoff (double v) { cutoff = (float) juce::jlimit (500.0, 18000.0, v); }

void Engine::setDrone (int midiNote)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (drone == nullptr) return;
    if (droneNote >= 0)
        for (int offset : { 0, 7, 12 })
            tsf_channel_note_off (drone, 0, droneNote + offset);
    droneNote = midiNote;
    if (droneNote >= 0)
    {
        tsf_channel_note_on (drone, 0, droneNote, 82.0f / 127.0f);
        tsf_channel_note_on (drone, 0, droneNote + 7, 40.0f / 127.0f);
        tsf_channel_note_on (drone, 0, droneNote + 12, 53.0f / 127.0f);
    }
}

void Engine::panic()
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (inst != nullptr)
        for (int i = 0; i < 8; ++i)
        {
            tsf_channel_midi_control (inst, i, 64, 0);
            tsf_channel_sounds_off_all (inst, i);
        }
    if (drone != nullptr) tsf_channel_sounds_off_all (drone, 0);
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
    if (m.isController())
    {
        const int cc = m.getControllerNumber(), value = m.getControllerValue();
        if (cc == 64)
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            if (inst != nullptr)
                for (int i = 0; i < 8; ++i) tsf_channel_midi_control (inst, i, 64, value);
        }
        else if (cc != 0 && cc != 32 && cc != 120 && cc != 123)
        {
            juce::MessageManager::callAsync ([this, cc, value] { if (onControl) onControl (cc, value); });
        }
        return;
    }

    const juce::SpinLock::ScopedLockType sl (lock);
    if (inst == nullptr || ! hasSong) return;

    if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        for (int i = 0; i < 8; ++i)
        {
            auto& layer = song.layers[(size_t) i];
            if (layer.muted || layer.volume <= 0.0 || note < layer.lowKey || note > layer.highKey) continue;
            const int played = note + layer.transpose;
            if (played >= 0 && played <= 127)
                tsf_channel_note_on (inst, i, played, m.getFloatVelocity());
        }
    }
    else if (m.isNoteOff())
    {
        const int note = m.getNoteNumber();
        for (int i = 0; i < 8; ++i)
        {
            const int played = note + song.layers[(size_t) i].transpose;
            if (played >= 0 && played <= 127) tsf_channel_note_off (inst, i, played);
        }
    }
    else if (m.isPitchWheel())
    {
        for (int i = 0; i < 8; ++i) tsf_channel_set_pitchwheel (inst, i, m.getPitchWheelValue());
    }
    // Program changes never alter a live patch by accident.
}

// MARK: - Audio

void Engine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    sampleRate = device->getCurrentSampleRate();
    const int block = juce::jmax (512, device->getCurrentBufferSizeSamples());
    interleaved.assign ((size_t) block * 2, 0.0f);
    droneBuffer.assign ((size_t) block * 2, 0.0f);
    work.setSize (2, block);
    if (inst != nullptr)
    {
        tsf_set_output (inst, TSF_STEREO_INTERLEAVED, (int) sampleRate, -6.0f);
        tsf_set_max_voices (inst, 192);
    }
    if (drone != nullptr)
    {
        tsf_set_output (drone, TSF_STEREO_INTERLEAVED, (int) sampleRate, -6.0f);
        tsf_set_max_voices (drone, 16);
    }
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    lowL.reset();
    lowR.reset();
    appliedCutoff = appliedReverb = -1.0f;
}

void Engine::audioDeviceStopped() {}

void Engine::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs,
                                               int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOutputs; ++c)
        if (outputs[c] != nullptr) juce::FloatVectorOperations::clear (outputs[c], numSamples);
    if (inst == nullptr || numOutputs == 0) return;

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

    int done = 0;
    while (done < numSamples)
    {
        const int n = juce::jmin (numSamples - done, work.getNumSamples());
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            tsf_render_float (inst, interleaved.data(), n, 0);
            tsf_render_float (drone, droneBuffer.data(), n, 0);
        }
        auto* l = work.getWritePointer (0);
        auto* r = work.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            l[i] = interleaved[(size_t) i * 2];
            r[i] = interleaved[(size_t) i * 2 + 1];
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
            const float outL = (l[i] + droneBuffer[(size_t) i * 2] * pad) * gain;
            const float outR = (r[i] + droneBuffer[(size_t) i * 2 + 1] * pad) * gain;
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
}
