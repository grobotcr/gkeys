#include "Model.h"

namespace gk
{
const char* const stripNames[8] = { "PIANO", "PAD", "PIANO 2", "B. PAD", "SHIMMER", "H. PAD", "ARP", "LEAD" };

const char* const actionIds[actionCount] = { "master", "layerOne", "layerTwo", "layerThree", "layerFour",
                                             "layerFive", "layerSix", "layerSeven", "layerEight",
                                             "padVolume", "nextSong", "previousSong", "padToggle",
                                             "octaveDown", "octaveUp", "transposeDown", "transposeUp",
                                             "panic", "reverb", "brightness",
                                             "muteOne", "muteTwo", "muteThree", "muteFour",
                                             "muteFive", "muteSix", "muteSeven", "muteEight",
                                             "fxOne", "fxTwo", "fxThree", "fxFour", "fxFive", "fxSix",
                                             "fxSeven", "fxEight", "fxNine", "fxTen", "fxEleven", "fxTwelve",
                                             "fxVolume", "rotatorSpeed", "ignore" };

int actionFx (const juce::String& id)
{
    for (int i = 0; i < 12; ++i) if (id == actionIds[i + 28]) return i;
    return -1;
}

int actionLayer (const juce::String& id)
{
    for (int i = 0; i < 8; ++i) if (id == actionIds[i + 1]) return i;
    return -1;
}

int actionMute (const juce::String& id)
{
    for (int i = 0; i < 8; ++i) if (id == actionIds[i + 20]) return i;
    return -1;
}

bool actionIsContinuous (const juce::String& id)
{
    return actionLayer (id) >= 0 || id == "master" || id == "padVolume" || id == "reverb" || id == "brightness" || id == "fxVolume";
}

juce::String actionGroup (const juce::String& id)
{
    if (actionLayer (id) >= 0) return "VOLUMEN DE CADA CANAL";
    if (actionMute (id) >= 0) return "ACTIVAR / APAGAR CANAL";
    if (id == "rotatorSpeed") return "VOLUMEN Y EFECTOS";
    if (actionFx (id) >= 0 || id == "fxVolume") return "PADS DE EFECTOS";
    if (id == "master" || id == "padVolume" || id == "reverb" || id == "brightness") return "VOLUMEN Y EFECTOS";
    if (id == "ignore") return "IGNORADOS";
    return "BOTONES";
}

juce::String MidiBinding::controlLabel() const
{
    auto control = kind == "cc" ? "CC " + juce::String (number) : "Nota " + midiName (number);
    return channel < 0 ? control : control + juce::String::fromUTF8 (" · canal ") + juce::String (channel + 1);
}

juce::String MidiEventInfo::label() const
{
    auto control = kind == "cc" ? "CC " + juce::String (number) + " = " + juce::String (value)
                                : "Nota " + midiName (number) + " (" + juce::String (number) + ")";
    return control + juce::String::fromUTF8 (" · canal ") + juce::String (channel + 1);
}

juce::String soundKey (const SoundRef& s)
{
    return s.kind + "|" + s.path + "|" + juce::String (s.preset);
}

juce::String soundName (const SoundRef& s)
{
    if (s.kind.isEmpty()) return juce::String ("Sin sonido");
    if (s.name.isNotEmpty()) return s.name;
    return juce::File (s.path).getFileNameWithoutExtension();
}

juce::String formatLabel (const juce::String& kind)
{
    if (kind == "sfz") return "SFZ";
    if (kind == "wav") return "WAV";
    return "SF2";
}

juce::String noteName (int pitchClass)
{
    static const char* const names[12] = { "C", "C\xe2\x99\xaf", "D", "E\xe2\x99\xad", "E", "F",
                                           "F\xe2\x99\xaf", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    return juce::String::fromUTF8 (names[((pitchClass % 12) + 12) % 12]);
}

juce::String midiName (int note) { return noteName (note) + juce::String (note / 12 - 1); }

juce::String actionLabel (const juce::String& id)
{
    if (actionLayer (id) >= 0) return "Volumen " + juce::String (stripNames[actionLayer (id)]);
    if (actionMute (id) >= 0) return "Activar / apagar " + juce::String (stripNames[actionMute (id)]);
    if (actionFx (id) >= 0) return "Efecto " + juce::String (actionFx (id) + 1);
    if (id == "fxVolume")     return "Volumen de los efectos";
    if (id == "rotatorSpeed") return juce::String::fromUTF8 ("Rotator: lenta / rápida");
    if (id == "panic")        return juce::String::fromUTF8 ("Pánico (cortar todo)");
    if (id == "reverb")       return "Reverb";
    if (id == "brightness")   return "Brillo";
    if (id == "ignore")       return "Ignorar (no hace nada)";
    if (id == "master")       return "Volumen general";
    if (id == "padVolume")    return "Volumen del pad de tonalidad";
    if (id == "nextSong")     return juce::String::fromUTF8 ("Canción siguiente");
    if (id == "previousSong") return juce::String::fromUTF8 ("Canción anterior");
    if (id == "padToggle")    return "Activar / detener pad de tonalidad";
    if (id == "octaveDown")   return "Bajar octava";
    if (id == "octaveUp")     return "Subir octava";
    if (id == "transposeDown") return "Transponer -1";
    if (id == "transposeUp")   return "Transponer +1";
    return id;
}

Song makeSong (const juce::String& title, int key, Layer first, Layer second)
{
    Song s;
    s.id = juce::Uuid().toString();
    s.title = title;
    s.key = key;
    s.layers[0] = first;
    s.layers[1] = second;
    for (int i = 2; i < 8; ++i) s.layers[(size_t) i] = Layer();
    return s;
}

Session starterSession()
{
    Session s;
    auto layer = [] (double volume) { Layer l; l.volume = volume; return l; };
    s.songs.push_back (makeSong ("Piano + ambiente", 0, layer (0.85), layer (0.32)));
    s.songs.push_back (makeSong (juce::String::fromUTF8 ("Momento de oración"), 7, layer (0.75), layer (0.48)));
    s.songs.push_back (makeSong (juce::String::fromUTF8 ("Cierre / ministración"), 2, layer (0.65), layer (0.64)));
    s.selected = s.songs.front().id;
    return s;
}

juce::File effectsFolder()
{
   #if JUCE_ANDROID
    auto dir = juce::File ("/storage/emulated/0/G-KEYS/Efectos");
   #else
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("G-KEYS").getChildFile ("Efectos");
   #endif
    dir.createDirectory();
    return dir;
}

juce::File dataFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("G-KEYS");
    dir.createDirectory();
    return dir;
}

const char* const effectIds[effectTypeCount] = { "none", "tone", "cutoff", "eq", "compressor", "chorus", "delay", "hall", "space", "shimmer", "bitcrusher", "rotator", "pulse" };
const char* const arpRateNames[4] = { "1/4", "1/8", "1/8 T", "1/16" };
const char* const midiEffectIds[midiEffectTypeCount] = { "none", "octaveUp", "octaveDown", "easyChord", "arpeggiator" };

juce::String effectLabel (int type)
{
    switch (type)
    {
        case fxTone: return "Tono";
        case fxCutoff: return "Cutoff";
        case fxEq: return "Ecualizador";
        case fxCompressor: return "Compresor";
        case fxChorus: return "Chorus";
        case fxDelay: return "Delay";
        case fxHall: return "Reverb Sala";
        case fxSpace: return "Reverb Espacial";
        case fxShimmer: return "Shimmer";
        case fxBitcrusher: return "Bitcrusher";
        case fxRotator: return "Rotator";
        case fxPulse: return "Pulse";
        default: return juce::String::fromUTF8 ("Vacío");
    }
}

juce::String effectShortLabel (int type)
{
    switch (type)
    {
        case fxHall: return "Sala";
        case fxSpace: return "Espacio";
        case fxBitcrusher: return "Crusher";
        case fxEq: return "EQ";
        case fxCompressor: return "Comp.";
        default: return effectLabel (type);
    }
}

double effectDefaultMix (int type) { return effectDefaults (type).mix; }

EffectSlot effectDefaults (int type)
{
    EffectSlot s;
    s.type = type;
    switch (type)
    {
        case fxTone: s.mix = 1.0; break;
        case fxCutoff: s.mix = 1.0; s.a = 0.7; s.b = 0.25; s.c = 0.0; break;
        case fxEq: s.mix = 1.0; break;
        case fxCompressor: s.mix = 1.0; s.a = 0.4; break;
        case fxDelay: s.mix = 0.3; s.a = 0.5; s.b = 0.42; break;
        case fxHall: s.mix = 0.35; break;
        case fxSpace: s.mix = 0.45; break;
        case fxShimmer: s.mix = 0.4; break;
        case fxBitcrusher: s.mix = 0.5; break;
        case fxRotator: s.mix = 1.0; s.a = 0.0; s.b = 0.5; s.c = 0.2; break;
        case fxPulse: s.mix = 1.0; s.a = 0.33; s.b = 0.8; s.c = 0.3; break;
        case fxChorus: s.mix = 0.5; s.a = 0.3; s.b = 0.5; break;
        default: s.mix = 0.0; break;
    }
    return s;
}

std::vector<EffectParam> effectParams (int type)
{
    using P = EffectParam;
    switch (type)
    {
        case fxNone: return {};
        case fxTone: return { { P::a, "Tono", P::tone } };
        case fxCutoff: return { { P::a, "Cutoff", P::hertz }, { P::b, "Resonancia", P::percent }, { P::c, "Low filter", P::lowCut } };
        case fxChorus: return { { P::mix, "Mezcla", P::percent }, { P::a, "Velocidad", P::percent }, { P::b, "Profundidad", P::percent } };
        case fxPulse: return { { P::a, "Tiempo", P::division }, { P::b, "Profundidad", P::percent }, { P::c, "Suavidad", P::percent } };
        case fxEq: return { { P::a, "Graves", P::decibels }, { P::b, "Medios", P::decibels }, { P::c, "Agudos", P::decibels } };
        case fxCompressor: return { { P::a, "Intensidad", P::percent }, { P::mix, "Cantidad", P::percent } };
        case fxDelay: return { { P::mix, "Volumen", P::percent }, { P::a, "Tiempo", P::division }, { P::b, "Repeticiones", P::percent } };
        case fxRotator: return { { P::a, "Velocidad", P::speed }, { P::b, "Balance", P::balance },
                                 { P::c, "Distancia", P::percent }, { P::mix, "Mezcla", P::percent } };
        default: return { { P::mix, "Mezcla", P::percent } };
    }
}

double effectValue (const EffectSlot& s, EffectParam::Field f)
{
    switch (f)
    {
        case EffectParam::mix: return s.mix;
        case EffectParam::a: return s.a;
        case EffectParam::b: return s.b;
        default: return s.c;
    }
}

void setEffectValue (EffectSlot& s, EffectParam::Field f, double v)
{
    v = juce::jlimit (0.0, 1.0, v);
    switch (f)
    {
        case EffectParam::mix: s.mix = v; break;
        case EffectParam::a: s.a = v; break;
        case EffectParam::b: s.b = v; break;
        default: s.c = v; break;
    }
}

double lowCutHz (double value) { return 20.0 * std::pow (2000.0 / 20.0, juce::jlimit (0.0, 1.0, value)); }
double cutoffHz (double value) { return 80.0 * std::pow (20000.0 / 80.0, juce::jlimit (0.0, 1.0, value)); }

int delayDivisionIndex (double value)
{
    return juce::jlimit (0, delayDivisionCount - 1, juce::roundToInt (value * (delayDivisionCount - 1)));
}

double delayDivisionBeats (double value)
{
    static const double beats[delayDivisionCount] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return beats[delayDivisionIndex (value)];
}

juce::String effectValueText (const EffectParam& p, double v)
{
    switch (p.format)
    {
        case EffectParam::decibels:
        {
            const double db = (v - 0.5) * 24.0;
            return std::abs (db) < 0.25 ? juce::String ("0 dB") : (db > 0 ? "+" : "") + juce::String (db, 1) + " dB";
        }
        case EffectParam::lowCut:
        {
            if (v < 0.01) return juce::String ("Apagado");
            const double hz = lowCutHz (v);
            return hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
        }
        case EffectParam::speed: return v < 0.5 ? juce::String ("Lenta") : juce::String::fromUTF8 ("Rápida");
        case EffectParam::balance:
        {
            const int pct = juce::roundToInt (v * 100.0);
            return pct == 50 ? juce::String ("Centro") : v < 0.5 ? "Graves " + juce::String (100 - pct) : "Agudos " + juce::String (pct);
        }
        case EffectParam::hertz:
        {
            const double hz = cutoffHz (v);
            return hz >= 1000.0 ? juce::String (hz / 1000.0, hz >= 10000.0 ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
        }
        case EffectParam::tone:
        {
            const int amount = juce::roundToInt (std::abs (v - 0.5) * 200.0);
            return amount == 0 ? juce::String ("Neutro") : (v < 0.5 ? "Oscuro " : "Brillante ") + juce::String (amount);
        }
        case EffectParam::division:
        {
            static const char* names[delayDivisionCount] = { "1/16", "1/8 T", "1/8", "1/8 \xc2\xb7", "1/4", "1/4 \xc2\xb7", "1/2" };
            return juce::String::fromUTF8 (names[delayDivisionIndex (v)]);
        }
        default: return juce::String (juce::roundToInt (v * 100.0)) + "%";
    }
}

int effectFromId (const juce::String& id)
{
    for (int i = 0; i < effectTypeCount; ++i) if (id == effectIds[i]) return i;
    return fxNone;
}

juce::String midiEffectLabel (int type)
{
    switch (type)
    {
        case midiOctaveUp: return "Octava arriba";
        case midiOctaveDown: return "Octava abajo";
        case midiEasyChord: return juce::String::fromUTF8 ("Acorde fácil");
        case midiArpeggiator: return "Arpegiador";
        default: return juce::String::fromUTF8 ("Vacío");
    }
}

juce::String midiEffectDetail (int type)
{
    switch (type)
    {
        case midiOctaveUp: return "Suma la misma nota una octava arriba";
        case midiOctaveDown: return "Suma la misma nota una octava abajo";
        case midiEasyChord: return juce::String::fromUTF8 ("Una tecla toca el acorde del tono de la canción");
        case midiArpeggiator: return "Arpegia las notas que mantienes, al tempo";
        default: return "Sin efecto";
    }
}

int midiEffectFromId (const juce::String& id)
{
    for (int i = 0; i < midiEffectTypeCount; ++i) if (id == midiEffectIds[i]) return i;
    return midiNone;
}

static juce::var layerToVar (const Layer& l)
{
    auto* o = new juce::DynamicObject();
    auto* sound = new juce::DynamicObject();
    sound->setProperty ("kind", l.sound.kind);
    sound->setProperty ("path", l.sound.path);
    sound->setProperty ("preset", l.sound.preset);
    sound->setProperty ("name", l.sound.name);
    o->setProperty ("sound", juce::var (sound));
    o->setProperty ("volume", l.volume);
    juce::Array<juce::var> effects;
    for (auto& e : l.effects)
    {
        auto* fx = new juce::DynamicObject();
        fx->setProperty ("type", effectIds[e.type]);
        fx->setProperty ("isOn", e.on);
        fx->setProperty ("mix", e.mix);
        fx->setProperty ("a", e.a);
        fx->setProperty ("b", e.b);
        fx->setProperty ("c", e.c);
        effects.add (juce::var (fx));
    }
    o->setProperty ("effects", effects);
    auto* midi = new juce::DynamicObject();
    midi->setProperty ("type", midiEffectIds[l.midiEffect.type]);
    midi->setProperty ("isOn", l.midiEffect.on);
    midi->setProperty ("rate", l.midiEffect.rate);
    o->setProperty ("midiEffect", juce::var (midi));
    o->setProperty ("lowKey", l.lowKey);
    o->setProperty ("mono", l.mono);
    o->setProperty ("noPedal", l.noPedal);
    o->setProperty ("touch", l.touch);
    auto* env = new juce::DynamicObject();
    env->setProperty ("isOn", l.envelopeOn);
    env->setProperty ("attack", l.attack);
    env->setProperty ("hold", l.hold);
    env->setProperty ("decay", l.decay);
    env->setProperty ("sustain", l.sustain);
    env->setProperty ("release", l.release);
    o->setProperty ("envelope", juce::var (env));
    o->setProperty ("highKey", l.highKey);
    o->setProperty ("transpose", l.transpose);
    o->setProperty ("muted", l.muted);
    return juce::var (o);
}

static Layer layerFromVar (const juce::var& v, Layer fallback)
{
    if (! v.isObject()) return fallback;
    Layer l;
    auto sound = v.getProperty ("sound", {});
    if (sound.isObject())
    {
        l.sound.kind = sound.getProperty ("kind", "").toString();
        l.sound.path = sound.getProperty ("path", "").toString();
        l.sound.preset = (int) sound.getProperty ("preset", 0);
        l.sound.name = sound.getProperty ("name", "").toString();
        if (l.sound.kind == "builtin") l.sound = {};
    }
    // Sessions from version 0.11 stored only a built-in instrument number: no sound now.
    if (auto* effects = v.getProperty ("effects", {}).getArray())
    {
        for (int i = 0; i < juce::jmin (3, effects->size()); ++i)
        {
            auto& e = effects->getReference (i);
            auto& slot = l.effects[(size_t) i];
            slot = effectDefaults (effectFromId (e.getProperty ("type", "none").toString()));
            slot.on = (bool) e.getProperty ("isOn", true);
            slot.mix = juce::jlimit (0.0, 1.0, (double) e.getProperty ("mix", slot.mix));
            slot.a = juce::jlimit (0.0, 1.0, (double) e.getProperty ("a", slot.a));
            slot.b = juce::jlimit (0.0, 1.0, (double) e.getProperty ("b", slot.b));
            slot.c = juce::jlimit (0.0, 1.0, (double) e.getProperty ("c", slot.c));
        }
    }
    else if ((double) v.getProperty ("insertReverb", 0.0) > 0.0)
    {
        // The single channel reverb of version 0.14 becomes the first effect.
        l.effects[0] = effectDefaults (fxHall);
        l.effects[0].mix = juce::jlimit (0.0, 1.0, (double) v.getProperty ("insertReverb", 0.0));
    }
    auto midi = v.getProperty ("midiEffect", {});
    if (midi.isObject())
    {
        l.midiEffect.type = midiEffectFromId (midi.getProperty ("type", "none").toString());
        l.midiEffect.on = (bool) midi.getProperty ("isOn", true);
        l.midiEffect.rate = juce::jlimit (0, 3, (int) midi.getProperty ("rate", 3));
    }
    l.volume = juce::jlimit (0.0, 1.0, (double) v.getProperty ("volume", fallback.volume));
    l.lowKey = juce::jlimit (0, 127, (int) v.getProperty ("lowKey", 0));
    l.mono = (bool) v.getProperty ("mono", false);
    l.noPedal = (bool) v.getProperty ("noPedal", false);
    l.touch = juce::jlimit (0.0, 1.0, (double) v.getProperty ("touch", 1.0));
    auto env = v.getProperty ("envelope", {});
    if (env.isObject())
    {
        auto get = [&env] (const char* key, double fallback) { return juce::jlimit (0.0, 1.0, (double) env.getProperty (key, fallback)); };
        l.envelopeOn = (bool) env.getProperty ("isOn", false);
        l.attack = get ("attack", 0.0);
        l.hold = get ("hold", 0.0);
        l.decay = get ("decay", 0.5);
        l.sustain = get ("sustain", 1.0);
        l.release = get ("release", 0.55);
    }
    l.highKey = juce::jlimit (l.lowKey, 127, (int) v.getProperty ("highKey", 127));
    l.transpose = juce::jlimit (-24, 24, (int) v.getProperty ("transpose", 0));
    l.muted = (bool) v.getProperty ("muted", false);
    return l;
}

Session loadSession() { return loadSessionFrom (dataFolder().getChildFile ("sesion.json")); }

Session loadSessionFrom (const juce::File& file)
{
    auto root = juce::JSON::parse (file);
    if (! root.isObject()) return starterSession();

    Session s;
    if (auto* songs = root.getProperty ("songs", {}).getArray())
    {
        for (auto& v : *songs)
        {
            Song song = makeSong (v.getProperty ("title", "Sin nombre").toString(),
                                  (int) v.getProperty ("key", 0), {}, {});
            song.id = v.getProperty ("id", song.id).toString();
            song.notes = v.getProperty ("notes", "").toString();
            song.octave = juce::jlimit (-3, 3, (int) v.getProperty ("octave", 0));
            song.tempo = juce::jlimit (40, 220, (int) v.getProperty ("tempo", 72));
            song.transpose = juce::jlimit (-12, 12, (int) v.getProperty ("transpose", 0));
            if (auto* layers = v.getProperty ("layers", {}).getArray())
                for (int i = 0; i < 8 && i < layers->size(); ++i)
                    song.layers[(size_t) i] = layerFromVar (layers->getReference (i), song.layers[(size_t) i]);
            s.songs.push_back (song);
        }
    }
    if (s.songs.empty()) s.songs = starterSession().songs;
    s.selected = root.getProperty ("selected", "").toString();
    auto readSound = [] (const juce::var& v, SoundRef fallback)
    {
        if (! v.isObject()) return fallback;
        SoundRef r;
        r.kind = v.getProperty ("kind", "").toString();
        r.path = v.getProperty ("path", "").toString();
        r.preset = (int) v.getProperty ("preset", 0);
        r.name = v.getProperty ("name", "").toString();
        if (r.kind == "builtin") r = {};
        return r;
    };
    if (auto* list = root.getProperty ("bindings", {}).getArray())
    {
        for (auto& b : *list)
            s.bindings.push_back ({ b.getProperty ("kind", "cc").toString(), (int) b.getProperty ("channel", -1),
                                    (int) b.getProperty ("number", 0), b.getProperty ("action", "ignore").toString() });
    }
    else if (auto* obj = root.getProperty ("assignments", {}).getDynamicObject())
    {
        // Version 0.12 stored only CC numbers, on any channel.
        for (auto& p : obj->getProperties())
            s.bindings.push_back ({ "cc", -1, (int) p.value, p.name.toString() });
    }
    s.keyboardChannel = juce::jlimit (-1, 15, (int) root.getProperty ("keyboardChannel", -1));
    s.drumSound = readSound (root.getProperty ("drumSound", {}), s.drumSound);
    s.drumChannel = juce::jlimit (0, 15, (int) root.getProperty ("drumChannel", 9));
    s.drumVolume = juce::jlimit (0.0, 1.0, (double) root.getProperty ("drumVolume", 0.8));
    if (auto* obj = root.getProperty ("soundOctaves", {}).getDynamicObject())
        for (auto& p : obj->getProperties()) s.soundOctaves[p.name.toString()] = (int) p.value;
    if (auto* pads = root.getProperty ("fxPads", {}).getArray())
        for (int i = 0; i < juce::jmin (12, pads->size()); ++i)
        {
            auto& p = pads->getReference (i);
            auto& pad = s.fxPads[(size_t) i];
            pad.path = p.getProperty ("path", "").toString();
            pad.name = p.getProperty ("name", "").toString();
            pad.loops = (bool) p.getProperty ("loops", false);
            pad.volume = juce::jlimit (0.0, 1.0, (double) p.getProperty ("volume", 0.8));
        }
    s.fxVolume = juce::jlimit (0.0, 1.0, (double) root.getProperty ("fxVolume", 0.8));
    if (auto* files = root.getProperty ("libraryFiles", {}).getArray())
        for (auto& f : *files) s.libraryFiles.addIfNotAlreadyThere (f.toString());
    s.padPanelMode = juce::jlimit (0, 1, (int) root.getProperty ("padPanelMode", 0));
    s.interfaceScale = juce::jlimit (0, 150, (int) root.getProperty ("interfaceScale", 0));
    if (auto* categories = root.getProperty ("soundCategories", {}).getDynamicObject())
        for (auto& p : categories->getProperties()) s.soundCategories[p.name.toString()] = p.value.toString();
    if (auto* hidden = root.getProperty ("hiddenSounds", {}).getArray())
        for (auto& h : *hidden) s.hiddenSounds.addIfNotAlreadyThere (h.toString());
    s.master = juce::jlimit (0.0, 1.0, (double) root.getProperty ("master", 0.8));
    s.padVolume = juce::jlimit (0.0, 0.6, (double) root.getProperty ("padVolume", 0.18));
    s.reverb = juce::jlimit (0.0, 1.0, (double) root.getProperty ("reverb", 0.12));
    s.cutoff = juce::jlimit (500.0, 18000.0, (double) root.getProperty ("cutoff", 18000.0));
    if (auto pad = root.getProperty ("padSound", {}); pad.isObject())
    {
        s.padSound.kind = pad.getProperty ("kind", "").toString();
        s.padSound.path = pad.getProperty ("path", "").toString();
        s.padSound.preset = (int) pad.getProperty ("preset", 2);
        s.padSound.name = pad.getProperty ("name", "").toString();
        if (s.padSound.kind == "builtin") s.padSound = {};
    }
    if (auto* folders = root.getProperty ("libraryFolders", {}).getArray())
        for (auto& f : *folders) s.libraryFolders.addIfNotAlreadyThere (f.toString());

    bool found = false;
    for (auto& song : s.songs) found = found || song.id == s.selected;
    if (! found) s.selected = s.songs.front().id;
    return s;
}

bool saveSession (const Session& s)
{
    return dataFolder().getChildFile ("sesion.json").replaceWithText (sessionToJson (s));
}

juce::String sessionToJson (const Session& s)
{
    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> songs;
    for (auto& song : s.songs)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", song.id);
        o->setProperty ("title", song.title);
        o->setProperty ("key", song.key);
        o->setProperty ("notes", song.notes);
        o->setProperty ("octave", song.octave);
        o->setProperty ("tempo", song.tempo);
        o->setProperty ("transpose", song.transpose);
        juce::Array<juce::var> layers;
        for (auto& l : song.layers) layers.add (layerToVar (l));
        o->setProperty ("layers", layers);
        songs.add (juce::var (o));
    }
    root->setProperty ("songs", songs);
    root->setProperty ("selected", s.selected);
    juce::Array<juce::var> bindings;
    for (auto& b : s.bindings)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("kind", b.kind);
        o->setProperty ("channel", b.channel);
        o->setProperty ("number", b.number);
        o->setProperty ("action", b.action);
        bindings.add (juce::var (o));
    }
    root->setProperty ("bindings", bindings);
    root->setProperty ("keyboardChannel", s.keyboardChannel);
    root->setProperty ("drumChannel", s.drumChannel);
    root->setProperty ("drumVolume", s.drumVolume);
    auto* drum = new juce::DynamicObject();
    drum->setProperty ("kind", s.drumSound.kind);
    drum->setProperty ("path", s.drumSound.path);
    drum->setProperty ("preset", s.drumSound.preset);
    drum->setProperty ("name", s.drumSound.name);
    root->setProperty ("drumSound", juce::var (drum));
    auto* octaves = new juce::DynamicObject();
    for (auto& [k, v] : s.soundOctaves) octaves->setProperty (k, v);
    root->setProperty ("soundOctaves", juce::var (octaves));
    juce::Array<juce::var> hidden;
    for (auto& h : s.hiddenSounds) hidden.add (h);
    root->setProperty ("hiddenSounds", hidden);
    auto* categories = new juce::DynamicObject();
    for (auto& [k, v] : s.soundCategories) categories->setProperty (k, v);
    root->setProperty ("soundCategories", juce::var (categories));
    juce::Array<juce::var> pads;
    for (auto& pad : s.fxPads)
    {
        auto* p = new juce::DynamicObject();
        p->setProperty ("path", pad.path);
        p->setProperty ("name", pad.name);
        p->setProperty ("loops", pad.loops);
        p->setProperty ("volume", pad.volume);
        pads.add (juce::var (p));
    }
    root->setProperty ("fxPads", pads);
    root->setProperty ("fxVolume", s.fxVolume);
    juce::Array<juce::var> files;
    for (auto& f : s.libraryFiles) files.add (f);
    root->setProperty ("libraryFiles", files);
    root->setProperty ("padPanelMode", s.padPanelMode);
    root->setProperty ("interfaceScale", s.interfaceScale);
    root->setProperty ("master", s.master);
    root->setProperty ("padVolume", s.padVolume);
    root->setProperty ("reverb", s.reverb);
    root->setProperty ("cutoff", s.cutoff);
    juce::Array<juce::var> folders;
    for (auto& f : s.libraryFolders) folders.add (f);
    root->setProperty ("libraryFolders", folders);
    auto* pad = new juce::DynamicObject();
    pad->setProperty ("kind", s.padSound.kind);
    pad->setProperty ("path", s.padSound.path);
    pad->setProperty ("preset", s.padSound.preset);
    pad->setProperty ("name", s.padSound.name);
    root->setProperty ("padSound", juce::var (pad));
    return juce::JSON::toString (juce::var (root));
}
} // namespace gk
