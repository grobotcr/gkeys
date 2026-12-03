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

MidiLearnPanel::MidiLearnPanel (Host h) : host (std::move (h))
{
    for (int i = 0; i < gk::actionCount; ++i)
    {
        const juce::String id = gk::actionIds[i];
        auto* a = assign.add (new FlatButton ("Asignar"));
        a->fontSize = 13.0f;
        a->onClick = [this, id] { host.begin (id); refresh(); };
        addAndMakeVisible (a);
        auto* x = remove.add (new FlatButton ("Quitar"));
        x->fontSize = 13.0f;
        x->fill = GK::well;
        x->ink = GK::muted;
        x->onClick = [this, id] { host.clear (id); refresh(); };
        addAndMakeVisible (x);
    }
    setSize (560, 120 + gk::actionCount * 46);
    refresh();
    startTimerHz (5);
}

void MidiLearnPanel::refresh()
{
    const auto learning = host.learning();
    for (int i = 0; i < gk::actionCount; ++i)
    {
        const juce::String id = gk::actionIds[i];
        const bool waiting = learning == id;
        assign[i]->setButtonText (waiting ? juce::String::fromUTF8 ("Mueve el control…") : "Asignar");
        assign[i]->fill = waiting ? GK::accent : GK::raised;
        assign[i]->ink = waiting ? GK::onAccent : GK::text;
        assign[i]->repaint();
        remove[i]->setVisible (host.assignment (id) >= 0);
    }
    repaint();
}

void MidiLearnPanel::paint (juce::Graphics& g)
{
    g.fillAll (GK::panel);
    auto r = getLocalBounds().reduced (20);
    const int inputs = host.midiInputs();
    g.setColour (inputs > 0 ? GK::ok : GK::warn);
    g.fillEllipse (r.getX() + 0.0f, r.getY() + 7.0f, 8.0f, 8.0f);
    g.setColour (GK::text);
    g.setFont (GK::font (15.0f, true));
    g.drawText (juce::String (inputs) + " entrada(s) MIDI conectada(s)", r.removeFromTop (22).withTrimmedLeft (16),
                juce::Justification::centredLeft);
    g.setColour (GK::muted);
    g.setFont (GK::font (13.0f));
    g.drawFittedText (juce::String::fromUTF8 ("Toca Asignar y mueve un fader o pulsa un botón del teclado. "
                                              "El pedal de sustain (CC 64) funciona sin asignar."),
                      r.removeFromTop (44), juce::Justification::topLeft, 2);
    r.removeFromTop (14);
    for (int i = 0; i < gk::actionCount; ++i)
    {
        auto row = r.removeFromTop (46);
        g.setColour (GK::well);
        g.fillRect (row.withTop (row.getBottom() - 1));
        g.setColour (GK::text);
        g.setFont (GK::font (15.0f));
        g.drawText (gk::actionLabel (gk::actionIds[i]), row.removeFromLeft (240), juce::Justification::centredLeft);
        const int cc = host.assignment (gk::actionIds[i]);
        g.setColour (cc >= 0 ? GK::accent : GK::muted);
        g.setFont (GK::mono (13.0f));
        g.drawText (cc >= 0 ? "CC " + juce::String (cc) : "-", row.removeFromLeft (70), juce::Justification::centredLeft);
    }
}

void MidiLearnPanel::resized()
{
    auto r = getLocalBounds().reduced (20);
    r.removeFromTop (22 + 44 + 14);
    for (int i = 0; i < gk::actionCount; ++i)
    {
        auto row = r.removeFromTop (46).reduced (0, 5);
        row.removeFromLeft (310);
        remove[i]->setBounds (row.removeFromRight (80));
        row.removeFromRight (8);
        assign[i]->setBounds (row);
    }
}
