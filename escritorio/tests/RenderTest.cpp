// Loads each kind of sound and checks that playing a note produces audio.
// Usage: gkeys_render_test <folder with test sounds>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "Sources.h"
#include "Effects.h"
#include <cmath>
#include "Library.h"
#include <algorithm>
#include <iostream>

static float renderPeak (LayerSource& source, int note)
{
    source.prepare (48000.0, 512);
    source.noteOn (note, 0.8f);
    std::vector<float> l (512), r (512);
    float peak = 0.0f;
    for (int block = 0; block < 40; ++block)
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        if (block == 20) source.noteOff (note);
        source.renderAdd (l.data(), r.data(), 512, 1.0f);
        for (int i = 0; i < 512; ++i) peak = std::max ({ peak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
    }
    return peak;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::cerr << "falta la carpeta\n"; return 2; }
    juce::File root (argv[1]);
    int failures = 0;
    auto check = [&] (const gk::SoundRef& ref, int note)
    {
        juce::String error;
        auto source = sources::create (ref, error);
        const float peak = source != nullptr ? renderPeak (*source, note) : 0.0f;
        const bool ok = source != nullptr && peak > 0.01f;
        std::cout << (ok ? "OK    " : "FALLA ") << ref.kind << " " << ref.name << " pico=" << peak
                  << (error.isNotEmpty() ? " error=" + error : juce::String()) << "\n";
        if (! ok) ++failures;
    };

    {
        juce::String error;
        if (sources::create (gk::SoundRef(), error) != nullptr) { std::cout << "FALLA un canal sin sonido creó una fuente\n"; ++failures; }
        else std::cout << "OK    canal sin sonido en silencio\n";
    }

    Library library;
    library.setFolders ({ root.getFullPathName() });
    while (library.isScanning()) juce::Thread::sleep (50);
    auto entries = library.entries();
    std::cout << "biblioteca: " << entries.size() << " sonidos\n";
    for (auto& e : entries)
    {
        std::cout << "  " << e.ref.kind << " | " << e.ref.name << " | " << e.category << " | " << e.source
                  << " | zonas=" << e.info.zones << " capas=" << e.info.velocityLayers << "\n";
        check (e.ref, 60);
    }
    const bool foundAll = std::any_of (entries.begin(), entries.end(), [] (auto& e) { return e.ref.kind == "sfz"; })
                       && std::any_of (entries.begin(), entries.end(), [] (auto& e) { return e.ref.kind == "wav"; })
                       && std::any_of (entries.begin(), entries.end(), [] (auto& e) { return e.ref.kind == "sf2"; });
    if (! foundAll) { std::cout << "FALLA no se encontraron los tres formatos\n"; ++failures; }

    // Every channel effect must stay finite and keep the sound audible.
    for (int type = 1; type < gk::effectTypeCount; ++type)
    {
        ChannelEffects fx;
        fx.prepare (48000.0, 512);
        std::array<gk::EffectSlot, 3> slots;
        slots[0] = { type, true, 0.8 };
        std::vector<float> l (512), r (512);
        float peak = 0.0f;
        bool finite = true;
        for (int block = 0; block < 400; ++block)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float t = (float) (block * 512 + i) / 48000.0f;
                const float v = block < 100 ? 0.4f * std::sin (6.2831853f * 220.0f * t) : 0.0f;
                l[(size_t) i] = r[(size_t) i] = v;
            }
            fx.process (l.data(), r.data(), 512, slots, 90);
            for (int i = 0; i < 512; ++i)
            {
                finite = finite && std::isfinite (l[(size_t) i]) && std::isfinite (r[(size_t) i]);
                peak = juce::jmax (peak, std::abs (l[(size_t) i]));
            }
        }
        const bool ok = finite && peak > 0.05f && peak < 4.0f;
        std::cout << (ok ? "OK    " : "FALLA ") << "efecto " << gk::effectLabel (type) << " pico=" << peak << "\n";
        if (! ok) ++failures;
    }

    // Changing the effect while sound is playing must not click.
    {
        ChannelEffects fx;
        fx.prepare (48000.0, 512);
        std::array<gk::EffectSlot, 3> slots;
        slots[0] = { gk::fxHall, true, 0.6 };
        std::vector<float> l (512), r (512);
        float last = 0.0f, worst = 0.0f, steady = 0.0f;
        for (int block = 0; block < 300; ++block)
        {
            if (block == 100) slots[0] = { gk::fxDelay, true, 0.6 };
            if (block == 200) slots[0].on = false;
            for (int i = 0; i < 512; ++i)
            {
                const float t = (float) (block * 512 + i) / 48000.0f;
                l[(size_t) i] = r[(size_t) i] = 0.3f * std::sin (6.2831853f * 110.0f * t);
            }
            fx.process (l.data(), r.data(), 512, slots, 90);
            for (int i = 0; i < 512; ++i)
            {
                const float jump = std::abs (l[(size_t) i] - last);
                if (block > 2 && block < 99) steady = juce::jmax (steady, jump);
                if ((block >= 99 && block <= 102) || (block >= 199 && block <= 202)) worst = juce::jmax (worst, jump);
                last = l[(size_t) i];
            }
        }
        const bool ok = worst <= steady * 1.5f + 0.01f;
        std::cout << (ok ? "OK    " : "FALLA ") << "cambio de efecto sin golpes, salto=" << worst << " normal=" << steady << "\n";
        if (! ok) ++failures;
    }

    // A session written to a file and read back keeps everything.
    {
        gk::Session original;
        gk::Song song;
        song.title = "Prueba de sesión";
        song.tempo = 84;
        song.layers[0].sound = { "sf2", "/no/existe/Piano.sf2", 3, "Piano" };
        song.layers[0].effects[0] = gk::effectDefaults (gk::fxRotator);
        song.layers[0].envelopeOn = true;
        song.layers[0].attack = 0.4;
        original.songs.push_back (song);
        original.fxPads[2].path = "/no/existe/Clap.wav";
        original.fxPads[2].name = "Clap";
        auto temp = juce::File::createTempFile ("json");
        temp.replaceWithText (gk::sessionToJson (original));
        auto loaded = gk::loadSessionFrom (temp);
        temp.deleteFile();
        const bool ok = loaded.songs.size() == 1 && loaded.songs[0].title == song.title && loaded.songs[0].tempo == 84
                        && loaded.songs[0].layers[0].sound.preset == 3 && loaded.songs[0].layers[0].effects[0].type == gk::fxRotator
                        && loaded.songs[0].layers[0].envelopeOn && std::abs (loaded.songs[0].layers[0].attack - 0.4) < 1e-9
                        && loaded.fxPads[2].name == "Clap";
        // The same through a .gkeys zip.
        auto zipFile = juce::File::createTempFile ("gkeys");
        {
            juce::ZipFile::Builder zip;
            const auto json = gk::sessionToJson (original);
            zip.addEntry (new juce::MemoryInputStream (json.toRawUTF8(), json.getNumBytesAsUTF8(), true), 9, "sesion.json", juce::Time::getCurrentTime());
            juce::FileOutputStream out (zipFile);
            zip.writeToStream (out, nullptr);
        }
        juce::ZipFile reader (zipFile);
        std::unique_ptr<juce::InputStream> in (reader.createStreamForEntry (0));
        auto back = juce::File::createTempFile ("json");
        { juce::FileOutputStream out (back); if (in != nullptr) out.writeFromInputStream (*in, -1); }
        const bool zipOk = gk::loadSessionFrom (back).songs.size() == 1;
        back.deleteFile();
        zipFile.deleteFile();
        std::cout << (ok && zipOk ? "OK    " : "FALLA ") << "exportar e importar la sesion\n";
        if (! zipOk) ++failures;
        if (! ok) ++failures;
    }

    std::cout << "nota c#4=" << sources::parseNoteName ("c#4") << " Db3=" << sources::parseNoteName ("Db3")
              << " A0=" << sources::parseNoteName ("A0") << " bb2=" << sources::parseNoteName ("bb2") << "\n";
    if (sources::parseNoteName ("c#4") != 61 || sources::parseNoteName ("Db3") != 49 || sources::parseNoteName ("A0") != 21
        || sources::parseNoteName ("bb2") != 46) ++failures;
    std::cout << (failures == 0 ? "TODO BIEN\n" : "HAY FALLAS\n");
    return failures == 0 ? 0 : 1;
}
