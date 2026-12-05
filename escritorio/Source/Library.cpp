#include "Library.h"
#include <juce_events/juce_events.h>
#include <algorithm>
#include <map>

Library::Library() : juce::Thread ("G-KEYS biblioteca") {}

Library::~Library()
{
    alive->store (false);
    stopThread (4000);
}

void Library::setFolders (const juce::StringArray& f, const juce::StringArray& hidden, const juce::StringArray& files)
{
    stopThread (4000);
    {
        const juce::ScopedLock sl (lock);
        folders = f;
        hiddenKeys = hidden;
        singleFiles = files;
    }
    startThread (juce::Thread::Priority::low);
}

std::vector<LibraryEntry> Library::entries() const
{
    const juce::ScopedLock sl (lock);
    return found;
}

juce::String Library::guessCategory (const juce::String& text)
{
    const auto t = text.toLowerCase();
    auto any = [&t] (std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (t.contains (juce::String::fromUTF8 (w))) return true;
        return false;
    };
    if (any ({ "drum", "kit", "perc", "batería", "bateria", "808", "909" })) return juce::String::fromUTF8 ("Percusión");
    if (any ({ "rhodes", "wurli", "e-piano", "epiano", "electric", "eléctrico", " ep", "organ", "órgano", "organo", "clav", "keys", "dx" })) return "Keys";
    if (any ({ "piano", "grand", "upright", "felt" })) return "Pianos";
    if (any ({ "pad", "ambient", "ambiente", "atmos", "shimmer", "swell", "drone", "texture" })) return "Pads";
    if (any ({ "synth", "lead", "bass", "pluck", "arp", "saw", "square", "analog" })) return "Synth";
    if (any ({ "string", "violin", "viola", "cello", "cuerda", "violín", "orchestra", "orquesta", "ensemble" })) return "Cuerdas";
    return "Otros";
}

void Library::run()
{
    juce::StringArray roots, hidden, singles;
    {
        const juce::ScopedLock sl (lock);
        roots = folders;
        hidden = hiddenKeys;
        singles = singleFiles;
    }
    // The same file in two folders (same name and size) is listed once.
    std::map<juce::String, bool> seenFiles;
    auto firstTime = [&seenFiles] (const juce::File& f)
    {
        const auto signature = f.getFileName().toLowerCase() + "#" + juce::String (f.getSize());
        if (seenFiles[signature]) return false;
        seenFiles[signature] = true;
        return true;
    };

    std::vector<LibraryEntry> result;

    int visited = 0;
    for (auto& rootPath : roots)
    {
        juce::File root (rootPath);
        if (! root.isDirectory()) continue;
        std::map<juce::String, int> audioPerFolder;
        std::map<juce::String, bool> folderHasSfz; // folders an SFZ already uses

        for (const auto& item : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
        {
            if (threadShouldExit()) return;
            if (++visited > 60000) break;
            auto file = item.getFile();
            const auto folderKey = file.getParentDirectory().getFullPathName();
            const auto display = file.getParentDirectory().getRelativePathFrom (root.getParentDirectory());

            if (file.hasFileExtension ("sf2"))
            {
                if (! firstTime (file)) continue;
                auto presets = sources::readSf2Presets (file);
                for (auto& p : presets)
                {
                    LibraryEntry e;
                    e.ref.kind = "sf2";
                    e.ref.path = file.getFullPathName();
                    e.ref.preset = p.bank * 128 + p.program;
                    e.ref.name = presets.size() == 1 ? file.getFileNameWithoutExtension()
                                                     : file.getFileNameWithoutExtension() + juce::String::fromUTF8 (" · ") + p.name;
                    e.category = p.bank >= 128 ? juce::String::fromUTF8 ("Percusión") : guessCategory (e.ref.name);
                    e.source = display;
                    e.bytes = file.getSize();
                    e.note = presets.size() == 1 ? juce::String ("Banco SF2.")
                                                 : "Preset " + juce::String (p.program + 1) + " de un banco SF2 con " + juce::String ((int) presets.size()) + " sonidos.";
                    result.push_back (e);
                }
            }
            else if (file.hasFileExtension ("sfz"))
            {
                folderHasSfz[folderKey] = true;
                if (! firstTime (file)) continue;
                juce::String error;
                std::vector<juce::File> samples;
                auto zones = sources::parseSfz (file, error, &samples);
                if (zones.empty()) continue;
                LibraryEntry e;
                e.ref.kind = "sfz";
                e.ref.path = file.getFullPathName();
                e.ref.name = file.getFileNameWithoutExtension();
                e.category = guessCategory (file.getFullPathName());
                e.source = display;
                e.info = sources::describe (zones);
                e.hasInfo = true;
                std::map<juce::String, bool> counted;
                for (auto& s : samples)
                {
                    folderHasSfz[s.getParentDirectory().getFullPathName()] = true;
                    if (! counted[s.getFullPathName()]) { counted[s.getFullPathName()] = true; e.bytes += s.getSize(); }
                }
                e.note = "Instrumento SFZ.";
                result.push_back (e);
            }
            else if (sources::isAudioFile (file))
            {
                audioPerFolder[folderKey]++;
            }
        }

        for (auto& [folderPath, count] : audioPerFolder)
        {
            if (threadShouldExit()) return;
            if (count < 2 || folderHasSfz[folderPath]) continue;
            juce::File folder (folderPath);
            std::vector<juce::File> files;
            auto zones = sources::mapSampleFolder (folder, files);
            if (zones.empty()) continue;
            LibraryEntry e;
            e.ref.kind = "wav";
            e.ref.path = folderPath;
            e.ref.name = folder.getFileName();
            e.category = guessCategory (folderPath);
            e.source = folder.getParentDirectory().getRelativePathFrom (root.getParentDirectory());
            e.info = sources::describe (zones);
            e.hasInfo = true;
            for (auto& f : files) e.bytes += f.getSize();
            e.note = juce::String::fromUTF8 ("Carpeta de muestras. G-KEYS leyó la nota de cada archivo por su nombre.");
            result.push_back (e);
        }
    }

    // Sounds added one by one.
    for (auto& path : singles)
    {
        if (threadShouldExit()) return;
        juce::File file (path);
        if (! file.existsAsFile() || ! firstTime (file)) continue;
        const auto display = juce::String::fromUTF8 ("Archivos agregados");
        if (file.hasFileExtension ("sf2"))
        {
            auto presets = sources::readSf2Presets (file);
            for (auto& p : presets)
            {
                LibraryEntry e;
                e.ref.kind = "sf2";
                e.ref.path = file.getFullPathName();
                e.ref.preset = p.bank * 128 + p.program;
                e.ref.name = presets.size() == 1 ? file.getFileNameWithoutExtension()
                                                 : file.getFileNameWithoutExtension() + juce::String::fromUTF8 (" · ") + p.name;
                e.category = p.bank >= 128 ? juce::String::fromUTF8 ("Percusión") : guessCategory (e.ref.name);
                e.source = display;
                e.bytes = file.getSize();
                e.note = "Banco SF2.";
                result.push_back (e);
            }
        }
        else if (file.hasFileExtension ("sfz"))
        {
            juce::String error;
            std::vector<juce::File> samples;
            auto zones = sources::parseSfz (file, error, &samples);
            if (zones.empty()) continue;
            LibraryEntry e;
            e.ref.kind = "sfz";
            e.ref.path = file.getFullPathName();
            e.ref.name = file.getFileNameWithoutExtension();
            e.category = guessCategory (file.getFullPathName());
            e.source = display;
            e.info = sources::describe (zones);
            e.hasInfo = true;
            for (auto& s : samples) e.bytes += s.getSize();
            e.note = "Instrumento SFZ.";
            result.push_back (e);
        }
        else if (sources::isAudioFile (file))
        {
            std::vector<juce::File> files;
            auto zones = sources::mapSampleFolder (file, files);
            if (zones.empty()) continue;
            LibraryEntry e;
            e.ref.kind = "wav";
            e.ref.path = file.getFullPathName();
            e.ref.name = file.getFileNameWithoutExtension();
            e.category = guessCategory (file.getFullPathName());
            e.source = display;
            e.info = sources::describe (zones);
            e.hasInfo = true;
            e.bytes = file.getSize();
            e.note = juce::String::fromUTF8 ("Una muestra de audio, repartida en todo el teclado.");
            result.push_back (e);
        }
    }

    result.erase (std::remove_if (result.begin(), result.end(),
                                  [&hidden] (const LibraryEntry& e) { return hidden.contains (gk::soundKey (e.ref)); }),
                  result.end());
    std::stable_sort (result.begin(), result.end(),
                      [] (const LibraryEntry& a, const LibraryEntry& b) { return a.ref.name.compareNatural (b.ref.name) < 0; });
    {
        const juce::ScopedLock sl (lock);
        found = std::move (result);
    }
    auto stillAlive = alive;
    juce::MessageManager::callAsync ([this, stillAlive] { if (stillAlive->load() && onChanged) onChanged(); });
}
