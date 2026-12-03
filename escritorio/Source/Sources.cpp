#include "Sources.h"
#include "tsf.h"
#include "BinaryData.h"
#include <algorithm>
#include <array>
#include <limits>
#include <cmath>
#include <map>
#include <set>

namespace
{
// MARK: - SF2 (TinySoundFont)

juce::CriticalSection sf2Lock;
std::map<juce::String, tsf*> sf2Masters; // kept for the life of the app; copies share their samples

tsf* masterFor (const gk::SoundRef& ref, juce::String& error)
{
    const juce::String key = ref.kind == "builtin" ? juce::String ("builtin") : ref.path;
    const juce::ScopedLock sl (sf2Lock);
    if (auto it = sf2Masters.find (key); it != sf2Masters.end()) return it->second;

    tsf* f = nullptr;
    if (ref.kind == "builtin")
    {
        f = tsf_load_memory (BinaryData::GKeys_sf2, BinaryData::GKeys_sf2Size);
    }
    else
    {
        juce::File file (ref.path);
        if (! file.existsAsFile()) { error = juce::String::fromUTF8 ("No se encontró el archivo ") + file.getFileName(); return nullptr; }
        f = tsf_load_filename (file.getFullPathName().toRawUTF8());
    }
    if (f == nullptr) { error = juce::String::fromUTF8 ("No se pudo leer el banco SF2."); return nullptr; }
    sf2Masters[key] = f;
    return f;
}

class Sf2Source : public LayerSource
{
public:
    Sf2Source (tsf* master, int bank, int program) : f (tsf_copy (master))
    {
        int index = tsf_get_presetindex (f, bank, program);
        if (index < 0) index = 0;
        tsf_channel_set_presetindex (f, 0, index);
    }
    ~Sf2Source() override { tsf_close (f); }

    void prepare (double sampleRate, int maxBlock) override
    {
        tsf_set_output (f, TSF_STEREO_INTERLEAVED, (int) sampleRate, -6.0f);
        tsf_set_max_voices (f, 128);
        buffer.assign ((size_t) juce::jmax (256, maxBlock) * 2, 0.0f);
    }
    void noteOn (int note, float velocity) override { tsf_channel_note_on (f, 0, note, velocity); }
    void noteOff (int note) override { tsf_channel_note_off (f, 0, note); }
    void setSustain (bool down) override { tsf_channel_midi_control (f, 0, 64, down ? 127 : 0); }
    void setPitchBend (int value) override { tsf_channel_set_pitchwheel (f, 0, value); }
    void allNotesOff (bool now) override
    {
        tsf_channel_midi_control (f, 0, 64, 0);
        if (now) tsf_channel_sounds_off_all (f, 0);
        else tsf_channel_note_off_all (f, 0);
    }
    bool isSilent() const override { return tsf_active_voice_count (f) == 0; }

    void renderAdd (float* l, float* r, int numSamples, float gain) override
    {
        const int chunk = (int) buffer.size() / 2;
        for (int done = 0; done < numSamples;)
        {
            const int n = juce::jmin (chunk, numSamples - done);
            tsf_render_float (f, buffer.data(), n, 0);
            for (int i = 0; i < n; ++i)
            {
                l[done + i] += buffer[(size_t) i * 2] * gain;
                r[done + i] += buffer[(size_t) i * 2 + 1] * gain;
            }
            done += n;
        }
    }

private:
    tsf* f;
    std::vector<float> buffer;
};

// MARK: - Samples

juce::CriticalSection sampleLock;
std::map<juce::String, std::weak_ptr<LoadedSample>> sampleCache;

std::shared_ptr<LoadedSample> loadSample (const juce::File& file, juce::AudioFormatManager& formats, juce::String& error)
{
    const auto key = file.getFullPathName();
    {
        const juce::ScopedLock sl (sampleLock);
        if (auto it = sampleCache.find (key); it != sampleCache.end())
            if (auto existing = it->second.lock()) return existing;
    }
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        error = juce::String::fromUTF8 ("No se pudo leer la muestra ") + file.getFileName();
        return nullptr;
    }
    auto sample = std::make_shared<LoadedSample>();
    const int length = (int) juce::jmin<juce::int64> (reader->lengthInSamples, std::numeric_limits<int>::max() - 4);
    const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
    sample->data.setSize (channels, length + 4);
    sample->data.clear();
    reader->read (&sample->data, 0, length, 0, true, channels > 1);
    sample->data.setSize (channels, length, true);
    sample->sampleRate = reader->sampleRate;
    auto& meta = reader->metadataValues;
    if (meta.containsKey ("Loop0Start") && meta.containsKey ("Loop0End"))
    {
        sample->loopStart = meta["Loop0Start"].getIntValue();
        sample->loopEnd = meta["Loop0End"].getIntValue();
    }
    const juce::ScopedLock sl (sampleLock);
    sampleCache[key] = sample;
    return sample;
}

// MARK: - Zone sampler (SFZ and sample folders)

class ZoneSource : public LayerSource
{
public:
    explicit ZoneSource (std::vector<Zone> z) : zones (std::move (z)) {}

    void prepare (double sr, int) override { outRate = sr; }

    void noteOn (int note, float velocity) override
    {
        const int vel = juce::jlimit (1, 127, juce::roundToInt (velocity * 127.0f));
        lastVelocity[note] = vel;
        const int counter = ++roundRobin[note];
        const float rnd = random.nextFloat();
        for (auto& z : zones)
            if (! z.onRelease && matches (z, note, vel, counter, rnd)) start (z, note, vel);
    }

    void noteOff (int note) override
    {
        for (auto& v : voices)
            if (v.zone != nullptr && v.note == note && v.keyDown)
            {
                v.keyDown = false;
                if (v.zone->loopMode == 1) continue; // one shot plays to the end
                if (pedal) v.heldByPedal = true;
                else release (v);
            }
        const int vel = lastVelocity[note] > 0 ? lastVelocity[note] : 64;
        const float rnd = random.nextFloat();
        for (auto& z : zones)
            if (z.onRelease && matches (z, note, vel, 1, rnd)) start (z, note, vel);
    }

    void setSustain (bool down) override
    {
        pedal = down;
        if (! down)
            for (auto& v : voices)
                if (v.zone != nullptr && v.heldByPedal) { v.heldByPedal = false; release (v); }
    }

    void setPitchBend (int value) override { bendSemitones = (value - 8192) / 8192.0 * 2.0; }

    void allNotesOff (bool now) override
    {
        pedal = false;
        for (auto& v : voices)
            if (v.zone != nullptr)
            {
                if (now) v.zone = nullptr;
                else { v.keyDown = false; v.heldByPedal = false; release (v); }
            }
    }

    bool isSilent() const override
    {
        for (auto& v : voices) if (v.zone != nullptr) return false;
        return true;
    }

    void renderAdd (float* l, float* r, int numSamples, float gain) override
    {
        const double bend = std::pow (2.0, bendSemitones / 12.0);
        for (auto& v : voices)
        {
            if (v.zone == nullptr) continue;
            auto& s = *v.zone->sample;
            const int length = s.data.getNumSamples();
            const float* d0 = s.data.getReadPointer (0);
            const float* d1 = s.data.getReadPointer (s.data.getNumChannels() > 1 ? 1 : 0);
            const double inc = v.increment * bend;
            const bool loops = v.loopEnd > v.loopStart + 1 && (v.zone->loopMode == 2 || (v.zone->loopMode == 3 && v.stage != Release));
            for (int i = 0; i < numSamples; ++i)
            {
                if (loops && v.position >= v.loopEnd) v.position -= (v.loopEnd - v.loopStart);
                const int p = (int) v.position;
                if (p >= length - 1) { v.zone = nullptr; break; }
                const float frac = (float) (v.position - p);
                const float a = d0[p] + (d0[p + 1] - d0[p]) * frac;
                const float b = d1[p] + (d1[p + 1] - d1[p]) * frac;
                if (! advanceEnvelope (v)) { v.zone = nullptr; break; }
                const float g = v.env * v.velocityGain * gain;
                l[i] += a * g * v.panL;
                r[i] += b * g * v.panR;
                v.position += inc;
            }
        }
    }

private:
    enum Stage { Attack, Decay, Sustain, Release };
    struct Voice
    {
        const Zone* zone = nullptr;
        int note = 0;
        double position = 0.0, increment = 1.0;
        int loopStart = -1, loopEnd = -1;
        float env = 0.0f, velocityGain = 1.0f, panL = 1.0f, panR = 1.0f;
        float attackStep = 1.0f, decayStep = 0.0f, releaseStep = 1.0f;
        Stage stage = Attack;
        bool keyDown = true, heldByPedal = false;
        juce::uint32 started = 0;
    };

    static bool matches (const Zone& z, int note, int vel, int counter, float rnd)
    {
        if (note < z.loKey || note > z.hiKey || vel < z.loVel || vel > z.hiVel) return false;
        if (rnd < z.loRand || rnd >= z.hiRand) return false;
        if (z.seqLength > 1 && ((counter - 1) % z.seqLength) + 1 != z.seqPosition) return false;
        return z.sample != nullptr;
    }

    void start (const Zone& z, int note, int vel)
    {
        Voice* v = nullptr;
        for (auto& candidate : voices)
            if (candidate.zone == nullptr) { v = &candidate; break; }
        if (v == nullptr) // steal the oldest voice
        {
            v = &voices[0];
            for (auto& candidate : voices)
                if (candidate.started < v->started) v = &candidate;
        }
        const double semis = note - z.root + z.tuneCents / 100.0;
        v->zone = &z;
        v->note = note;
        v->increment = std::pow (2.0, semis / 12.0) * z.sample->sampleRate / outRate;
        v->position = juce::jlimit (0, juce::jmax (0, z.sample->data.getNumSamples() - 2), z.offset);
        v->loopStart = z.loopStart >= 0 ? z.loopStart : z.sample->loopStart;
        v->loopEnd = z.loopEnd >= 0 ? z.loopEnd : z.sample->loopEnd;
        const float velNorm = (float) vel / 127.0f;
        v->velocityGain = z.gain * velNorm * velNorm;
        const float angle = (z.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        v->panL = std::cos (angle) * juce::MathConstants<float>::sqrt2;
        v->panR = std::sin (angle) * juce::MathConstants<float>::sqrt2;
        v->attackStep = z.attack <= 0.0005f ? 1.0f : 1.0f / (float) (z.attack * outRate);
        v->decayStep = z.decay <= 0.0005f ? 1.0f : (1.0f - z.sustain) / (float) (z.decay * outRate);
        v->env = 0.0f;
        v->stage = Attack;
        v->keyDown = true;
        v->heldByPedal = false;
        v->started = ++startCounter;
    }

    void release (Voice& v) const
    {
        if (v.stage == Release) return;
        v.stage = Release;
        const float seconds = juce::jmax (0.005f, v.zone->release);
        v.releaseStep = juce::jmax (1.0e-6f, v.env / (float) (seconds * outRate));
    }

    bool advanceEnvelope (Voice& v) const
    {
        switch (v.stage)
        {
            case Attack:
                v.env += v.attackStep;
                if (v.env >= 1.0f) { v.env = 1.0f; v.stage = Decay; }
                break;
            case Decay:
                v.env -= v.decayStep;
                if (v.env <= v.zone->sustain) { v.env = v.zone->sustain; v.stage = Sustain; }
                break;
            case Sustain:
                break;
            case Release:
                v.env -= v.releaseStep;
                if (v.env <= 0.0f) return false;
                break;
        }
        return true;
    }

    std::vector<Zone> zones;
    std::array<Voice, 96> voices;
    std::array<int, 128> roundRobin {}, lastVelocity {};
    juce::Random random;
    double outRate = 48000.0, bendSemitones = 0.0;
    bool pedal = false;
    juce::uint32 startCounter = 0;
};

// MARK: - SFZ parsing helpers

juce::String stripComments (const juce::String& text)
{
    juce::String out;
    out.preallocateBytes ((size_t) text.getNumBytesAsUTF8());
    auto p = text.getCharPointer();
    while (! p.isEmpty())
    {
        if (*p == '/' && p[1] == '/') { while (! p.isEmpty() && *p != '\n') ++p; continue; }
        if (*p == '/' && p[1] == '*')
        {
            p += 2;
            while (! p.isEmpty() && ! (*p == '*' && p[1] == '/')) ++p;
            if (! p.isEmpty()) p += 2;
            continue;
        }
        out << juce::String::charToString (*p);
        ++p;
    }
    return out;
}

juce::String expand (const juce::File& file, int depth, std::map<juce::String, juce::String>& defines)
{
    if (depth > 8 || ! file.existsAsFile()) return {};
    juce::String result;
    for (auto line : juce::StringArray::fromLines (stripComments (file.loadFileAsString())))
    {
        auto trimmed = line.trim();
        if (trimmed.startsWith ("#define"))
        {
            auto rest = trimmed.substring (7).trim();
            defines[rest.upToFirstOccurrenceOf (" ", false, false).trim()] = rest.fromFirstOccurrenceOf (" ", false, false).trim();
            continue;
        }
        if (trimmed.startsWith ("#include"))
        {
            auto name = trimmed.fromFirstOccurrenceOf ("\"", false, false).upToLastOccurrenceOf ("\"", false, false)
                               .replaceCharacter ('\\', '/');
            result << expand (file.getParentDirectory().getChildFile (name), depth + 1, defines) << "\n";
            continue;
        }
        for (auto& [k, v] : defines) line = line.replace (k, v);
        result << line << "\n";
    }
    return result;
}

using Opcodes = std::map<juce::String, juce::String>;

bool isKeyChar (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c == '_'; }

/// Splits SFZ text into headers and opcodes. Sample values may contain spaces.
void tokenize (const juce::String& text, std::function<void (const juce::String&)> onHeader,
               std::function<void (const juce::String&, const juce::String&)> onOpcode)
{
    const int n = text.length();
    int i = 0;
    auto isSpace = [] (juce::juce_wchar c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (i < n)
    {
        while (i < n && isSpace (text[i])) ++i;
        if (i >= n) break;
        if (text[i] == '<')
        {
            const int end = text.indexOfChar (i, '>');
            if (end < 0) break;
            onHeader (text.substring (i + 1, end).trim().toLowerCase());
            i = end + 1;
            continue;
        }
        int k = i;
        while (k < n && isKeyChar (text[k])) ++k;
        if (k >= n || text[k] != '=' || k == i) { ++i; continue; }
        const auto key = text.substring (i, k).toLowerCase();
        int v = k + 1, end = v;
        if (key == "sample" || key == "default_path")
        {
            // Runs to the end of the line, the next header, or the next "opcode=".
            while (end < n && text[end] != '\n' && text[end] != '<')
            {
                if (isSpace (text[end]))
                {
                    int t = end;
                    while (t < n && (text[t] == ' ' || text[t] == '\t')) ++t;
                    int q = t;
                    while (q < n && isKeyChar (text[q])) ++q;
                    if (q > t && q < n && text[q] == '=') break;
                }
                ++end;
            }
        }
        else
        {
            while (end < n && ! isSpace (text[end]) && text[end] != '<') ++end;
        }
        onOpcode (key, text.substring (v, end).trim());
        i = end;
    }
}

int noteValue (const juce::String& text, int fallback)
{
    const int n = sources::parseNoteName (text);
    return n >= 0 ? n : fallback;
}

float seconds (const Opcodes& o, const char* key, float fallback)
{
    auto it = o.find (key);
    return it == o.end() ? fallback : juce::jmax (0.0f, it->second.getFloatValue());
}

juce::String get (const Opcodes& o, const char* key)
{
    auto it = o.find (key);
    return it == o.end() ? juce::String() : it->second;
}

bool has (const Opcodes& o, const char* key) { return o.find (key) != o.end(); }
} // namespace

// MARK: - Public functions

namespace sources
{
bool isAudioFile (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;ogg");
}

int parseNoteName (const juce::String& raw)
{
    auto t = raw.trim().toLowerCase();
    if (t.isEmpty()) return -1;
    if (t.containsOnly ("0123456789")) { const int v = t.getIntValue(); return v <= 127 && t.length() <= 3 ? v : -1; }
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
    const auto c = t[0];
    if (c < 'a' || c > 'g') return -1;
    int semis = base[c - 'a'];
    int i = 1;
    if (i < t.length() && (t[i] == '#' || t[i] == 's')) { ++semis; ++i; }
    else if (i < t.length() && t[i] == 'b' && i + 1 < t.length() && (t[i + 1] == '-' || juce::CharacterFunctions::isDigit (t[i + 1]))) { --semis; ++i; }
    auto octaveText = t.substring (i);
    if (octaveText.isEmpty() || ! octaveText.containsOnly ("-0123456789")) return -1;
    const int note = (octaveText.getIntValue() + 1) * 12 + semis;
    return note >= 0 && note <= 127 ? note : -1;
}

std::vector<Zone> parseSfz (const juce::File& file, juce::String& error, std::vector<juce::File>* sampleFiles)
{
    std::map<juce::String, juce::String> defines;
    const auto text = expand (file, 0, defines);
    Opcodes control, global, master, group, region;
    std::vector<Opcodes> regions;
    juce::String scope;
    auto flush = [&] { if (scope == "region") regions.push_back (region); };

    tokenize (text,
        [&] (const juce::String& header)
        {
            flush();
            scope = header;
            if (header == "global") { global.clear(); master.clear(); group.clear(); }
            else if (header == "master") { master.clear(); group.clear(); }
            else if (header == "group") group.clear();
            else if (header == "region")
            {
                region = global;
                for (auto& kv : master) region[kv.first] = kv.second;
                for (auto& kv : group) region[kv.first] = kv.second;
            }
        },
        [&] (const juce::String& key, const juce::String& value)
        {
            if (scope == "control") control[key] = value;
            else if (scope == "global") global[key] = value;
            else if (scope == "master") master[key] = value;
            else if (scope == "group") group[key] = value;
            else if (scope == "region") region[key] = value;
        });
    flush();

    const auto defaultPath = get (control, "default_path").replaceCharacter ('\\', '/');
    const int noteOffset = get (control, "note_offset").getIntValue() + 12 * get (control, "octave_offset").getIntValue();
    std::vector<Zone> zones;
    for (auto& o : regions)
    {
        auto sampleName = get (o, "sample").replaceCharacter ('\\', '/');
        if (sampleName.isEmpty() || sampleName.startsWithChar ('*')) continue; // built-in generators are not supported
        auto sampleFile = file.getParentDirectory().getChildFile (defaultPath + sampleName);
        Zone z;
        z.loKey = noteValue (get (o, "lokey"), 0) + noteOffset;
        z.hiKey = noteValue (get (o, "hikey"), 127) + noteOffset;
        z.root = noteValue (get (o, "pitch_keycenter"), 60) + noteOffset;
        if (has (o, "key"))
        {
            const int k = noteValue (get (o, "key"), 60) + noteOffset;
            z.loKey = z.hiKey = k;
            if (! has (o, "pitch_keycenter")) z.root = k;
        }
        z.loKey = juce::jlimit (0, 127, z.loKey);
        z.hiKey = juce::jlimit (z.loKey, 127, z.hiKey);
        z.loVel = juce::jlimit (1, 127, has (o, "lovel") ? get (o, "lovel").getIntValue() : 1);
        z.hiVel = juce::jlimit (z.loVel, 127, has (o, "hivel") ? get (o, "hivel").getIntValue() : 127);
        z.tuneCents = get (o, "tune").getDoubleValue() + 100.0 * get (o, "transpose").getIntValue();
        float gainDb = get (o, "volume").getFloatValue() + get (o, "group_volume").getFloatValue()
                     + get (o, "master_volume").getFloatValue() + get (o, "global_volume").getFloatValue();
        z.gain = juce::Decibels::decibelsToGain (gainDb);
        if (has (o, "amplitude")) z.gain *= get (o, "amplitude").getFloatValue() / 100.0f;
        z.pan = juce::jlimit (-1.0f, 1.0f, get (o, "pan").getFloatValue() / 100.0f);
        z.attack = seconds (o, "ampeg_attack", 0.001f);
        z.decay = seconds (o, "ampeg_decay", 0.0f);
        z.sustain = has (o, "ampeg_sustain") ? juce::jlimit (0.0f, 1.0f, get (o, "ampeg_sustain").getFloatValue() / 100.0f) : 1.0f;
        z.release = seconds (o, "ampeg_release", 0.08f);
        auto mode = get (o, "loop_mode");
        if (mode.isEmpty()) mode = get (o, "loopmode");
        z.loopMode = mode == "one_shot" ? 1 : mode == "loop_continuous" ? 2 : mode == "loop_sustain" ? 3 : mode == "no_loop" ? 0 : -1;
        auto ls = has (o, "loop_start") ? get (o, "loop_start") : get (o, "loopstart");
        auto le = has (o, "loop_end") ? get (o, "loop_end") : get (o, "loopend");
        if (ls.isNotEmpty()) z.loopStart = ls.getIntValue();
        if (le.isNotEmpty()) z.loopEnd = le.getIntValue();
        z.offset = get (o, "offset").getIntValue();
        z.seqLength = juce::jmax (1, has (o, "seq_length") ? get (o, "seq_length").getIntValue() : 1);
        z.seqPosition = juce::jmax (1, has (o, "seq_position") ? get (o, "seq_position").getIntValue() : 1);
        z.loRand = has (o, "lorand") ? get (o, "lorand").getFloatValue() : 0.0f;
        z.hiRand = has (o, "hirand") ? get (o, "hirand").getFloatValue() : 1.0f;
        if (z.hiRand >= 1.0f) z.hiRand = 1.0001f;
        z.onRelease = get (o, "trigger") == "release";
        zones.push_back (z);
        if (sampleFiles != nullptr) sampleFiles->push_back (sampleFile);
    }
    if (zones.empty()) error = juce::String::fromUTF8 ("El archivo SFZ no tiene regiones con muestras.");
    return zones;
}

std::vector<Zone> mapSampleFolder (const juce::File& folder, std::vector<juce::File>& files)
{
    struct Entry { juce::File file; int note; int dynamic; int rr; };
    std::vector<Entry> entries;
    auto found = folder.findChildFiles (juce::File::findFiles, false);
    if (found.isEmpty()) found = folder.findChildFiles (juce::File::findFiles, true);
    static const juce::StringArray dynamics { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };
    for (auto& f : found)
    {
        if (! isAudioFile (f)) continue;
        auto tokens = juce::StringArray::fromTokens (f.getFileNameWithoutExtension().replaceCharacters ("-_.()[]", "       "), " ", "");
        int note = -1, dynamic = 0, rr = 0;
        for (int t = tokens.size(); --t >= 0;)
        {
            auto token = tokens[t].toLowerCase();
            if (token.isEmpty()) continue;
            if (note < 0 && ! token.containsOnly ("0123456789")) note = parseNoteName (token);
            if (dynamics.contains (token)) dynamic = dynamics.indexOf (token) + 1;
            const auto digits = token.retainCharacters ("0123456789");
            if (digits.isNotEmpty() && (token == "v" + digits || token == "vel" + digits))
                dynamic = digits.getIntValue();
            if (token.startsWith ("rr")) rr = token.substring (2).getIntValue();
        }
        if (note < 0)
            for (int t = tokens.size(); --t >= 0;)
                if (tokens[t].containsOnly ("0123456789")) { note = parseNoteName (tokens[t]); if (note >= 0) break; }
        entries.push_back ({ f, note, dynamic, rr });
    }

    std::vector<Zone> zones;
    files.clear();
    const bool anyNote = std::any_of (entries.begin(), entries.end(), [] (const Entry& e) { return e.note >= 0; });
    if (! anyNote)
    {
        if (entries.size() == 1) { Zone z; zones.push_back (z); files.push_back (entries[0].file); }
        return zones;
    }
    entries.erase (std::remove_if (entries.begin(), entries.end(), [] (const Entry& e) { return e.note < 0; }), entries.end());

    std::set<int> roots;
    for (auto& e : entries) roots.insert (e.note);
    std::vector<int> sorted (roots.begin(), roots.end());
    auto rangeFor = [&] (int note)
    {
        auto it = std::find (sorted.begin(), sorted.end(), note);
        const size_t i = (size_t) (it - sorted.begin());
        const int lo = i == 0 ? 0 : (sorted[i - 1] + note) / 2 + 1;
        const int hi = i + 1 >= sorted.size() ? 127 : (note + sorted[i + 1]) / 2;
        return std::make_pair (lo, hi);
    };

    for (int note : sorted)
    {
        std::vector<Entry*> group;
        for (auto& e : entries) if (e.note == note) group.push_back (&e);
        std::set<int> layers;
        for (auto* e : group) layers.insert (e->dynamic);
        std::vector<int> layerList (layers.begin(), layers.end());
        const auto range = rangeFor (note);
        for (auto* e : group)
        {
            const int layer = (int) (std::find (layerList.begin(), layerList.end(), e->dynamic) - layerList.begin());
            const int count = (int) layerList.size();
            Zone z;
            z.loKey = range.first;
            z.hiKey = range.second;
            z.root = note;
            z.loVel = 1 + (127 * layer) / count;
            z.hiVel = (127 * (layer + 1)) / count;
            int rrCount = 0, rrIndex = 0;
            for (auto* other : group)
                if (other->dynamic == e->dynamic) { ++rrCount; if (other == e) rrIndex = rrCount; }
            z.seqLength = rrCount;
            z.seqPosition = rrIndex;
            z.release = 0.3f;
            zones.push_back (z);
            files.push_back (e->file);
        }
    }
    return zones;
}

std::vector<Sf2Preset> readSf2Presets (const juce::File& file)
{
    std::vector<Sf2Preset> presets;
    juce::FileInputStream in (file);
    if (! in.openedOk()) return presets;
    char id[5] = {};
    if (in.read (id, 4) != 4 || juce::String (id) != "RIFF") return presets;
    in.readInt();
    if (in.read (id, 4) != 4 || juce::String (id) != "sfbk") return presets;
    while (! in.isExhausted())
    {
        if (in.read (id, 4) != 4) break;
        const auto size = (juce::uint32) in.readInt();
        const auto next = in.getPosition() + size + (size & 1);
        if (juce::String (id) == "LIST")
        {
            char type[5] = {};
            in.read (type, 4);
            if (juce::String (type) == "pdta")
            {
                const auto end = next;
                while (in.getPosition() < end)
                {
                    char sub[5] = {};
                    if (in.read (sub, 4) != 4) break;
                    const auto subSize = (juce::uint32) in.readInt();
                    const auto subNext = in.getPosition() + subSize + (subSize & 1);
                    if (juce::String (sub) == "phdr")
                    {
                        const int count = (int) (subSize / 38);
                        for (int i = 0; i < count - 1; ++i) // last record is the terminator
                        {
                            char name[21] = {};
                            in.read (name, 20);
                            Sf2Preset p;
                            p.name = juce::String (juce::CharPointer_UTF8 (name)).trim();
                            if (p.name.isEmpty()) p.name = juce::String (juce::CharPointer_ASCII ("Preset"));
                            p.program = in.readShort();
                            p.bank = in.readShort();
                            in.skipNextBytes (14);
                            presets.push_back (p);
                        }
                        std::sort (presets.begin(), presets.end(), [] (const Sf2Preset& a, const Sf2Preset& b)
                                   { return a.bank != b.bank ? a.bank < b.bank : a.program < b.program; });
                        return presets;
                    }
                    in.setPosition (subNext);
                }
            }
        }
        in.setPosition (next);
    }
    return presets;
}

SoundInfo describe (const std::vector<Zone>& zones)
{
    SoundInfo info;
    info.zones = (int) zones.size();
    std::map<int, std::set<int>> velocitiesPerKey;
    for (auto& z : zones)
    {
        info.lowKey = juce::jmin (info.lowKey, z.loKey);
        info.highKey = juce::jmax (info.highKey, z.hiKey);
        velocitiesPerKey[z.root].insert (z.loVel);
    }
    for (auto& kv : velocitiesPerKey) info.velocityLayers = juce::jmax (info.velocityLayers, (int) kv.second.size());
    return info;
}

std::unique_ptr<LayerSource> create (const gk::SoundRef& ref, juce::String& error)
{
    if (ref.kind == "builtin" || ref.kind == "sf2")
    {
        auto* master = masterFor (ref, error);
        if (master == nullptr) return nullptr;
        if (ref.kind == "builtin") return std::make_unique<Sf2Source> (master, 0, ref.preset);
        return std::make_unique<Sf2Source> (master, ref.preset / 128, ref.preset % 128);
    }

    std::vector<Zone> zones;
    std::vector<juce::File> files;
    if (ref.kind == "sfz")
    {
        juce::File file (ref.path);
        if (! file.existsAsFile()) { error = juce::String::fromUTF8 ("No se encontró ") + file.getFileName(); return nullptr; }
        zones = parseSfz (file, error, &files);
    }
    else if (ref.kind == "wav")
    {
        juce::File folder (ref.path);
        if (! folder.isDirectory()) { error = juce::String::fromUTF8 ("No se encontró la carpeta ") + folder.getFileName(); return nullptr; }
        zones = mapSampleFolder (folder, files);
        if (zones.empty()) error = juce::String::fromUTF8 ("No se encontraron notas en los nombres de los archivos.");
    }
    else
    {
        error = juce::String::fromUTF8 ("Formato no compatible.");
        return nullptr;
    }
    if (zones.empty()) return nullptr;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::vector<Zone> loaded;
    juce::String firstError;
    for (size_t i = 0; i < zones.size(); ++i)
    {
        juce::String e;
        auto sample = loadSample (files[i], formats, e);
        if (sample == nullptr) { if (firstError.isEmpty()) firstError = e; continue; }
        auto z = zones[i];
        z.sample = sample;
        if (z.loopMode < 0) z.loopMode = sample->loopEnd > sample->loopStart + 1 ? 2 : 0;
        loaded.push_back (z);
    }
    if (loaded.empty()) { error = firstError.isNotEmpty() ? firstError : juce::String::fromUTF8 ("No se pudieron leer las muestras."); return nullptr; }
    return std::make_unique<ZoneSource> (std::move (loaded));
}
} // namespace sources
