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

    for (auto* b : { &octaveDown, &octaveUp, &transposeDown, &transposeUp })
    {
        b->fontSize = 22.0f;
        b->radius = 5.0f;
        addAndMakeVisible (b);
    }
    octaveDown.onClick = [this] { shiftOctave (-1); };
    octaveUp.onClick = [this] { shiftOctave (1); };
    transposeDown.onClick = [this] { shiftTranspose (-1); };
    transposeUp.onClick = [this] { shiftTranspose (1); };
    octaveDown.setTitle ("Bajar octava");
    octaveUp.setTitle ("Subir octava");
    transposeDown.setTitle ("Transponer un semitono abajo");
    transposeUp.setTitle ("Transponer un semitono arriba");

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

    engine.onControl = [this] (int cc, int value) { handleControl (cc, value); };
    engine.onStatusChanged = [this]
    {
        padSoundButton.setButtonText (engine.padStatus() == "loading" ? juce::String::fromUTF8 ("Cargando…")
                                                                      : gk::soundName (session.padSound));
        if (auto* song = current())
            for (int i = 0; i < 8; ++i) strips[i]->setLayer (song->layers[(size_t) i], engine.layerStatus (i));
    };

    library.onChanged = [this] { libraryView.refreshEntries(); };
    libraryView.setFolders (session.libraryFolders);
    libraryView.onClose = [this] { libraryView.setVisible (false); };
    libraryView.onAudition = [this] (const gk::SoundRef& ref) { engine.auditionSound (ref); };
    libraryView.onFoldersChanged = [this] (const juce::StringArray& folders)
    {
        session.libraryFolders = folders;
        save();
        library.setFolders (folders);
    };
    libraryView.onRescan = [this]
    {
        if (platform::isAndroid) platform::androidSoundsFolder().createDirectory();
        library.setFolders (session.libraryFolders);
    };
    libraryView.onLoad = [this] (int strip, const gk::SoundRef& ref)
    {
        if (strip == 8)
        {
            session.padSound = ref;
            engine.setPadSound (ref);
            save();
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
    library.setFolders (session.libraryFolders);
    engine.setMaster (session.master);
    engine.setPadLevel (session.padVolume);
    engine.setReverb (session.reverb);
    engine.setCutoff (session.cutoff);
    engine.setPadSound (session.padSound);
    if (auto* song = current()) engine.loadSong (*song);

    setShowingNotes (false);
    refresh();
    setWantsKeyboardFocus (true);
    setSize (1180, 796);
    startTimer (1000);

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
    keyboard.setSong (song);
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

void MainComponent::handleControl (int cc, int value)
{
    if (learning.isNotEmpty())
    {
        for (auto it = session.assignments.begin(); it != session.assignments.end();)
            it = it->second == cc ? session.assignments.erase (it) : std::next (it);
        session.assignments[learning] = cc;
        learning = {};
        save();
        return;
    }
    juce::String action;
    for (auto& [id, assigned] : session.assignments)
        if (assigned == cc) action = id;
    if (action.isEmpty()) return;

    const double amount = value / 127.0;
    if (action == "master") { session.master = amount; master.setValue (amount); engine.setMaster (amount); save(); repaint(); return; }
    if (action == "padVolume")
    {
        session.padVolume = amount * 0.6;
        padLevel.setValue (session.padVolume);
        engine.setPadLevel (session.padVolume);
        save();
        repaint();
        return;
    }
    for (int i = 0; i < 8; ++i)
        if (action == gk::actionIds[i + 1])
        {
            if (auto* song = current()) { auto copy = *song; copy.layers[(size_t) i].volume = amount; update (copy, false); }
            return;
        }
    // Buttons: act once per press.
    if (value >= 64 && heldButtons.count (cc) == 0)
    {
        heldButtons.insert (cc);
        if (action == "nextSong") step (1);
        else if (action == "previousSong") step (-1);
        else if (action == "padToggle") togglePad (current() != nullptr ? current()->key : 0);
        else if (action == "octaveDown") shiftOctave (-1);
        else if (action == "octaveUp") shiftOctave (1);
        else if (action == "transposeDown") shiftTranspose (-1);
        else if (action == "transposeUp") shiftTranspose (1);
    }
    else if (value < 64)
    {
        heldButtons.erase (cc);
    }
}

void MainComponent::timerCallback()
{
    midiStatus.setButtonText (engine.midiInputCount() > 0 ? "MIDI conectado" : "Sin MIDI");
    audioStatus.setButtonText (engine.deviceManager.getCurrentAudioDevice() != nullptr ? engine.outputName() : "Sin audio");
}

// MARK: - Menus and dialogs

void MainComponent::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem (4, juce::String::fromUTF8 ("Biblioteca de sonidos…"));
    menu.addItem (1, juce::String::fromUTF8 ("Salida de audio…"));
    menu.addItem (2, juce::String::fromUTF8 ("Controles MIDI…"));
    menu.addItem (3, juce::String::fromUTF8 ("Editar canción y sonidos…"), current() != nullptr);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton), [this] (int r)
    {
        if (r == 1) openAudioSettings();
        if (r == 2) openMidiLearn();
        if (r == 3) openEditor();
        if (r == 4) openLibrary (0);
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
    MidiLearnPanel::Host host;
    host.assignment = [this] (const juce::String& id)
    {
        auto it = session.assignments.find (id);
        return it == session.assignments.end() ? -1 : it->second;
    };
    host.learning = [this] { return learning; };
    host.begin = [this] (const juce::String& id) { learning = id; };
    host.clear = [this] (const juce::String& id) { session.assignments.erase (id); save(); };
    host.midiInputs = [this] { return engine.midiInputCount(); };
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
    if (strip == 8) libraryView.open (8, session.padSound);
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
        titleArea = t.removeFromLeft (170);
        t.removeFromLeft (8);
        next.setBounds (t.removeFromLeft (44).withSizeKeepingCentre (44, 44));
        t.removeFromLeft (10);
        keyBox = t.removeFromLeft (64).withSizeKeepingCentre (64, 52);
        t.removeFromLeft (8);
        octaveBox = t.removeFromLeft (150).withSizeKeepingCentre (150, 52);
        t.removeFromLeft (6);
        transposeBox = t.removeFromLeft (150).withSizeKeepingCentre (150, 52);
        for (auto [box, down, up] : { std::tuple (octaveBox, &octaveDown, &octaveUp), std::tuple (transposeBox, &transposeDown, &transposeUp) })
        {
            down->setBounds (box.reduced (4).removeFromLeft (38));
            up->setBounds (box.reduced (4).removeFromRight (38));
        }

        menuButton.setBounds (t.removeFromRight (44).withSizeKeepingCentre (44, 44));
        t.removeFromRight (8);
        masterBox = t.removeFromRight (170).withSizeKeepingCentre (170, 48);
        master.setBounds (masterBox.withTrimmedLeft (70).withTrimmedRight (36).withSizeKeepingCentre (masterBox.getWidth() - 106, 44));
        t.removeFromRight (8);
        panicButton.setBounds (t.removeFromRight (112).withSizeKeepingCentre (112, 44));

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

    padPanel = left.removeFromBottom (12 + 18 + 8 + 40 + 10 + 93 + 10 + 44 + 12);
    left.removeFromBottom (8);
    setlistPanel = left;
    addButton.setBounds (setlistPanel.getRight() - 96, setlistPanel.getY() + 2, 92, 40);
    songViewport.setBounds (setlistPanel.reduced (1).withTrimmedTop (44));
    songList.setSize (songViewport.getMaximumVisibleWidth(), songList.getHeight());
    {
        auto p = padPanel.reduced (12);
        padStatusArea = p.removeFromTop (18);
        p.removeFromTop (8);
        padSoundButton.setBounds (p.removeFromTop (40));
        p.removeFromTop (10);
        auto grid = p.removeFromTop (93);
        const int w = (grid.getWidth() - 5 * 5) / 6;
        for (int k = 0; k < 12; ++k)
            padKeys[k]->setBounds (grid.getX() + (k % 6) * (w + 5), grid.getY() + (k / 6) * 49, w, 44);
        p.removeFromTop (10);
        padLevel.setBounds (p.removeFromTop (44).withTrimmedLeft (50).withTrimmedRight (34));
    }

    keyboardPanel = body.removeFromBottom (150);
    keyboard.setBounds (keyboardPanel.reduced (12, 10).withTrimmedTop (20));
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
    shiftBox (transposeBox, "TRANSP.", song != nullptr ? song->transpose : 0);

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
    GK::label (g, "PAD DE TONALIDAD", padStatusArea);
    g.setFont (GK::mono (11.0f));
    g.setColour (padKey >= 0 ? GK::accent : juce::Colour (0xff8a8a8a));
    g.drawText (padKey >= 0 ? juce::String::fromUTF8 ("SONANDO · ") + gk::noteName (padKey) : "DETENIDO", padStatusArea,
                juce::Justification::centredRight);
    {
        auto lv = padLevel.getBounds();
        GK::label (g, "NIVEL", lv.withX (padPanel.getX() + 12).withWidth (44));
        g.setColour (GK::text);
        g.setFont (GK::mono (13.0f));
        g.drawText (juce::String (juce::roundToInt (session.padVolume * 100.0)), lv.withX (lv.getRight()).withWidth (30),
                    juce::Justification::centredRight);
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
    g.drawText (juce::String::fromUTF8 ("C3 – C7"), keyboardPanel.reduced (12, 10).withHeight (16), juce::Justification::centredRight);
}
