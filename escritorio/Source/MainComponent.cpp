#include "MainComponent.h"
#include <tuple>
#include "Dialogs.h"
#include "AndroidSupport.h"

static void drawChevron (juce::Graphics& g, juce::Rectangle<float> r, bool right)
{
    juce::Path p;
    const auto c = r.getCentre();
    const float s = 6.0f, d = right ? 1.0f : -1.0f;
    p.startNewSubPath (c.x - 3.0f * d, c.y - s);
    p.lineTo (c.x + 3.0f * d, c.y);
    p.lineTo (c.x - 3.0f * d, c.y + s);
    g.setColour (GK::text);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

MainComponent::MainComponent()
{
    session = gk::loadSession();
    if (platform::isAndroid)
    {
        auto folder = platform::androidSoundsFolder();
        folder.createDirectory();
        session.libraryFolders = { folder.getFullPathName() };
    }

    prev.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r) { drawChevron (g, r, false); };
    next.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r) { drawChevron (g, r, true); };
    prev.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    prev.setTitle (juce::String::fromUTF8 ("Canción anterior"));
    next.setTitle (juce::String::fromUTF8 ("Canción siguiente"));

    for (auto* tab : { &mixTab, &notesTab })
    {
        tab->outline = false;
        tab->radius = 4.0f;
        addAndMakeVisible (tab);
    }
    mixTab.onClick = [this] { setShowingNotes (false); };
    notesTab.onClick = [this] { setShowingNotes (true); };

    panicButton.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (GK::panic);
        g.fillRoundedRectangle (r.getX() + 14.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f, 2.0f);
    };
    panicButton.justification = juce::Justification::centredLeft;
    panicButton.textInset = 32;
    panicButton.fontSize = 13.0f;
    panicButton.onClick = [this] { padKey = -1; engine.panic(); refresh(); };

    menuButton.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (GK::text);
        for (int i = -1; i <= 1; ++i)
            g.fillRoundedRectangle (r.getCentreX() - 8.0f, r.getCentreY() + (float) i * 5.0f - 1.0f, 16.0f, 2.0f, 1.0f);
    };
    menuButton.setTitle ("Ajustes");
    menuButton.onClick = [this] { showMenu(); };

    for (auto* b : { &octaveDown, &octaveUp })
    {
        b->fontSize = 22.0f;
        b->radius = 5.0f;
        addAndMakeVisible (b);
    }
    octaveDown.onClick = [this] { shiftOctave (-1); };
    octaveUp.onClick = [this] { shiftOctave (1); };
    transposeButton.fill = juce::Colours::transparentBlack;
    transposeButton.outline = false;
    transposeButton.onClick = [this] { showTransposeMenu(); };
    transposeButton.setTitle ("Transponer: elegir tono");
    addAndMakeVisible (transposeButton);
    tempoButton.fill = juce::Colours::transparentBlack;
    tempoButton.outline = false;
    tempoButton.onClick = [this] { showTempoMenu(); };
    tempoButton.setTitle ("Tempo de la canción");
    addAndMakeVisible (tempoButton);
    octaveDown.setTitle ("Bajar octava");
    octaveUp.setTitle ("Subir octava");

    padSoundButton.fontSize = 14.0f;
    padSoundButton.justification = juce::Justification::centredLeft;
    padSoundButton.textInset = 12;
    padSoundButton.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path p;
        p.startNewSubPath (r.getRight() - 18.0f, r.getCentreY() - 5.0f);
        p.lineTo (r.getRight() - 13.0f, r.getCentreY());
        p.lineTo (r.getRight() - 18.0f, r.getCentreY() + 5.0f);
        g.setColour (GK::muted);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    };
    padSoundButton.onClick = [this] { openLibrary (8); };
    addAndMakeVisible (padSoundButton);

    addButton.outline = false;
    addButton.fill = juce::Colours::transparentBlack;
    addButton.ink = GK::accent;
    addButton.onClick = [this] { addSong(); };

    for (auto* status : { &midiStatus, &audioStatus })
    {
        status->fontSize = 13.0f;
        status->justification = juce::Justification::centredLeft;
        status->textInset = 26;
        addAndMakeVisible (status);
    }
    midiStatus.onClick = [this] { openMidiLearn(); };
    audioStatus.onClick = [this] { openAudioSettings(); };

    for (auto* c : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &panicButton,
                     (juce::Component*) &menuButton, (juce::Component*) &addButton })
        addAndMakeVisible (c);

    master.setValue (session.master);
    master.onChange = [this] (double v) { session.master = v; engine.setMaster (v); save(); repaint (masterBox); };
    padLevel.setRange (0.0, 0.6);
    padLevel.setValue (session.padVolume);
    padLevel.fill = GK::accent;
    padLevel.onChange = [this] (double v) { session.padVolume = v; engine.setPadLevel (v); save(); repaint (padPanel); };
    reverb.setValue (session.reverb);
    reverb.onChange = [this] (double v) { session.reverb = v; engine.setReverb (v); save(); repaint (effectsArea); };
    brightness.setRange (500.0, 18000.0);
    brightness.setValue (session.cutoff);
    brightness.onChange = [this] (double v) { session.cutoff = v; engine.setCutoff (v); save(); repaint (effectsArea); };
    for (auto* f : { &master, &padLevel, &reverb, &brightness }) addAndMakeVisible (f);

    for (int k = 0; k < 12; ++k)
    {
        auto* f = fxButtons.add (new FxPadButton());
        f->number = k + 1;
        f->onTap = [this, k] { tapFx (k); };
        f->onMenu = [this, k] { showFxMenu (k); };
        f->setTitle ("Efecto " + juce::String (k + 1));
        addChildComponent (f);
    }
    for (auto* b : { &padsModeButton, &fxModeButton })
    {
        b->fontSize = 11.0f;
        b->radius = 5.0f;
        addAndMakeVisible (b);
    }
    padsModeButton.onClick = [this] { setPadPanelMode (0); };
    fxModeButton.onClick = [this] { setPadPanelMode (1); };
    fxLevelFader.fill = GK::accent;
    fxLevelFader.setValue (session.fxVolume);
    fxLevelFader.onChange = [this] (double v) { session.fxVolume = v; engine.setFxLevel (v); save(); repaint (padPanel); };
    addChildComponent (fxLevelFader);
    engine.setFxLevel (session.fxVolume);
    for (int k = 0; k < 12; ++k)
    {
        const auto& pad = session.fxPads[(size_t) k];
        if (! pad.isEmpty()) { engine.loadFx (k, juce::File (pad.path)); engine.setFxPadVolume (k, pad.volume); }
    }
    engine.onFxChanged = [this] { refreshFx(); };

    for (int k = 0; k < 12; ++k)
    {
        auto* b = padKeys.add (new FlatButton (gk::noteName (k)));
        b->fontSize = 15.0f;
        b->radius = 5.0f;
        b->onClick = [this, k] { togglePad (k); };
        addAndMakeVisible (b);
    }

    for (int i = 0; i < 8; ++i)
    {
        auto* s = strips.add (new ChannelStrip (i));
        s->onEdit = [this] { openEditor(); };
        s->onChooseSound = [this, i] { openLibrary (i); };
        s->onVolume = [this, i] (double v)
        {
            if (auto* song = current()) { auto copy = *song; copy.layers[(size_t) i].volume = v; update (copy, false); }
        };
        s->onToggleEffect = [this, i] (int slot)
        {
            editLayer (i, [slot] (gk::Layer& l)
            {
                if (slot == 0) l.midiEffect.on = ! l.midiEffect.on;
                else l.effects[(size_t) slot - 1].on = ! l.effects[(size_t) slot - 1].on;
            });
        };
        s->onOpenEffect = [this, i] (int slot, juce::Rectangle<int> area) { showEffectMenu (i, slot, area); };
        s->onOptions = [this, i] (juce::Rectangle<int> area) { showChannelOptions (i, area); };
        s->onEffectAmount = [this, i] (int slot, double amount)
        {
            editLayer (i, [slot, amount] (gk::Layer& l)
            {
                auto& fx = l.effects[(size_t) slot - 1];
                gk::setEffectValue (fx, gk::effectParams (fx.type).front().field, amount);
            });
        };
        s->onToggle = [this, i]
        {
            if (auto* song = current())
            {
                auto copy = *song;
                copy.layers[(size_t) i].muted = ! copy.layers[(size_t) i].muted;
                update (copy, false);
            }
        };
        addAndMakeVisible (s);
    }

    songList.onSelect = [this] (int row) { select (row); };
    songList.onEdit = [this] (int row) { select (row); openEditor(); };
    songList.onDelete = [this] (int row)
    {
        if (session.songs.size() <= 1) return;
        session.songs.erase (session.songs.begin() + row);
        if (current() == nullptr) select (0);
        save();
        refresh();
    };
    songList.onMove = [this] (int row, int delta)
    {
        const int to = row + delta;
        if (to < 0 || to >= (int) session.songs.size()) return;
        std::swap (session.songs[(size_t) row], session.songs[(size_t) to]);
        save();
        refresh();
    };
    songViewport.setViewedComponent (&songList, false);
    songViewport.setScrollBarsShown (true, false);
    songViewport.setScrollBarThickness (6);
    addAndMakeVisible (songViewport);

    keyboard.onNote = [this] (int note) { engine.previewNote (note); };
    keyboard.onZone = [this] (int layer, int low, int high)
    {
        editLayer (layer, [low, high] (gk::Layer& l) { l.lowKey = low; l.highKey = high; });
    };
    addAndMakeVisible (keyboard);

    notes.setMultiLine (true);
    notes.setReturnKeyStartsNewLine (true);
    notes.setFont (GK::font (22.0f));
    notes.setColour (juce::TextEditor::backgroundColourId, GK::well);
    notes.setColour (juce::TextEditor::textColourId, juce::Colour (0xfff2f2f2));
    notes.setColour (juce::TextEditor::outlineColourId, GK::line);
    notes.setColour (juce::TextEditor::focusedOutlineColourId, GK::accent);
    notes.setIndents (14, 14);
    notes.onTextChange = [this]
    {
        if (auto* song = current()) { auto copy = *song; copy.notes = notes.getText(); update (copy, false); }
    };
    addChildComponent (notes);

    engine.onEvent = [this] (const gk::MidiEventInfo& e) { handleEvent (e); };
    engine.onStatusChanged = [this]
    {
        padSoundButton.setButtonText (engine.padStatus() == "loading" ? juce::String::fromUTF8 ("Cargando…")
                                                                      : gk::soundName (session.padSound));
        if (auto* song = current())
            for (int i = 0; i < 8; ++i) strips[i]->setLayer (song->layers[(size_t) i], engine.layerStatus (i));
    };

    library.onChanged = [this]
    {
        libraryView.refreshEntries();
        // Sounds that live at another path on this computer are found again.
        if (relinkSounds()) { save(); applyWholeSession(); }
    };
    libraryView.setFolders (session.libraryFolders);
    libraryView.onClose = [this] { libraryView.setVisible (false); };
    libraryView.onAudition = [this] (const gk::SoundRef& ref) { engine.auditionSound (ref); };
    libraryView.onFoldersChanged = [this] (const juce::StringArray& folders)
    {
        session.libraryFolders = folders;
        save();
        library.setFolders (folders, session.hiddenSounds, session.libraryFiles);
    };
    libraryView.octaveFor = [this] (const gk::SoundRef& ref) { return soundOctave (ref); };
    libraryView.onShiftOctave = [this] (const gk::SoundRef& ref, int delta)
    {
        const auto key = gk::soundKey (ref);
        const int value = delta == 0 ? 0 : juce::jlimit (-4, 4, soundOctave (ref) + delta);
        if (value == 0) session.soundOctaves.erase (key);
        else session.soundOctaves[key] = value;
        save();
        pushShifts();
    };
    libraryView.onFilesAdded = [this] (const juce::StringArray& paths)
    {
        for (auto& p : paths) session.libraryFiles.addIfNotAlreadyThere (p);
        // A file that had been removed comes back when added again.
        for (auto& p : paths)
            for (int i = session.hiddenSounds.size(); --i >= 0;)
                if (session.hiddenSounds[i].contains (p)) session.hiddenSounds.remove (i);
        save();
        library.setFolders (session.libraryFolders, session.hiddenSounds, session.libraryFiles);
    };
    libraryView.categoryFor = [this] (const gk::SoundRef& ref)
    {
        auto it = session.soundCategories.find (gk::soundKey (ref));
        return it != session.soundCategories.end() ? it->second : juce::String();
    };
    libraryView.onSetCategory = [this] (const gk::SoundRef& ref, const juce::String& name)
    {
        if (name.isEmpty()) session.soundCategories.erase (gk::soundKey (ref));
        else session.soundCategories[gk::soundKey (ref)] = name;
        save();
    };
    libraryView.onHide = [this] (const gk::SoundRef& ref)
    {
        // A file added on its own leaves the list; a sound inside a folder is hidden.
        if (ref.kind != "sf2" && session.libraryFiles.contains (ref.path)) session.libraryFiles.removeString (ref.path);
        else session.hiddenSounds.addIfNotAlreadyThere (gk::soundKey (ref));
        save();
        library.setFolders (session.libraryFolders, session.hiddenSounds, session.libraryFiles);
    };
    libraryView.onRescan = [this]
    {
        if (platform::isAndroid) platform::androidSoundsFolder().createDirectory();
        library.setFolders (session.libraryFolders, session.hiddenSounds, session.libraryFiles);
    };
    libraryView.onLoad = [this] (int strip, const gk::SoundRef& ref)
    {
        if (strip == 9)
        {
            session.drumSound = ref;
            engine.setDrumSound (ref);
            save();
            pushShifts();
            libraryView.setVisible (false);
            return;
        }
        if (strip == 8)
        {
            session.padSound = ref;
            engine.setPadSound (ref);
            save();
            pushShifts();
            libraryView.setVisible (false);
            refresh();
            return;
        }
        if (auto* song = current())
        {
            auto copy = *song;
            auto& layer = copy.layers[(size_t) strip];
            layer.sound = ref;
            if (layer.volume <= 0.001) layer.volume = 0.7;
            layer.muted = false;
            update (copy, true);
        }
        libraryView.setVisible (false);
    };
    addChildComponent (libraryView);
    library.setFolders (session.libraryFolders, session.hiddenSounds, session.libraryFiles);
    engine.setMaster (session.master);
    engine.setPadLevel (session.padVolume);
    engine.setReverb (session.reverb);
    engine.setCutoff (session.cutoff);
    engine.setPadSound (session.padSound);
    engine.setDrumSound (session.drumSound);
    engine.setDrumVolume (session.drumVolume);
    if (auto* song = current()) engine.loadSong (*song);
    pushRouting();
    pushShifts();

    setShowingNotes (false);
    refresh();
    setWantsKeyboardFocus (true);
    setSize (1180, 796);
    applyInterfaceScale (false);
    startTimer (200);
    setPadPanelMode (session.padPanelMode);

    if (engine.errorText.isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Revisa el audio", engine.errorText);
}

MainComponent::~MainComponent()
{
    stopTimer();
    save();
}

// MARK: - Session

gk::Song* MainComponent::current()
{
    for (auto& s : session.songs)
        if (s.id == session.selected) return &s;
    return nullptr;
}

int MainComponent::currentIndex() const
{
    for (size_t i = 0; i < session.songs.size(); ++i)
        if (session.songs[i].id == session.selected) return (int) i;
    return 0;
}

void MainComponent::select (int index)
{
    if (index < 0 || index >= (int) session.songs.size()) return;
    session.selected = session.songs[(size_t) index].id;
    engine.loadSong (session.songs[(size_t) index]);
    pushShifts();
    save();
    refresh();
}

void MainComponent::step (int delta) { select (currentIndex() + delta); }

void MainComponent::shiftOctave (int delta)
{
    if (auto* song = current())
    {
        auto copy = *song;
        copy.octave = juce::jlimit (-3, 3, copy.octave + delta);
        update (copy, false);
    }
}

void MainComponent::shiftTranspose (int delta)
{
    if (auto* song = current())
    {
        auto copy = *song;
        copy.transpose = juce::jlimit (-12, 12, copy.transpose + delta);
        update (copy, false);
    }
}

void MainComponent::addSong()
{
    auto song = current() != nullptr ? *current() : gk::starterSession().songs.front();
    song.id = juce::Uuid().toString();
    song.title = juce::String::fromUTF8 ("Nueva canción");
    song.notes = {};
    session.songs.push_back (song);
    select ((int) session.songs.size() - 1);
    openEditor();
}

void MainComponent::update (const gk::Song& song, bool reload)
{
    for (auto& s : session.songs)
        if (s.id == song.id)
        {
            s = song;
            if (s.id == session.selected)
            {
                if (reload) engine.loadSong (s);
                else engine.updateSong (s);
                pushShifts();
            }
        }
    save();
    refresh();
}

void MainComponent::save() { gk::saveSession (session); }

void MainComponent::refresh()
{
    auto* song = current();
    songList.setSongs (session.songs, session.selected);
    songList.setSize (songViewport.getMaximumVisibleWidth(), juce::jmax (1, (int) session.songs.size() * SongList::rowHeight));
    for (int i = 0; i < 8; ++i)
    {
        strips[i]->setVisible (song != nullptr && ! showingNotes);
        if (song != nullptr) strips[i]->setLayer (song->layers[(size_t) i], engine.layerStatus (i));
    }
    for (int k = 0; k < 12; ++k)
    {
        auto* b = padKeys[k];
        const bool active = padKey == k, songKey = song != nullptr && song->key == k;
        b->fill = active ? GK::accent : (songKey ? GK::track : juce::Colour (0xff333333));
        b->ink = active ? GK::onAccent : (songKey ? GK::accent : GK::text);
        b->repaint();
    }
    {
        const int before = keyboard.preferredHeight();
        keyboard.setSong (song);
        if (keyboard.preferredHeight() != before) resized();
    }
    {
        const auto state = engine.padStatus();
        padSoundButton.setButtonText (state == "loading" ? juce::String::fromUTF8 ("Cargando…")
                                                          : gk::soundName (session.padSound));
        padSoundButton.ink = state.isNotEmpty() && state != "loading" ? GK::panic : GK::text;
        padSoundButton.repaint();
    }
    if (song != nullptr && notes.getText() != song->notes) notes.setText (song->notes, false);

    midiStatus.setButtonText (engine.midiInputCount() > 0 ? "MIDI conectado" : "Sin MIDI");
    audioStatus.setButtonText (engine.deviceManager.getCurrentAudioDevice() != nullptr ? engine.outputName() : "Sin audio");
    const bool midiOk = engine.midiInputCount() > 0;
    midiStatus.decorate = [midiOk] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (midiOk ? GK::ok : GK::warn);
        g.fillEllipse (r.getX() + 12.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
    };
    const bool audioOk = engine.deviceManager.getCurrentAudioDevice() != nullptr;
    audioStatus.decorate = [audioOk] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (audioOk ? GK::ok : GK::warn);
        g.fillEllipse (r.getX() + 12.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
    };
    midiStatus.repaint();
    audioStatus.repaint();
    repaint();
}

void MainComponent::togglePad (int key)
{
    padKey = padKey == key ? -1 : key;
    engine.setDrone (padKey >= 0 ? 48 + padKey : -1);
    refresh();
}

void MainComponent::setShowingNotes (bool show)
{
    showingNotes = show;
    mixTab.fill = show ? juce::Colours::transparentBlack : GK::accent;
    mixTab.ink = show ? juce::Colour (0xffbdbdbd) : GK::onAccent;
    notesTab.fill = show ? GK::accent : juce::Colours::transparentBlack;
    notesTab.ink = show ? GK::onAccent : juce::Colour (0xffbdbdbd);
    notes.setVisible (show);
    reverb.setVisible (! show);
    brightness.setVisible (! show);
    refresh();
}

int MainComponent::soundOctave (const gk::SoundRef& ref) const
{
    auto it = session.soundOctaves.find (gk::soundKey (ref));
    return it == session.soundOctaves.end() ? 0 : it->second;
}

void MainComponent::pushShifts()
{
    std::array<int, 8> layers {};
    if (auto* song = current())
        for (int i = 0; i < 8; ++i) layers[(size_t) i] = soundOctave (song->layers[(size_t) i].sound);
    engine.setSoundShifts (layers, soundOctave (session.padSound), soundOctave (session.drumSound));
}

void MainComponent::pushRouting()
{
    std::set<int> notes;
    for (auto& b : session.bindings)
        if (b.kind == "note") notes.insert ((b.channel < 0 ? 16 : b.channel) * 128 + b.number);
    engine.setRouting (notes, learning.isNotEmpty() || detectingDrums, session.keyboardChannel, session.drumChannel);
}

void MainComponent::transposeTo (int key)
{
    if (auto* song = current())
    {
        auto copy = *song;
        int delta = ((key - copy.key) % 12 + 12) % 12;
        if (delta > 6) delta -= 12;
        copy.transpose = delta;
        update (copy, false);
    }
}

void MainComponent::showTransposeMenu()
{
    auto* song = current();
    if (song == nullptr) return;
    const int songKey = song->key;
    const int sounding = ((songKey + song->transpose) % 12 + 12) % 12;

    struct Menu : juce::Component
    {
        juce::OwnedArray<FlatButton> keys;
        FlatButton original;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (GK::panel);
            GK::label (g, "TONO EN QUE QUIERES QUE SUENE", getLocalBounds().reduced (16, 12).withHeight (16));
        }
    };
    auto menu = std::make_unique<Menu>();
    juce::Component::SafePointer<MainComponent> safe (this);
    for (int k = 0; k < 12; ++k)
    {
        auto* b = menu->keys.add (new FlatButton (gk::noteName (k) + (k == songKey ? juce::String::fromUTF8 ("\nORIG.") : juce::String())));
        b->fontSize = k == songKey ? 12.0f : 18.0f;
        b->fill = k == sounding ? GK::accent : juce::Colour (0xff333333);
        b->ink = k == sounding ? GK::onAccent : (k == songKey ? GK::accent : GK::text);
        b->setBounds (16 + (k % 6) * 64, 40 + (k / 6) * 56, 58, 50);
        b->onClick = [safe, k, b]
        {
            if (safe != nullptr) safe->transposeTo (k);
            if (auto* box = b->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        };
        menu->addAndMakeVisible (b);
    }
    menu->original.setButtonText (juce::String::fromUTF8 ("Volver al tono original (") + gk::noteName (songKey) + ")");
    menu->original.setBounds (16, 40 + 2 * 56 + 4, 6 * 64 - 6, 44);
    auto* originalButton = &menu->original;
    menu->original.onClick = [safe, songKey, originalButton]
    {
        if (safe != nullptr) safe->transposeTo (songKey);
        if (auto* box = originalButton->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    };
    menu->addAndMakeVisible (menu->original);
    menu->setSize (16 * 2 + 6 * 64 - 6, 40 + 2 * 56 + 4 + 44 + 16);
    juce::CallOutBox::launchAsynchronously (std::move (menu), transposeButton.getScreenBounds(), nullptr);
}

void MainComponent::editLayer (int layer, std::function<void (gk::Layer&)> change)
{
    if (auto* song = current())
    {
        auto copy = *song;
        change (copy.layers[(size_t) layer]);
        update (copy, false);
    }
}

void MainComponent::setTempo (int bpm)
{
    if (auto* song = current())
    {
        auto copy = *song;
        copy.tempo = juce::jlimit (40, 220, bpm);
        update (copy, false);
    }
}

void MainComponent::showTempoMenu()
{
    struct Menu : juce::Component
    {
        juce::OwnedArray<FlatButton> steps;
        FlatButton tap { "TAP" };
        std::function<int()> bpm;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (GK::panel);
            GK::label (g, juce::String::fromUTF8 ("TEMPO DE LA CANCIÓN"), getLocalBounds().reduced (16, 12).withHeight (16));
            g.setColour (GK::text);
            g.setFont (GK::font (30.0f, true));
            g.drawText (juce::String (bpm()) + " BPM", juce::Rectangle<int> (16, 34, getWidth() - 32, 40), juce::Justification::centred);
        }
    };
    auto menu = std::make_unique<Menu>();
    juce::Component::SafePointer<MainComponent> safe (this);
    menu->bpm = [safe] { auto* song = safe != nullptr ? safe->current() : nullptr; return song != nullptr ? song->tempo : 72; };
    const int deltas[4] = { -5, -1, 1, 5 };
    auto* raw = menu.get();
    for (int k = 0; k < 4; ++k)
    {
        const int d = deltas[k];
        auto* b = menu->steps.add (new FlatButton (d > 0 ? "+" + juce::String (d) : juce::String (d)));
        b->setBounds (16 + k * 64, 82, 58, 44);
        b->onClick = [safe, d, raw]
        {
            if (safe == nullptr) return;
            if (auto* song = safe->current()) safe->setTempo (song->tempo + d);
            raw->repaint();
        };
        menu->addAndMakeVisible (b);
    }
    menu->tap.setButtonText (juce::String::fromUTF8 ("TAP · toca al ritmo"));
    menu->tap.fill = GK::accent;
    menu->tap.ink = GK::onAccent;
    menu->tap.setBounds (16, 134, 4 * 64 - 6, 52);
    menu->tap.onClick = [safe, raw]
    {
        if (safe == nullptr) return;
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        auto& taps = safe->tapTimes;
        taps.erase (std::remove_if (taps.begin(), taps.end(), [now] (double t) { return now - t > 3.0; }), taps.end());
        taps.push_back (now);
        if (taps.size() > 5) taps.erase (taps.begin());
        if (taps.size() >= 2)
        {
            const double average = (taps.back() - taps.front()) / (double) (taps.size() - 1);
            if (average > 0.0) safe->setTempo (juce::roundToInt (60.0 / average));
        }
        raw->repaint();
    };
    menu->addAndMakeVisible (menu->tap);
    menu->setSize (16 * 2 + 4 * 64 - 6, 202);
    juce::CallOutBox::launchAsynchronously (std::move (menu), tempoButton.getScreenBounds(), nullptr);
}

void MainComponent::showChannelOptions (int layer, juce::Rectangle<int> screenArea)
{
    auto* song = current();
    if (song == nullptr) return;
    const auto& l = song->layers[(size_t) layer];

    struct Menu : juce::Component
    {
        juce::String title;
        juce::OwnedArray<juce::Component> parts;
        juce::Rectangle<int> playArea, envelopeArea;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (GK::panel);
            GK::label (g, title, getLocalBounds().reduced (16, 12).withHeight (16));
            g.setColour (GK::ground);
            g.fillRoundedRectangle (playArea.toFloat(), 8.0f);
            g.fillRoundedRectangle (envelopeArea.toFloat(), 8.0f);
            GK::label (g, "TOCAR", playArea.reduced (12, 8).withHeight (16));
            GK::label (g, "ENVOLVENTE (AHDSR)", envelopeArea.reduced (12, 8).withHeight (16));
        }
    };
    auto menu = std::make_unique<Menu>();
    auto* raw = menu.get();
    menu->title = juce::String::fromUTF8 ("OPCIONES DEL CANAL · ") + gk::stripNames[layer];
    juce::Component::SafePointer<MainComponent> safe (this);
    const int width = 5 * 96 + 24;
    auto colour = GK::strips[layer];

    auto toggle = [&] (const juce::String& text, bool on, int x, int y, int w, std::function<void (gk::Layer&)> flip)
    {
        auto* b = new FlatButton (text);
        b->fill = on ? colour : GK::raised;
        b->ink = on ? juce::Colour (0xff121212) : GK::text;
        b->setBounds (x, y, w, 40);
        b->onClick = [safe, layer, flip, b, colour]
        {
            if (safe == nullptr) return;
            safe->editLayer (layer, flip);
            const bool now = b->fill != colour;
            b->fill = now ? colour : GK::raised;
            b->ink = now ? juce::Colour (0xff121212) : GK::text;
            b->repaint();
        };
        raw->parts.add (b);
        raw->addAndMakeVisible (b);
        return b;
    };
    auto knob = [&] (const juce::String& name, double value, double fallback, int x, int y,
                     std::function<juce::String (double)> text, std::function<void (gk::Layer&, double)> set)
    {
        auto* k = new ParamKnob();
        k->name = name;
        k->colour = colour;
        k->value = value;
        k->defaultValue = fallback;
        k->text = text;
        k->onChange = [safe, layer, set] (double v) { if (safe != nullptr) safe->editLayer (layer, [set, v] (gk::Layer& t) { set (t, v); }); };
        k->setBounds (x, y, 96, 106);
        raw->parts.add (k);
        raw->addAndMakeVisible (k);
    };
    auto seconds = [] (double shortest, double longest)
    {
        return [shortest, longest] (double v)
        {
            const double s = gk::envelopeSeconds (v, shortest, longest);
            return s < 1.0 ? juce::String (juce::roundToInt (s * 1000.0)) + " ms" : juce::String (s, 2) + " s";
        };
    };

    int y = 36;
    menu->playArea = { 12, y, width - 24, 130 };
    toggle ("Mono", l.mono, 24, y + 30, 120, [] (gk::Layer& t) { t.mono = ! t.mono; });
    toggle ("Sin pedal", l.noPedal, 24, y + 78, 120, [] (gk::Layer& t) { t.noPedal = ! t.noPedal; });
    knob ("Sensibilidad", l.touch, 1.0, 170, y + 20, [] (double v) { return v < 0.01 ? juce::String ("Fija") : juce::String (juce::roundToInt (v * 100.0)) + "%"; },
          [] (gk::Layer& t, double v) { t.touch = v; });
    y += 130 + 10;
    menu->envelopeArea = { 12, y, width - 24, 186 };
    toggle ("Activa", l.envelopeOn, width - 24 - 120, y + 4, 120,
            [] (gk::Layer& t) { t.envelopeOn = ! t.envelopeOn; });
    const int ky = y + 64;
    knob ("Ataque", l.attack, 0.0, 12, ky, seconds (0.002, 4.0), [] (gk::Layer& t, double v) { t.attack = v; });
    knob ("Hold", l.hold, 0.0, 12 + 96, ky, [] (double v) { return juce::String (v * 2.0, 2) + " s"; }, [] (gk::Layer& t, double v) { t.hold = v; });
    knob ("Decay", l.decay, 0.5, 12 + 2 * 96, ky, seconds (0.01, 4.0), [] (gk::Layer& t, double v) { t.decay = v; });
    knob ("Sustain", l.sustain, 1.0, 12 + 3 * 96, ky, [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; },
          [] (gk::Layer& t, double v) { t.sustain = v; });
    knob ("Release", l.release, 0.55, 12 + 4 * 96, ky, seconds (0.02, 6.0), [] (gk::Layer& t, double v) { t.release = v; });
    y += 186 + 10;
    auto* edit = new FlatButton (juce::String::fromUTF8 ("Editar canción…"));
    edit->setBounds (12, y, width - 24, 40);
    edit->onClick = [safe, edit]
    {
        if (auto* box = edit->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        if (safe != nullptr) safe->openEditor();
    };
    menu->parts.add (edit);
    menu->addAndMakeVisible (edit);
    y += 48;
    menu->setSize (width, y + 4);
    juce::CallOutBox::launchAsynchronously (std::move (menu), screenArea, nullptr);
}

void MainComponent::showEffectMenu (int layer, int slot, juce::Rectangle<int> screenArea)
{
    auto* song = current();
    if (song == nullptr) return;
    const auto& l = song->layers[(size_t) layer];
    const bool midi = slot == 0;
    const int count = midi ? gk::midiEffectTypeCount : gk::effectTypeCount;
    const int selected = midi ? l.midiEffect.type : l.effects[(size_t) slot - 1].type;

    struct Menu : juce::Component
    {
        juce::String title;
        juce::OwnedArray<juce::Component> parts;
        juce::Rectangle<int> knobPanel, ratePanel;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (GK::panel);
            GK::label (g, title, getLocalBounds().reduced (16, 12).withHeight (16));
            if (! knobPanel.isEmpty())
            {
                g.setColour (GK::ground);
                g.fillRoundedRectangle (knobPanel.toFloat(), 8.0f);
            }
            if (! ratePanel.isEmpty()) GK::label (g, "VELOCIDAD", ratePanel.withHeight (16));
        }
    };
    auto menu = std::make_unique<Menu>();
    menu->title = (midi ? juce::String ("EFECTO MIDI") : "AUDIO 0" + juce::String (slot)) + juce::String::fromUTF8 (" · ") + gk::stripNames[layer];
    juce::Component::SafePointer<MainComponent> safe (this);
    const int width = midi ? 300 : juce::jmax (380, (int) gk::effectParams (selected).size() * 96 + 24);
    int y = 36;
    auto dismiss = [] (juce::Component* c) { if (auto* box = c->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss(); };

    if (! midi && selected != gk::fxNone)
    {
        // The effect's knobs.
        const auto params = gk::effectParams (selected);
        const auto& fx = l.effects[(size_t) slot - 1];
        const int knobWidth = 96;
        menu->knobPanel = { 12, y, width - 24, 118 };
        int x = (width - (int) params.size() * knobWidth) / 2;
        for (auto p : params)
        {
            auto* k = new ParamKnob();
            k->name = p.name;
            k->colour = GK::strips[layer];
            k->value = gk::effectValue (fx, p.field);
            k->defaultValue = gk::effectValue (gk::effectDefaults (selected), p.field);
            k->text = [p] (double v) { return gk::effectValueText (p, v); };
            k->onChange = [safe, layer, slot, p] (double v)
            {
                if (safe != nullptr) safe->editLayer (layer, [slot, p, v] (gk::Layer& target) { gk::setEffectValue (target.effects[(size_t) slot - 1], p.field, v); });
            };
            k->setBounds (x, y + 6, knobWidth, 106);
            x += knobWidth;
            menu->parts.add (k);
            menu->addAndMakeVisible (k);
        }
        y += 118 + 8;
    }

    const int columns = midi ? 1 : 2;
    const int itemWidth = (width - 24 - (columns - 1) * 4) / columns;
    const int itemHeight = midi ? 46 : 36;
    for (int type = 0; type < count; ++type)
    {
        auto text = midi ? gk::midiEffectLabel (type) : gk::effectLabel (type);
        if (midi) text << "\n" << gk::midiEffectDetail (type);
        auto* b = new FlatButton (text);
        b->justification = juce::Justification::centredLeft;
        b->textInset = 12;
        b->fontSize = midi ? 13.0f : 14.0f;
        b->fill = type == selected ? GK::raised : juce::Colours::transparentBlack;
        b->outline = false;
        b->ink = type == selected ? GK::accent : GK::text;
        const int column = type % columns, row = type / columns;
        b->setBounds (12 + column * (itemWidth + 4), y + row * (itemHeight + 2), itemWidth, itemHeight);
        b->onClick = [safe, layer, slot, type, b, midi, dismiss]
        {
            if (safe != nullptr)
                safe->editLayer (layer, [slot, type, midi] (gk::Layer& target)
                {
                    if (midi) target.midiEffect = { type, true, target.midiEffect.rate };
                    else if (target.effects[(size_t) slot - 1].type != type)
                        target.effects[(size_t) slot - 1] = gk::effectDefaults (type);
                });
            if (! (midi && type == gk::midiArpeggiator))
            {
                dismiss (b);
                // Reopen so the new effect's knobs show.
                if (! midi && type != gk::fxNone && safe != nullptr)
                {
                    juce::MessageManager::callAsync ([safe, layer, slot]
                    {
                        if (safe != nullptr) safe->showEffectMenu (layer, slot, safe->strips[layer]->effectScreenArea (slot));
                    });
                }
            }
        };
        menu->parts.add (b);
        menu->addAndMakeVisible (b);
    }
    y += ((count + columns - 1) / columns) * (itemHeight + 2) + 4;

    if (midi && selected == gk::midiArpeggiator)
    {
        menu->ratePanel = { 16, y + 4, width - 32, 60 };
        y += 24;
        const int w = (width - 24 - 18) / 4;
        for (int rate = 0; rate < 4; ++rate)
        {
            auto* b = new FlatButton (gk::arpRateNames[rate]);
            const bool on = rate == l.midiEffect.rate;
            b->fill = on ? GK::accent : GK::raised;
            b->ink = on ? GK::onAccent : GK::text;
            b->setBounds (12 + rate * (w + 6), y, w, 40);
            b->onClick = [safe, layer, rate, b, dismiss]
            {
                if (safe != nullptr) safe->editLayer (layer, [rate] (gk::Layer& target) { target.midiEffect.rate = rate; });
                dismiss (b);
            };
            menu->parts.add (b);
            menu->addAndMakeVisible (b);
        }
        y += 48;
    }
    menu->setSize (width, y + 8);
    juce::CallOutBox::launchAsynchronously (std::move (menu), screenArea, nullptr);
}

void MainComponent::handleEvent (const gk::MidiEventInfo& e)
{
    lastEvent = e.label();
    if (detectingDrums)
    {
        if (e.kind != "note" || e.value == 0) return;
        detectingDrums = false;
        session.drumChannel = e.channel;
        save();
        pushRouting();
        return;
    }
    if (learning.isNotEmpty())
    {
        if (e.kind == "note" && e.value == 0) return;
        auto& list = session.bindings;
        list.erase (std::remove_if (list.begin(), list.end(), [&] (const gk::MidiBinding& b)
        {
            return b.matches (e.kind, e.channel, e.number) || (learning != "ignore" && b.action == learning);
        }), list.end());
        list.push_back ({ e.kind, e.channel, e.number, learning });
        learning = {};
        save();
        pushRouting();
        return;
    }

    const gk::MidiBinding* binding = nullptr;
    for (auto& b : session.bindings)
        if (b.matches (e.kind, e.channel, e.number)) { binding = &b; break; }
    if (binding == nullptr) return;
    const auto action = binding->action;
    const double amount = e.value / 127.0;

    if (gk::actionIsContinuous (action))
    {
        if (action == "master") { session.master = amount; master.setValue (amount); engine.setMaster (amount); }
        else if (action == "padVolume") { session.padVolume = amount * 0.6; padLevel.setValue (session.padVolume); engine.setPadLevel (session.padVolume); }
        else if (action == "reverb") { session.reverb = amount; reverb.setValue (amount); engine.setReverb (amount); }
        else if (action == "brightness") { session.cutoff = 500.0 + amount * 17500.0; brightness.setValue (session.cutoff); engine.setCutoff (session.cutoff); }
        else if (action == "fxVolume") { session.fxVolume = amount; fxLevelFader.setValue (amount); engine.setFxLevel (amount); }
        else if (const int layer = gk::actionLayer (action); layer >= 0)
        {
            if (auto* song = current()) { auto copy = *song; copy.layers[(size_t) layer].volume = amount; update (copy, false); }
            return;
        }
        save();
        repaint();
        return;
    }

    // Buttons act once per press.
    const int key = (e.kind == "note" ? 10000 : 0) + e.channel * 128 + e.number;
    const bool pressed = e.kind == "note" ? e.value > 0 : e.value >= 64;
    if (! pressed) { heldButtons.erase (key); return; }
    if (e.kind == "cc" && heldButtons.count (key) > 0) return;
    if (e.kind == "cc") heldButtons.insert (key);

    if (action == "nextSong") step (1);
    else if (action == "previousSong") step (-1);
    else if (action == "padToggle") togglePad (current() != nullptr ? current()->key : 0);
    else if (action == "octaveDown") shiftOctave (-1);
    else if (action == "octaveUp") shiftOctave (1);
    else if (action == "transposeDown") shiftTranspose (-1);
    else if (action == "transposeUp") shiftTranspose (1);
    else if (action == "panic") { padKey = -1; engine.panic(); refresh(); }
    else if (const int pad = gk::actionFx (action); pad >= 0) tapFx (pad);
    else if (action == "rotatorSpeed")
    {
        // Every Rotator in the song switches between slow and fast together.
        if (auto* song = current())
        {
            auto copy = *song;
            bool fast = false;
            for (auto& layer : copy.layers)
                for (auto& fx : layer.effects)
                    if (fx.type == gk::fxRotator) fast = fast || fx.a >= 0.5;
            for (auto& layer : copy.layers)
                for (auto& fx : layer.effects)
                    if (fx.type == gk::fxRotator) fx.a = fast ? 0.0 : 1.0;
            update (copy, false);
        }
    }
    else if (const int layer = gk::actionMute (action); layer >= 0)
    {
        if (auto* song = current())
        {
            auto copy = *song;
            copy.layers[(size_t) layer].muted = ! copy.layers[(size_t) layer].muted;
            update (copy, false);
        }
    }
}

void MainComponent::timerCallback()
{
    // Pads that finished playing.
    for (int k = 0; k < 12; ++k)
        if (fxButtons[k]->playing != engine.fxIsPlaying (k)) { refreshFx(); break; }
    if (++timerTicks % 5 != 0) return;
    midiStatus.setButtonText (engine.midiInputCount() > 0 ? "MIDI conectado" : "Sin MIDI");
    audioStatus.setButtonText (engine.deviceManager.getCurrentAudioDevice() != nullptr ? engine.outputName() : "Sin audio");
}

void MainComponent::setPadPanelMode (int mode)
{
    session.padPanelMode = mode;
    const bool fxMode = mode == 1;
    for (auto* b : padKeys) b->setVisible (! fxMode);
    padSoundButton.setVisible (! fxMode);
    padLevel.setVisible (! fxMode);
    for (auto* f : fxButtons) f->setVisible (fxMode);
    fxLevelFader.setVisible (fxMode);
    padsModeButton.fill = fxMode ? GK::well : GK::accent;
    padsModeButton.ink = fxMode ? GK::muted : GK::onAccent;
    fxModeButton.fill = fxMode ? GK::accent : GK::well;
    fxModeButton.ink = fxMode ? GK::onAccent : GK::muted;
    padsModeButton.repaint();
    fxModeButton.repaint();
    save();
    resized();
    refreshFx();
    repaint();
}

void MainComponent::refreshFx()
{
    for (int k = 0; k < 12; ++k)
    {
        auto* f = fxButtons[k];
        const auto& pad = session.fxPads[(size_t) k];
        f->name = pad.name;
        f->loops = pad.loops;
        f->playing = engine.fxIsPlaying (k);
        f->repaint();
    }
    repaint (padPanel);
}

void MainComponent::tapFx (int pad)
{
    const auto& p = session.fxPads[(size_t) pad];
    if (p.isEmpty()) { chooseFxFile (pad); return; }
    if (p.loops && engine.fxIsPlaying (pad)) engine.stopFx (pad, 1.5);
    else engine.playFx (pad, p.loops);
    refreshFx();
}

void MainComponent::chooseFxFile (int pad)
{
    fxChooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige un sonido para el efecto ") + juce::String (pad + 1),
                                                     juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");
    juce::Component::SafePointer<MainComponent> safe (this);
    fxChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                            [safe, pad] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto url = fc.getURLResult();
        if (url.isEmpty()) return;
        // Copy it into the G-KEYS "Efectos" folder so it stays available.
        auto name = url.isLocalFile() ? url.getLocalFile().getFileName() : url.getFileName();
        name = juce::URL::removeEscapeChars (name);
        if (name.isEmpty()) name = "efecto-" + juce::String (pad + 1) + ".wav";
        auto target = gk::effectsFolder().getChildFile (name);
        if (! target.existsAsFile())
        {
            bool copied = false;
            if (url.isLocalFile()) copied = url.getLocalFile().copyFileTo (target);
            else if (auto in = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)))
            {
                juce::FileOutputStream out (target);
                copied = out.openedOk() && out.writeFromInputStream (*in, -1) > 0;
            }
            if (! copied)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "G-KEYS",
                                                        "No se pudo copiar el sonido " + name);
                return;
            }
        }
        auto& p = safe->session.fxPads[(size_t) pad];
        p.path = target.getFullPathName();
        p.name = target.getFileNameWithoutExtension();
        safe->engine.loadFx (pad, target);
        safe->engine.setFxPadVolume (pad, p.volume);
        safe->save();
        safe->refreshFx();
    });
}

void MainComponent::showFxMenu (int pad)
{
    const auto& p = session.fxPads[(size_t) pad];
    juce::PopupMenu menu;
    menu.addItem (1, p.isEmpty() ? juce::String::fromUTF8 ("Elegir sonido…") : juce::String::fromUTF8 ("Cambiar sonido…"));
    if (! p.isEmpty())
    {
        menu.addItem (2, "Repetir en bucle", true, p.loops);
        juce::PopupMenu volume;
        for (int v : { 25, 50, 75, 100 })
            volume.addItem (100 + v, juce::String (v) + "%", true, juce::roundToInt (p.volume * 100.0) == v);
        menu.addSubMenu ("Volumen del pad", volume);
        menu.addSeparator();
        menu.addItem (3, "Quitar");
    }
    juce::Component::SafePointer<MainComponent> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fxButtons[pad]), [safe, pad] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->session.fxPads[(size_t) pad];
        if (r == 1) { safe->chooseFxFile (pad); return; }
        if (r == 2)
        {
            p.loops = ! p.loops;
            if (! p.loops) safe->engine.stopFx (pad, 0.6);
        }
        else if (r == 3)
        {
            safe->engine.stopFx (pad, 0.2);
            safe->engine.loadFx (pad, {});
            p = gk::FxPad();
        }
        else if (r > 100)
        {
            p.volume = (r - 100) / 100.0;
            safe->engine.setFxPadVolume (pad, p.volume);
        }
        safe->save();
        safe->refreshFx();
    });
}

// MARK: - Menus and dialogs

void MainComponent::applyInterfaceScale (bool resizeWindow)
{
   #if ! JUCE_ANDROID
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (display == nullptr) return;
    // userArea comes in G-KEYS's current units; turn it back into the system's own
    // pixels (already without the taskbar or dock) before choosing the size.
    const float previous = juce::Desktop::getInstance().getGlobalScaleFactor();
    const auto area = (display->userArea.toFloat() * previous).toNearestInt();
    float scale = session.interfaceScale / 100.0f;
    if (session.interfaceScale == 0)
        scale = juce::jlimit (0.55f, 1.0f, juce::jmin ((float) area.getWidth() / 1200.0f, (float) (area.getHeight() - 40) / 800.0f));
    juce::Desktop::getInstance().setGlobalScaleFactor (scale);
    if (auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent()))
    {
        window->setResizeLimits (juce::jmin (1100, (int) (area.getWidth() / scale)), juce::jmin (720, (int) ((area.getHeight() - 40) / scale)), 4000, 3000);
        if (resizeWindow)
        {
            const int w = juce::jmin (1180, (int) (area.getWidth() / scale)), h = juce::jmin (796, (int) ((area.getHeight() - 40) / scale));
            window->centreWithSize (w, h);
        }
    }
   #else
    juce::ignoreUnused (resizeWindow);
   #endif
}

void MainComponent::applyWholeSession()
{
    engine.setMaster (session.master);
    engine.setPadLevel (session.padVolume);
    engine.setReverb (session.reverb);
    engine.setCutoff (session.cutoff);
    engine.setPadSound (session.padSound);
    engine.setDrumSound (session.drumSound);
    engine.setDrumVolume (session.drumVolume);
    engine.setFxLevel (session.fxVolume);
    for (int k = 0; k < 12; ++k)
    {
        const auto& pad = session.fxPads[(size_t) k];
        engine.loadFx (k, pad.isEmpty() ? juce::File() : juce::File (pad.path));
        engine.setFxPadVolume (k, pad.volume);
    }
    if (auto* song = current()) engine.loadSong (*song);
    pushRouting();
    pushShifts();
    refresh();
    refreshFx();
}

bool MainComponent::relinkSounds()
{
    // Index the library by file name (SF2, SFZ, single audio files) and by folder
    // name (sample folders), so a sound saved on another computer is found here.
    std::map<juce::String, juce::String> byName;
    for (auto& e : library.entries())
    {
        juce::File f (e.ref.path);
        byName[(e.ref.kind + "|" + f.getFileName()).toLowerCase()] = e.ref.path;
    }
    bool changed = false;
    auto fix = [&] (gk::SoundRef& ref)
    {
        if (ref.kind.isEmpty() || ref.path.isEmpty()) return;
        juce::File f (ref.path);
        if (f.exists()) return;
        auto it = byName.find ((ref.kind + "|" + f.getFileName()).toLowerCase());
        if (it == byName.end() || it->second == ref.path) return;
        ref.path = it->second;
        changed = true;
    };
    for (auto& song : session.songs)
        for (auto& layer : song.layers) fix (layer.sound);
    fix (session.padSound);
    fix (session.drumSound);
    // Effect pads: look in this computer's Efectos folder.
    for (auto& pad : session.fxPads)
    {
        if (pad.isEmpty() || juce::File (pad.path).existsAsFile()) continue;
        auto here = gk::effectsFolder().getChildFile (juce::File (pad.path).getFileName());
        if (here.existsAsFile()) { pad.path = here.getFullPathName(); changed = true; }
    }
    return changed;
}

void MainComponent::exportSession()
{
    sessionChooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Guardar la sesión de G-KEYS"),
                                                          juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                              .getChildFile ("Sesion G-KEYS.gkeys"),
                                                          "*.gkeys");
    juce::Component::SafePointer<MainComponent> safe (this);
    sessionChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                     | juce::FileBrowserComponent::warnAboutOverwriting,
                                 [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto target = fc.getResult();
        if (target == juce::File()) return;
        target = target.withFileExtension ("gkeys");
        // A zip with the session and the effect pads' audio (the sound libraries
        // are too big: they are found again on the other computer by file name).
        juce::ZipFile::Builder zip;
        const auto json = gk::sessionToJson (safe->session);
        zip.addEntry (new juce::MemoryInputStream (json.toRawUTF8(), json.getNumBytesAsUTF8(), true), 9, "sesion.json", juce::Time::getCurrentTime());
        for (auto& pad : safe->session.fxPads)
        {
            juce::File f (pad.path);
            if (! pad.isEmpty() && f.existsAsFile()) zip.addFile (f, 9, "Efectos/" + f.getFileName());
        }
        target.deleteFile();
        juce::FileOutputStream out (target);
        const bool ok = out.openedOk() && zip.writeToStream (out, nullptr);
        out.flush();
        juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon, "G-KEYS",
            ok ? juce::String::fromUTF8 ("Sesión guardada en:\n") + target.getFullPathName()
                   + juce::String::fromUTF8 ("\n\nEn la otra computadora: menú ☰ > Importar sesión…\nLos sonidos (SF2, SFZ, WAV) no van dentro: copia tus carpetas de sonidos y agrégalas a la biblioteca allá.")
               : juce::String::fromUTF8 ("No se pudo guardar la sesión."));
    });
}

void MainComponent::importSession()
{
    sessionChooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Abrir una sesión de G-KEYS"),
                                                          juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                          "*.gkeys;*.json");
    juce::Component::SafePointer<MainComponent> safe (this);
    sessionChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto file = fc.getResult();
        if (! file.existsAsFile()) return;
        auto temp = juce::File::createTempFile ("json");
        if (file.hasFileExtension ("json")) file.copyFileTo (temp);
        else
        {
            juce::ZipFile zip (file);
            for (int i = 0; i < zip.getNumEntries(); ++i)
            {
                const auto* entry = zip.getEntry (i);
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
                if (in == nullptr) continue;
                juce::File target = entry->filename == "sesion.json" ? temp
                                  : entry->filename.startsWith ("Efectos/") ? gk::effectsFolder().getChildFile (entry->filename.fromFirstOccurrenceOf ("/", false, false))
                                  : juce::File();
                if (target == juce::File()) continue;
                target.deleteFile();
                juce::FileOutputStream out (target);
                if (out.openedOk()) out.writeFromInputStream (*in, -1);
            }
        }
        auto imported = gk::loadSessionFrom (temp);
        temp.deleteFile();
        if (imported.songs.empty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "G-KEYS",
                                                    juce::String::fromUTF8 ("Ese archivo no tiene una sesión de G-KEYS."));
            return;
        }
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, juce::String::fromUTF8 ("Importar sesión"),
            juce::String::fromUTF8 ("Se reemplazarán tus canciones y ajustes de esta computadora por los de la sesión importada (")
                + juce::String ((int) imported.songs.size()) + juce::String::fromUTF8 (" canciones). ¿Continuar?"),
            "Importar", "Cancelar", nullptr,
            juce::ModalCallbackFunction::create ([safe, imported] (int result) mutable
            {
                if (safe == nullptr || result == 0) return;
                // Keep this computer's library folders and add the imported ones.
                juce::StringArray folders;
                for (auto& folder : imported.libraryFolders) if (juce::File (folder).isDirectory()) folders.add (folder);
                for (auto& folder : safe->session.libraryFolders) folders.addIfNotAlreadyThere (folder);
                imported.libraryFolders = folders;
                if (platform::isAndroid) imported.libraryFolders = safe->session.libraryFolders;
                imported.interfaceScale = safe->session.interfaceScale;
                safe->session = imported;
                safe->relinkSounds();
                safe->save();
                safe->library.setFolders (safe->session.libraryFolders, safe->session.hiddenSounds, safe->session.libraryFiles);
                safe->libraryView.setFolders (safe->session.libraryFolders);
                safe->applyWholeSession();
                safe->setPadPanelMode (safe->session.padPanelMode);
            }));
    });
}

void MainComponent::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem (4, juce::String::fromUTF8 ("Biblioteca de sonidos…"));
    menu.addItem (5, "Restaurar sonidos quitados", ! session.hiddenSounds.isEmpty());
    menu.addItem (1, juce::String::fromUTF8 ("Salida de audio…"));
    menu.addItem (2, juce::String::fromUTF8 ("Controles MIDI…"));
    menu.addItem (3, juce::String::fromUTF8 ("Editar canción y sonidos…"), current() != nullptr);
    menu.addSeparator();
    menu.addItem (6, juce::String::fromUTF8 ("Exportar sesión…"));
    menu.addItem (7, juce::String::fromUTF8 ("Importar sesión…"));
   #if ! JUCE_ANDROID
    juce::PopupMenu sizes;
    sizes.addItem (200, juce::String::fromUTF8 ("Automático (ajustar a la pantalla)"), true, session.interfaceScale == 0);
    for (int p : { 60, 70, 80, 90, 100, 110, 125 })
        sizes.addItem (200 + p, juce::String (p) + "%", true, session.interfaceScale == p);
    menu.addSubMenu (juce::String::fromUTF8 ("Tamaño de la interfaz"), sizes);
   #endif
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton), [this] (int r)
    {
        if (r >= 200 && r <= 400)
        {
            session.interfaceScale = r - 200;
            save();
            applyInterfaceScale (true);
            return;
        }
        if (r == 1) openAudioSettings();
        if (r == 2) openMidiLearn();
        if (r == 3) openEditor();
        if (r == 4) openLibrary (0);
        if (r == 6) exportSession();
        if (r == 7) importSession();
        if (r == 5)
        {
            session.hiddenSounds.clear();
            save();
            library.setFolders (session.libraryFolders, session.hiddenSounds, session.libraryFiles);
        }
    });
}

void MainComponent::openAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (engine.deviceManager, 0, 0, 2, 2, true, false, true, false);
    selector->setSize (560, 480);
    openDialog ("Salida de audio y MIDI", selector, this);
}

void MainComponent::openMidiLearn()
{
    juce::Component::SafePointer<MainComponent> safe (this);
    static const gk::Session empty;
    MidiLearnPanel::Host host;
    host.session = [safe]() -> const gk::Session& { return safe != nullptr ? safe->session : empty; };
    host.learning = [safe] { return safe != nullptr ? safe->learning : juce::String(); };
    host.detectingDrums = [safe] { return safe != nullptr && safe->detectingDrums; };
    host.lastEvent = [safe] { return safe != nullptr ? safe->lastEvent : juce::String(); };
    host.midiInputs = [safe] { return safe != nullptr ? safe->engine.midiInputCount() : 0; };
    host.begin = [safe] (const juce::String& id)
    {
        if (safe == nullptr) return;
        safe->learning = id;
        safe->detectingDrums = false;
        safe->pushRouting();
    };
    host.clear = [safe] (const juce::String& id)
    {
        if (safe == nullptr) return;
        auto& list = safe->session.bindings;
        list.erase (std::remove_if (list.begin(), list.end(), [&id] (const gk::MidiBinding& b) { return b.action == id; }), list.end());
        safe->save();
        safe->pushRouting();
    };
    host.removeBinding = [safe] (int index)
    {
        if (safe == nullptr || index < 0 || index >= (int) safe->session.bindings.size()) return;
        safe->session.bindings.erase (safe->session.bindings.begin() + index);
        safe->save();
        safe->pushRouting();
    };
    host.setKeyboardChannel = [safe] (int ch) { if (safe != nullptr) { safe->session.keyboardChannel = ch; safe->save(); safe->pushRouting(); } };
    host.setDrumChannel = [safe] (int ch) { if (safe != nullptr) { safe->session.drumChannel = ch; safe->save(); safe->pushRouting(); } };
    host.detectDrumChannel = [safe] { if (safe != nullptr) { safe->learning = {}; safe->detectingDrums = true; safe->pushRouting(); } };
    host.setDrumVolume = [safe] (double v) { if (safe != nullptr) { safe->session.drumVolume = v; safe->engine.setDrumVolume (v); safe->save(); } };
    host.chooseDrumSound = [safe] { if (safe != nullptr) safe->openLibrary (9); };
    openDialog ("Controles MIDI", new MidiLearnPanel (host), this);
}

void MainComponent::openEditor()
{
    auto* song = current();
    if (song == nullptr) return;
    auto onChange = [this] (const gk::Song& edited, bool reload)
    {
        // Sounds are chosen in the library; keep the session's current ones.
        auto copy = edited;
        if (auto* live = current())
            for (size_t i = 0; i < 8; ++i) copy.layers[i].sound = live->layers[i].sound;
        update (copy, reload);
    };
    auto soundFor = [this] (int i) { auto* s = current(); return s != nullptr ? s->layers[(size_t) i].sound : gk::SoundRef(); };
    openDialog ("Preparar patch", new SongEditor (*song, onChange, [this] (int i) { openLibrary (i); }, soundFor), this);
}

void MainComponent::openLibrary (int strip)
{
    auto* song = current();
    libraryView.setBounds (getLocalBounds());
    if (strip == 9) libraryView.open (9, session.drumSound);
    else if (strip == 8) libraryView.open (8, session.padSound);
    else libraryView.open (strip, song != nullptr ? song->layers[(size_t) strip].sound : gk::SoundRef());
}

// MARK: - Layout and painting

void MainComponent::resized()
{
    libraryView.setBounds (getLocalBounds());
    auto r = getLocalBounds();
    topBar = r.removeFromTop (68);
    {
        auto t = topBar.reduced (12, 0);
        prev.setBounds (t.removeFromLeft (44).withSizeKeepingCentre (44, 44));
        t.removeFromLeft (8);
        titleArea = t.removeFromLeft (128);
        t.removeFromLeft (8);
        next.setBounds (t.removeFromLeft (44).withSizeKeepingCentre (44, 44));
        t.removeFromLeft (10);
        keyBox = t.removeFromLeft (64).withSizeKeepingCentre (64, 52);
        t.removeFromLeft (8);
        octaveBox = t.removeFromLeft (146).withSizeKeepingCentre (146, 52);
        t.removeFromLeft (6);
        transposeBox = t.removeFromLeft (132).withSizeKeepingCentre (132, 52);
        t.removeFromLeft (6);
        tempoBox = t.removeFromLeft (74).withSizeKeepingCentre (74, 52);
        tempoButton.setBounds (tempoBox);
        octaveDown.setBounds (octaveBox.reduced (4).removeFromLeft (38));
        octaveUp.setBounds (octaveBox.reduced (4).removeFromRight (38));
        transposeButton.setBounds (transposeBox);

        menuButton.setBounds (t.removeFromRight (44).withSizeKeepingCentre (44, 44));
        t.removeFromRight (8);
        masterBox = t.removeFromRight (156).withSizeKeepingCentre (156, 48);
        master.setBounds (masterBox.withTrimmedLeft (70).withTrimmedRight (36).withSizeKeepingCentre (masterBox.getWidth() - 106, 44));
        t.removeFromRight (8);
        panicButton.setBounds (t.removeFromRight (114).withSizeKeepingCentre (114, 44));

        auto seg = t.withSizeKeepingCentre (juce::jmin (140, t.getWidth() - 12), 38);
        mixTab.setBounds (seg.removeFromLeft (seg.getWidth() / 2));
        notesTab.setBounds (seg);
    }

    auto body = r.reduced (8);
    auto left = body.removeFromLeft (272);
    body.removeFromLeft (8);

    auto statusRow = left.removeFromBottom (44);
    midiStatus.setBounds (statusRow.removeFromLeft ((statusRow.getWidth() - 8) / 2));
    statusRow.removeFromLeft (8);
    audioStatus.setBounds (statusRow);
    left.removeFromBottom (8);

    const bool fxMode = session.padPanelMode == 1;
    padPanel = left.removeFromBottom (fxMode ? 12 + 28 + 8 + 3 * 56 + 2 * 5 + 6 + 44 + 12
                                             : 12 + 28 + 8 + 40 + 10 + 93 + 10 + 44 + 12);
    left.removeFromBottom (8);
    setlistPanel = left;
    addButton.setBounds (setlistPanel.getRight() - 96, setlistPanel.getY() + 2, 92, 40);
    songViewport.setBounds (setlistPanel.reduced (1).withTrimmedTop (44));
    songList.setSize (songViewport.getMaximumVisibleWidth(), songList.getHeight());
    {
        auto p = padPanel.reduced (12);
        padStatusArea = p.removeFromTop (28);
        {
            auto header = padStatusArea;
            padsModeButton.setBounds (header.removeFromLeft (70));
            header.removeFromLeft (4);
            fxModeButton.setBounds (header.removeFromLeft (86));
        }
        p.removeFromTop (8);
        if (fxMode)
        {
            const int w = (p.getWidth() - 3 * 5) / 4;
            for (int k = 0; k < 12; ++k)
                fxButtons[k]->setBounds (p.getX() + (k % 4) * (w + 5), p.getY() + (k / 4) * 61, w, 56);
            p.removeFromTop (3 * 56 + 2 * 5 + 6);
            fxLevelFader.setBounds (p.removeFromTop (44).withTrimmedLeft (50).withTrimmedRight (34));
        }
        padSoundButton.setBounds (p.removeFromTop (40));
        p.removeFromTop (10);
        auto grid = p.removeFromTop (93);
        const int w = (grid.getWidth() - 5 * 5) / 6;
        for (int k = 0; k < 12; ++k)
            padKeys[k]->setBounds (grid.getX() + (k % 6) * (w + 5), grid.getY() + (k / 6) * 49, w, 44);
        p.removeFromTop (10);
        padLevel.setBounds (p.removeFromTop (44).withTrimmedLeft (50).withTrimmedRight (34));
    }

    keyboardPanel = body.removeFromBottom (keyboard.preferredHeight() + 46);
    keyboard.setBounds (keyboardPanel.reduced (2, 10).withTrimmedTop (24));
    body.removeFromBottom (8);
    mixerPanel = body;
    notesPanel = body;
    notes.setBounds (notesPanel.reduced (24, 20).withTrimmedTop (32));

    auto m = mixerPanel.reduced (1);
    effectsArea = m.removeFromBottom (54);
    {
        auto e = effectsArea.reduced (14, 0);
        e.removeFromLeft (64);
        auto half = (e.getWidth() - 64 - 40 - 80) / 2;
        reverb.setBounds (e.removeFromLeft (half).withSizeKeepingCentre (half, 44));
        e.removeFromLeft (40 + 64);
        brightness.setBounds (e.removeFromLeft (half).withSizeKeepingCentre (half, 44));
    }
    const int stripW = (m.getWidth() - 7) / 8;
    for (int i = 0; i < 8; ++i)
        strips[i]->setBounds (m.getX() + i * (stripW + 1), m.getY(), i == 7 ? m.getRight() - (m.getX() + i * (stripW + 1)) : stripW, m.getHeight());
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (GK::ground);
    auto* song = current();

    // Top bar
    g.setColour (GK::bar);
    g.fillRect (topBar);
    g.setColour (GK::line);
    g.fillRect (topBar.withTop (topBar.getBottom() - 1));
    {
        auto t = titleArea.withSizeKeepingCentre (titleArea.getWidth(), 46);
        g.setColour (GK::muted);
        g.setFont (GK::mono (11.0f));
        g.drawText (juce::String::fromUTF8 ("CANCIÓN ") + juce::String (currentIndex() + 1) + " / " + juce::String ((int) session.songs.size()),
                    t.removeFromTop (16), juce::Justification::centredLeft);
        g.setColour (GK::text);
        g.setFont (GK::font (24.0f, true));
        g.drawText (song != nullptr ? song->title : juce::String::fromUTF8 ("Agrega una canción"), t,
                    juce::Justification::centredLeft, true);
    }
    g.setColour (GK::ground);
    g.fillRoundedRectangle (keyBox.toFloat(), 6.0f);
    GK::label (g, "TONO", keyBox.withHeight (20).withTrimmedTop (5), juce::Justification::centred);
    g.setColour (GK::accent);
    g.setFont (GK::font (26.0f, true));
    g.drawText (gk::noteName (song != nullptr ? song->key : 0), keyBox.withTrimmedTop (16), juce::Justification::centred);

    auto shiftBox = [&g] (juce::Rectangle<int> box, const juce::String& label, int value)
    {
        g.setColour (GK::ground);
        g.fillRoundedRectangle (box.toFloat(), 6.0f);
        auto middle = box.reduced (42, 0);
        GK::label (g, label, middle.withHeight (20).withTrimmedTop (5).expanded (4, 0), juce::Justification::centred);
        g.setColour (value == 0 ? GK::text : GK::warn);
        g.setFont (GK::mono (20.0f, true));
        g.drawText (value > 0 ? "+" + juce::String (value) : juce::String (value), middle.withTrimmedTop (18), juce::Justification::centred);
    };
    shiftBox (octaveBox, "OCTAVA", song != nullptr ? song->octave : 0);
    {
        const int shift = song != nullptr ? song->transpose : 0;
        const int sounding = song != nullptr ? ((song->key + shift) % 12 + 12) % 12 : 0;
        g.setColour (GK::ground);
        g.fillRoundedRectangle (transposeBox.toFloat(), 6.0f);
        if (shift != 0)
        {
            g.setColour (GK::warn.withAlpha (0.6f));
            g.drawRoundedRectangle (transposeBox.toFloat().reduced (0.5f), 6.0f, 1.0f);
        }
        GK::label (g, "TRANSPOSE", transposeBox.withHeight (20).withTrimmedTop (5), juce::Justification::centred);
        auto valueArea = transposeBox.withTrimmedTop (18);
        g.setColour (shift == 0 ? GK::text : GK::warn);
        g.setFont (GK::font (24.0f, true));
        const auto keyText = gk::noteName (sounding) + (shift == 0 ? juce::String() : (shift > 0 ? "  +" : "  ") + juce::String (shift));
        g.drawText (keyText, valueArea.withTrimmedRight (20), juce::Justification::centred);
        juce::Path chevron;
        const float cx = (float) transposeBox.getRight() - 16.0f, cy = (float) valueArea.getCentreY();
        chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
        chevron.lineTo (cx, cy + 2.0f);
        chevron.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (GK::muted);
        g.strokePath (chevron, juce::PathStrokeType (1.8f));
    }
    {
        g.setColour (GK::ground);
        g.fillRoundedRectangle (tempoBox.toFloat(), 6.0f);
        GK::label (g, "TEMPO", tempoBox.withHeight (20).withTrimmedTop (5), juce::Justification::centred);
        g.setColour (GK::text);
        g.setFont (GK::font (22.0f, true));
        g.drawText (juce::String (song != nullptr ? song->tempo : 72), tempoBox.withTrimmedTop (18), juce::Justification::centred);
    }

    auto seg = mixTab.getBounds().getUnion (notesTab.getBounds()).expanded (3);
    g.setColour (GK::ground);
    g.fillRoundedRectangle (seg.toFloat(), 6.0f);

    g.setColour (GK::ground);
    g.fillRoundedRectangle (masterBox.toFloat(), 6.0f);
    GK::label (g, "MASTER", masterBox.withTrimmedLeft (10).withWidth (60));
    g.setColour (GK::text);
    g.setFont (GK::mono (14.0f));
    g.drawText (juce::String (juce::roundToInt (session.master * 100.0)), masterBox.withTrimmedRight (8).removeFromRight (30),
                juce::Justification::centredRight);

    // Setlist
    GK::panelBox (g, setlistPanel);
    GK::label (g, "LISTA DEL SERVICIO", setlistPanel.withHeight (44).withTrimmedLeft (12));
    g.setColour (GK::line);
    g.fillRect (setlistPanel.getX(), setlistPanel.getY() + 44, setlistPanel.getWidth(), 1);

    // Tonic pad
    GK::panelBox (g, padPanel);
    g.setFont (GK::mono (11.0f));
    if (session.padPanelMode == 1)
    {
        int playing = 0;
        for (auto* f : fxButtons) playing += f->playing ? 1 : 0;
        if (playing > 0)
        {
            g.setColour (GK::accent);
            g.drawText (juce::String::fromUTF8 ("SONANDO · ") + juce::String (playing), padStatusArea, juce::Justification::centredRight);
        }
    }
    else
    {
        g.setColour (padKey >= 0 ? GK::accent : juce::Colour (0xff8a8a8a));
        g.drawText (padKey >= 0 ? juce::String::fromUTF8 ("SONANDO · ") + gk::noteName (padKey) : "DETENIDO", padStatusArea,
                    juce::Justification::centredRight);
    }
    {
        const bool fxMode = session.padPanelMode == 1;
        auto lv = fxMode ? fxLevelFader.getBounds() : padLevel.getBounds();
        GK::label (g, "NIVEL", lv.withX (padPanel.getX() + 12).withWidth (44));
        g.setColour (GK::text);
        g.setFont (GK::mono (13.0f));
        g.drawText (juce::String (juce::roundToInt ((fxMode ? session.fxVolume : session.padVolume) * 100.0)),
                    lv.withX (lv.getRight()).withWidth (30), juce::Justification::centredRight);
    }

    // Mixer or notes
    if (showingNotes)
    {
        GK::panelBox (g, notesPanel);
        GK::label (g, juce::String::fromUTF8 ("NOTAS · ") + (song != nullptr ? song->title.toUpperCase() : juce::String()),
                   notesPanel.reduced (24, 20).withHeight (20));
    }
    else
    {
        GK::panelBox (g, mixerPanel);
        g.setColour (GK::line);
        g.fillRect (mixerPanel.reduced (1).withTrimmedBottom (54));
        g.setColour (GK::bar);
        g.fillRect (effectsArea);
        g.setColour (GK::line);
        g.fillRect (effectsArea.withHeight (1));
        auto e = effectsArea.reduced (14, 0);
        GK::label (g, "REVERB", e.withWidth (64));
        g.setColour (GK::text);
        g.setFont (GK::mono (13.0f));
        g.drawText (juce::String (juce::roundToInt (session.reverb * 100.0)), reverb.getBounds().withX (reverb.getRight() + 6).withWidth (34),
                    juce::Justification::centredLeft);
        GK::label (g, "BRILLO", brightness.getBounds().withX (brightness.getX() - 64).withWidth (60));
        g.setColour (GK::text);
        g.drawText (juce::String (session.cutoff / 1000.0, 1) + " kHz",
                    brightness.getBounds().withX (brightness.getRight() + 6).withWidth (80), juce::Justification::centredLeft);
    }

    // Keyboard
    GK::panelBox (g, keyboardPanel);
    GK::label (g, "ZONAS DEL TECLADO", keyboardPanel.reduced (12, 10).withHeight (16));
    g.setColour (GK::muted);
    g.setFont (GK::mono (11.0f));
    g.drawText (juce::String::fromUTF8 ("Arrastra las puntas de cada barra · doble clic: todo el teclado"),
                keyboardPanel.reduced (12, 10).withHeight (16), juce::Justification::centredRight);
}
