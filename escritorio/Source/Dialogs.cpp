#include "Dialogs.h"

void openDialog (const juce::String& title, juce::Component* content, juce::Component* parent)
{
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = title;
    options.content.setOwned (content);
    options.componentToCentreAround = parent;
    options.dialogBackgroundColour = GK::panel;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.launchAsync();
}

// MARK: - SongEditor

static void styleSlider (juce::Slider& s, int lo, int hi)
{
    s.setSliderStyle (juce::Slider::IncDecButtons);
    s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 48, 30);
    s.setRange (lo, hi, 1);
    s.setColour (juce::Slider::textBoxTextColourId, GK::text);
    s.setColour (juce::Slider::textBoxBackgroundColourId, GK::well);
    s.setColour (juce::Slider::textBoxOutlineColourId, GK::line);
}

SongEditor::SongEditor (const gk::Song& s, std::function<void (const gk::Song&, bool)> onChange,
                        std::function<void (int)> onChooseSound, std::function<gk::SoundRef (int)> currentSound)
    : song (s), changed (std::move (onChange)), chooseSound (std::move (onChooseSound)), soundFor (std::move (currentSound))
{
    for (auto* l : { &titleLabel, &keyLabel, &header })
    {
        l->setColour (juce::Label::textColourId, GK::muted);
        l->setFont (GK::font (13.0f, true));
        addAndMakeVisible (*l);
    }
    header.setText (juce::String::fromUTF8 ("CAPA · SONIDO · NOTA INICIAL · NOTA FINAL · TRANSPOSICIÓN"),
                    juce::dontSendNotification);

    title.setText (song.title, false);
    title.setFont (GK::font (18.0f));
    title.setColour (juce::TextEditor::backgroundColourId, GK::well);
    title.setColour (juce::TextEditor::textColourId, GK::text);
    title.setColour (juce::TextEditor::outlineColourId, GK::line);
    title.onTextChange = [this] { song.title = title.getText(); push (false); };
    addAndMakeVisible (title);

    for (int k = 0; k < 12; ++k) key.addItem (gk::noteName (k), k + 1);
    key.setSelectedId (song.key + 1, juce::dontSendNotification);
    key.onChange = [this] { song.key = key.getSelectedId() - 1; push (false); };
    addAndMakeVisible (key);

    for (int i = 0; i < 8; ++i)
    {
        auto& row = rows[(size_t) i];
        auto& layer = song.layers[(size_t) i];
        row.name.setText (gk::stripNames[i], juce::dontSendNotification);
        row.name.setFont (GK::font (14.0f, true));
        row.name.setColour (juce::Label::textColourId, GK::strips[i]);
        row.sound.setButtonText (gk::soundName (layer.sound));
        row.sound.fontSize = 13.0f;
        row.sound.justification = juce::Justification::centredLeft;
        row.sound.textInset = 10;
        row.sound.onClick = [this, i] { if (chooseSound) chooseSound (i); };
        styleSlider (row.low, 0, 127);
        styleSlider (row.high, 0, 127);
        styleSlider (row.transpose, -24, 24);
        row.low.setValue (layer.lowKey, juce::dontSendNotification);
        row.high.setValue (layer.highKey, juce::dontSendNotification);
        row.transpose.setValue (layer.transpose, juce::dontSendNotification);
        row.low.onValueChange = [this, i]
        {
            auto& l = song.layers[(size_t) i];
            l.lowKey = juce::jmin ((int) rows[(size_t) i].low.getValue(), l.highKey);
            rows[(size_t) i].low.setValue (l.lowKey, juce::dontSendNotification);
            push (false);
        };
        row.high.onValueChange = [this, i]
        {
            auto& l = song.layers[(size_t) i];
            l.highKey = juce::jmax ((int) rows[(size_t) i].high.getValue(), l.lowKey);
            rows[(size_t) i].high.setValue (l.highKey, juce::dontSendNotification);
            push (false);
        };
        row.transpose.onValueChange = [this, i]
        {
            song.layers[(size_t) i].transpose = (int) rows[(size_t) i].transpose.getValue();
            push (false);
        };
        for (juce::Component* c : { (juce::Component*) &row.name, (juce::Component*) &row.sound,
                                    (juce::Component*) &row.low, (juce::Component*) &row.high,
                                    (juce::Component*) &row.transpose })
            rowsHolder.addAndMakeVisible (c);
    }
    viewport.setViewedComponent (&rowsHolder, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    setSize (760, 640);
    startTimerHz (4);
}

void SongEditor::timerCallback()
{
    // The library can change a layer's sound while this editor is open.
    if (! soundFor) return;
    for (int i = 0; i < 8; ++i)
    {
        auto current = soundFor (i);
        song.layers[(size_t) i].sound = current;
        if (rows[(size_t) i].sound.getButtonText() != gk::soundName (current))
            rows[(size_t) i].sound.setButtonText (gk::soundName (current));
    }
}

void SongEditor::push (bool reload)
{
    if (changed) changed (song, reload);
}

void SongEditor::paint (juce::Graphics& g) { g.fillAll (GK::panel); }

void SongEditor::resized()
{
    auto r = getLocalBounds().reduced (20);
    auto top = r.removeFromTop (60);
    auto nameCol = top.removeFromLeft (top.getWidth() - 160);
    titleLabel.setBounds (nameCol.removeFromTop (20));
    title.setBounds (nameCol.removeFromTop (36).withTrimmedRight (16));
    keyLabel.setBounds (top.removeFromTop (20));
    key.setBounds (top.removeFromTop (36));
    r.removeFromTop (16);
    header.setBounds (r.removeFromTop (22));
    viewport.setBounds (r);

    const int w = r.getWidth() - viewport.getScrollBarThickness();
    rowsHolder.setSize (w, 8 * 52);
    for (int i = 0; i < 8; ++i)
    {
        auto row = juce::Rectangle<int> (0, i * 52, w, 52).reduced (0, 8);
        auto& c = rows[(size_t) i];
        c.name.setBounds (row.removeFromLeft (90));
        c.sound.setBounds (row.removeFromLeft (210).withTrimmedRight (10));
        const int each = row.getWidth() / 3;
        c.low.setBounds (row.removeFromLeft (each).withTrimmedRight (10));
        c.high.setBounds (row.removeFromLeft (each).withTrimmedRight (10));
        c.transpose.setBounds (row);
    }
}

// MARK: - MidiLearnPanel

static const char* const actionGroups[] = { "BOTONES", "PADS DE EFECTOS", "VOLUMEN Y EFECTOS", "VOLUMEN DE CADA CANAL", "ACTIVAR / APAGAR CANAL" };

MidiLearnPanel::MidiLearnPanel (Host h) : host (std::move (h))
{
    for (auto* group : actionGroups)
        for (int i = 0; i < gk::actionCount; ++i)
            if (gk::actionGroup (gk::actionIds[i]) == group) actions.add (gk::actionIds[i]);

    auto styleCombo = [] (juce::ComboBox& c)
    {
        c.setColour (juce::ComboBox::backgroundColourId, GK::raised);
        c.setColour (juce::ComboBox::textColourId, GK::text);
        c.setColour (juce::ComboBox::outlineColourId, GK::line);
    };
    keyboardChannel.addItem ("Todos los canales", 1);
    for (int c = 0; c < 16; ++c) keyboardChannel.addItem ("Canal " + juce::String (c + 1), c + 2);
    keyboardChannel.onChange = [this] { host.setKeyboardChannel (keyboardChannel.getSelectedId() - 2); };
    for (int c = 0; c < 16; ++c) drumChannel.addItem ("Canal " + juce::String (c + 1), c + 1);
    drumChannel.onChange = [this] { host.setDrumChannel (drumChannel.getSelectedId() - 1); };
    styleCombo (keyboardChannel);
    styleCombo (drumChannel);
    drumVolume.setSliderStyle (juce::Slider::LinearHorizontal);
    drumVolume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    drumVolume.setRange (0.0, 1.0, 0.01);
    drumVolume.setColour (juce::Slider::trackColourId, GK::warn);
    drumVolume.onValueChange = [this] { host.setDrumVolume (drumVolume.getValue()); };
    drumSound.justification = juce::Justification::centredLeft;
    drumSound.textInset = 12;
    drumSound.onClick = [this] { host.chooseDrumSound(); };
    detect.onClick = [this] { if (host.detectingDrums()) host.begin ({}); else host.detectDrumChannel(); refresh(); };
    ignoreButton.onClick = [this] { host.begin (host.learning() == "ignore" ? juce::String() : juce::String ("ignore")); refresh(); };
    for (auto* c : { (juce::Component*) &keyboardChannel, (juce::Component*) &drumChannel, (juce::Component*) &drumVolume,
                     (juce::Component*) &drumSound, (juce::Component*) &detect, (juce::Component*) &ignoreButton })
        content.addAndMakeVisible (c);

    for (auto& id : actions)
    {
        auto* a = assign.add (new FlatButton ("Asignar"));
        a->fontSize = 13.0f;
        a->onClick = [this, id] { host.begin (host.learning() == id ? juce::String() : id); refresh(); };
        content.addAndMakeVisible (a);
        auto* x = clearButtons.add (new FlatButton ("Quitar"));
        x->fontSize = 13.0f;
        x->fill = GK::well;
        x->ink = GK::muted;
        x->onClick = [this, id] { host.clear (id); refresh(); };
        content.addChildComponent (x);
    }
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    setSize (640, 700);
    refresh();
    startTimerHz (6);
}

MidiLearnPanel::~MidiLearnPanel()
{
    stopTimer();
    if (host.begin) host.begin ({}); // closing the panel stops any learning
}

void MidiLearnPanel::paint (juce::Graphics& g) { g.fillAll (GK::panel); }

void MidiLearnPanel::resized()
{
    viewport.setBounds (getLocalBounds());
    layout();
}

void MidiLearnPanel::refresh()
{
    const auto& session = host.session();
    const auto learning = host.learning();
    keyboardChannel.setSelectedId (session.keyboardChannel + 2, juce::dontSendNotification);
    drumChannel.setSelectedId (session.drumChannel + 1, juce::dontSendNotification);
    if (! drumVolume.isMouseButtonDown()) drumVolume.setValue (session.drumVolume, juce::dontSendNotification);
    drumSound.setButtonText (session.drumSound.kind.isEmpty() ? juce::String::fromUTF8 ("Elige un kit de batería…")
                                                              : gk::soundName (session.drumSound));
    const bool detecting = host.detectingDrums();
    detect.setButtonText (detecting ? juce::String::fromUTF8 ("Toca un pad del teclado…") : juce::String ("Detectar canal: tocar un pad"));
    detect.fill = detecting ? GK::accent : GK::raised;
    detect.ink = detecting ? GK::onAccent : GK::text;
    ignoreButton.setButtonText (learning == "ignore" ? juce::String::fromUTF8 ("Toca el botón que quieres silenciar…")
                                                     : juce::String::fromUTF8 ("Ignorar un botón o pad"));
    ignoreButton.fill = learning == "ignore" ? GK::accent : GK::raised;
    ignoreButton.ink = learning == "ignore" ? GK::onAccent : GK::text;

    for (int i = 0; i < actions.size(); ++i)
    {
        const bool waiting = learning == actions[i];
        assign[i]->setButtonText (waiting ? juce::String::fromUTF8 ("Toca el control…") : juce::String ("Asignar"));
        assign[i]->fill = waiting ? GK::accent : GK::raised;
        assign[i]->ink = waiting ? GK::onAccent : GK::text;
        bool bound = false;
        for (auto& b : session.bindings) bound = bound || b.action == actions[i];
        clearButtons[i]->setVisible (bound);
    }

    std::vector<int> ignored;
    for (int i = 0; i < (int) session.bindings.size(); ++i)
        if (session.bindings[(size_t) i].action == "ignore") ignored.push_back (i);
    if (ignored != ignoredIndex)
    {
        ignoredIndex = ignored;
        ignoredRemove.clear();
        for (int index : ignoredIndex)
        {
            auto* x = ignoredRemove.add (new FlatButton ("Quitar"));
            x->fontSize = 13.0f;
            x->fill = GK::well;
            x->ink = GK::muted;
            x->onClick = [this, index] { host.removeBinding (index); refresh(); };
            content.addAndMakeVisible (x);
        }
    }
    for (auto* b : { &drumSound, &detect, &ignoreButton }) b->repaint();
    for (auto* b : assign) b->repaint();
    layout();
}

void MidiLearnPanel::layout()
{
    const auto& session = host.session();
    const int w = juce::jmax (400, viewport.getWidth() - viewport.getScrollBarThickness());
    const int pad = 20;
    int y = pad;
    std::vector<Line> lines;
    auto text = [&] (int height, const juce::String& t, int style)
    {
        lines.push_back ({ { pad, y, w - 2 * pad, height }, t, style });
        y += height;
    };

    const int inputs = host.midiInputs();
    text (24, juce::String (inputs) + " entrada(s) MIDI conectada(s)", 1);
    text (26, juce::String::fromUTF8 ("Último mensaje: ") + host.lastEvent(), 2);
    text (36, juce::String::fromUTF8 ("Toca cualquier botón, pad o fader del teclado y aquí verás qué envía."), 3);
    y += 10;

    text (28, "TECLADO", 0);
    keyboardChannel.setBounds (pad, y, w - 2 * pad, 40);
    y += 46;
    text (36, juce::String::fromUTF8 ("Con un canal elegido, solo las notas de ese canal tocan los sonidos."), 3);
    y += 10;

    text (28, juce::String::fromUTF8 ("PADS DE PERCUSIÓN"), 0);
    drumSound.setBounds (pad, y, w - 2 * pad, 44);
    y += 50;
    drumChannel.setBounds (pad, y, 150, 40);
    detect.setBounds (pad + 160, y, w - 2 * pad - 160, 40);
    y += 46;
    lines.push_back ({ { pad, y, 80, 36 }, "Volumen", 1 });
    drumVolume.setBounds (pad + 80, y, w - 2 * pad - 80, 36);
    y += 40;
    text (36, juce::String::fromUTF8 ("Las notas del canal de los pads nunca tocan el piano. Elige un SF2 de batería General MIDI."), 3);
    y += 10;

    juce::String currentGroup;
    for (int i = 0; i < actions.size(); ++i)
    {
        const auto group = gk::actionGroup (actions[i]);
        if (group != currentGroup) { y += 6; text (28, group, 0); currentGroup = group; }
        auto row = juce::Rectangle<int> (pad, y, w - 2 * pad, 44);
        juce::StringArray bound;
        for (auto& b : session.bindings) if (b.action == actions[i]) bound.add (b.controlLabel());
        lines.push_back ({ row.withWidth (260), gk::actionLabel (actions[i]), 1 });
        lines.push_back ({ row.withTrimmedLeft (260).withTrimmedRight (200), bound.joinIntoString (", "), 2 });
        clearButtons[i]->setBounds (row.removeFromRight (80).reduced (0, 5));
        row.removeFromRight (8);
        assign[i]->setBounds (row.removeFromRight (110).reduced (0, 5));
        y += 44;
    }

    y += 6;
    text (28, "CONTROLES IGNORADOS", 0);
    for (size_t k = 0; k < ignoredIndex.size(); ++k)
    {
        auto row = juce::Rectangle<int> (pad, y, w - 2 * pad, 40);
        const auto index = (size_t) ignoredIndex[k];
        if (index < session.bindings.size()) lines.push_back ({ row.withTrimmedRight (100), session.bindings[index].controlLabel(), 2 });
        ignoredRemove[(int) k]->setBounds (row.removeFromRight (80).reduced (0, 4));
        y += 40;
    }
    ignoreButton.setBounds (pad, y + 4, w - 2 * pad, 42);
    y += 52;
    text (36, juce::String::fromUTF8 ("Por ejemplo Play, Stop o Grabar: después de ignorarlos ya no suenan ni hacen nada."), 3);
    y += pad;

    content.lines = std::move (lines);
    content.setSize (w, y);
    content.repaint();
}

void MidiLearnPanel::Content::paint (juce::Graphics& g)
{
    g.fillAll (GK::panel);
    for (auto& line : lines)
    {
        switch (line.style)
        {
            case 0: GK::label (g, line.text, line.area); break;
            case 2:
                g.setColour (GK::accent);
                g.setFont (GK::mono (13.0f));
                g.drawText (line.text, line.area, juce::Justification::centredLeft, true);
                break;
            case 3:
                g.setColour (GK::muted);
                g.setFont (GK::font (13.0f));
                g.drawFittedText (line.text, line.area, juce::Justification::topLeft, 2);
                break;
            default:
                g.setColour (GK::text);
                g.setFont (GK::font (15.0f));
                g.drawText (line.text, line.area, juce::Justification::centredLeft, true);
        }
    }
}
