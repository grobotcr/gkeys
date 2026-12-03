#include "Model.h"

namespace gk
{
const char* const stripNames[8] = { "PIANO", "PAD", "PIANO 2", "B. PAD", "SHIMMER", "H. PAD", "ARP", "LEAD" };

const char* const actionIds[actionCount] = { "master", "layerOne", "layerTwo", "layerThree", "layerFour",
                                             "layerFive", "layerSix", "layerSeven", "layerEight",
                                             "padVolume", "nextSong", "previousSong", "padToggle",
                                             "octaveDown", "octaveUp", "transposeDown", "transposeUp" };

juce::String builtinName (int preset)
{
    switch (preset)
    {
        case 1:  return juce::String::fromUTF8 ("Piano eléctrico");
        case 2:  return juce::String::fromUTF8 ("Pad atmosférico");
        default: return juce::String::fromUTF8 ("Piano cálido");
    }
}

SoundRef builtinSound (int preset)
{
    SoundRef s;
    s.kind = "builtin";
    s.preset = juce::jlimit (0, builtinCount - 1, preset);
    s.name = builtinName (s.preset);
    return s;
}

juce::String soundName (const SoundRef& s)
{
    if (s.name.isNotEmpty()) return s.name;
    if (s.kind == "builtin") return builtinName (s.preset);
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
    for (int i = 0; i < 8; ++i)
        if (id == actionIds[i + 1])
            return "Capa " + juce::String (i + 1) + juce::String::fromUTF8 (" · ") + stripNames[i];
    if (id == "master")       return "Volumen general";
    if (id == "padVolume")    return "Volumen de pad";
    if (id == "nextSong")     return juce::String::fromUTF8 ("Canción siguiente");
    if (id == "previousSong") return juce::String::fromUTF8 ("Canción anterior");
    if (id == "padToggle")    return "Activar / detener pad";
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
    const int extras[6] = { 0, 2, 2, 2, 1, 1 };
    for (int i = 0; i < 6; ++i)
    {
        Layer l;
        l.sound = builtinSound (extras[i]);
        s.layers[(size_t) i + 2] = l;
    }
    return s;
}

Session starterSession()
{
    Session s;
    auto layer = [] (int preset, double volume) { Layer l; l.sound = builtinSound (preset); l.volume = volume; return l; };
    s.songs.push_back (makeSong ("Piano + ambiente", 0, layer (0, 0.85), layer (2, 0.32)));
    s.songs.push_back (makeSong (juce::String::fromUTF8 ("Momento de oración"), 7, layer (1, 0.75), layer (2, 0.48)));
    s.songs.push_back (makeSong (juce::String::fromUTF8 ("Cierre / ministración"), 2, layer (2, 0.65), layer (0, 0.64)));
    s.selected = s.songs.front().id;
    return s;
}

juce::File dataFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("G-KEYS");
    dir.createDirectory();
    return dir;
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
    o->setProperty ("lowKey", l.lowKey);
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
        l.sound.kind = sound.getProperty ("kind", "builtin").toString();
        l.sound.path = sound.getProperty ("path", "").toString();
        l.sound.preset = (int) sound.getProperty ("preset", 0);
        l.sound.name = sound.getProperty ("name", "").toString();
        if (l.sound.kind == "builtin") l.sound = builtinSound (l.sound.preset);
    }
    else
    {
        // Sessions from version 0.11 stored only the built-in instrument number.
        l.sound = builtinSound ((int) v.getProperty ("instrument", fallback.sound.preset));
    }
    l.volume = juce::jlimit (0.0, 1.0, (double) v.getProperty ("volume", fallback.volume));
    l.lowKey = juce::jlimit (0, 127, (int) v.getProperty ("lowKey", 0));
    l.highKey = juce::jlimit (l.lowKey, 127, (int) v.getProperty ("highKey", 127));
    l.transpose = juce::jlimit (-24, 24, (int) v.getProperty ("transpose", 0));
    l.muted = (bool) v.getProperty ("muted", false);
    return l;
}

Session loadSession()
{
    auto file = dataFolder().getChildFile ("sesion.json");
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
            song.transpose = juce::jlimit (-12, 12, (int) v.getProperty ("transpose", 0));
            if (auto* layers = v.getProperty ("layers", {}).getArray())
                for (int i = 0; i < 8 && i < layers->size(); ++i)
                    song.layers[(size_t) i] = layerFromVar (layers->getReference (i), song.layers[(size_t) i]);
            s.songs.push_back (song);
        }
    }
    if (s.songs.empty()) s.songs = starterSession().songs;
    s.selected = root.getProperty ("selected", "").toString();
    if (auto* obj = root.getProperty ("assignments", {}).getDynamicObject())
        for (auto& p : obj->getProperties())
            s.assignments[p.name.toString()] = (int) p.value;
    s.master = juce::jlimit (0.0, 1.0, (double) root.getProperty ("master", 0.8));
    s.padVolume = juce::jlimit (0.0, 0.6, (double) root.getProperty ("padVolume", 0.18));
    s.reverb = juce::jlimit (0.0, 1.0, (double) root.getProperty ("reverb", 0.12));
    s.cutoff = juce::jlimit (500.0, 18000.0, (double) root.getProperty ("cutoff", 18000.0));
    if (auto pad = root.getProperty ("padSound", {}); pad.isObject())
    {
        s.padSound.kind = pad.getProperty ("kind", "builtin").toString();
        s.padSound.path = pad.getProperty ("path", "").toString();
        s.padSound.preset = (int) pad.getProperty ("preset", 2);
        s.padSound.name = pad.getProperty ("name", "").toString();
        if (s.padSound.kind == "builtin") s.padSound = builtinSound (s.padSound.preset);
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
        o->setProperty ("transpose", song.transpose);
        juce::Array<juce::var> layers;
        for (auto& l : song.layers) layers.add (layerToVar (l));
        o->setProperty ("layers", layers);
        songs.add (juce::var (o));
    }
    root->setProperty ("songs", songs);
    root->setProperty ("selected", s.selected);
    auto* assignments = new juce::DynamicObject();
    for (auto& [id, cc] : s.assignments) assignments->setProperty (id, cc);
    root->setProperty ("assignments", juce::var (assignments));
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
    return dataFolder().getChildFile ("sesion.json").replaceWithText (juce::JSON::toString (juce::var (root)));
}
} // namespace gk
