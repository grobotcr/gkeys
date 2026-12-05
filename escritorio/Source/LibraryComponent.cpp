#include "LibraryComponent.h"
#include "AndroidSupport.h"

static const juce::StringArray& categoryNames()
{
    static const juce::StringArray names { "Todos", "Pianos", "Keys", "Pads", "Synth", "Cuerdas",
                                           juce::String::fromUTF8 ("Percusión"), "Otros" };
    return names;
}
static const char* const formatNames[] = { "Todos", "SF2", "SFZ", "WAV" };

static juce::String targetName (int strip)
{
    if (strip == 9) return juce::String::fromUTF8 ("PERCUSIÓN");
    return strip == 8 ? juce::String ("PAD DE TONALIDAD") : juce::String (gk::stripNames[strip]);
}
static juce::Colour targetColour (int strip) { return strip == 9 ? GK::warn : strip == 8 ? GK::accent : GK::strips[strip]; }

static juce::Colour formatColour (const juce::String& f)
{
    if (f == "SFZ") return GK::accent;
    if (f == "WAV") return GK::warn;
    return juce::Colour (0xff7aa7ff);
}

static juce::String sizeText (juce::int64 bytes)
{
    if (bytes <= 0) return "-";
    if (bytes < 1024 * 1024) return juce::String (juce::jmax<juce::int64> (1, bytes / 1024)) + " KB";
    if (bytes < (juce::int64) 1024 * 1024 * 1024) return juce::String (juce::roundToInt ((double) bytes / (1024.0 * 1024.0))) + " MB";
    return juce::String ((double) bytes / (1024.0 * 1024.0 * 1024.0), 1) + " GB";
}

static juce::String formatOf (const LibraryEntry& e)
{
    return gk::formatLabel (e.ref.kind);
}

LibraryComponent::LibraryComponent (Library& lib) : library (lib)
{
    setOpaque (true);
    back.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path p;
        p.startNewSubPath (r.getX() + 21.0f, r.getCentreY() - 6.0f);
        p.lineTo (r.getX() + 15.0f, r.getCentreY());
        p.lineTo (r.getX() + 21.0f, r.getCentreY() + 6.0f);
        g.setColour (GK::text);
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    back.justification = juce::Justification::centredLeft;
    back.textInset = 32;
    back.onClick = [this] { if (onClose) onClose(); };
    if (platform::isAndroid)
    {
        // Android: sounds live in the tablet's G-KEYS folder; no folder picker.
        addFolder.setButtonText ("Actualizar");
        addFolder.onClick = [this] { if (onRescan) onRescan(); repaint(); };
        importFile.setButtonText ("Permitir archivos");
        importFile.onClick = [] { platform::openAllFilesAccessSettings(); };
    }
    else
    {
        addFolder.onClick = [this] { chooseFolder (false); };
        importFile.onClick = [this] { chooseFolder (true); };
    }
    listen.decorate = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path p;
        const float x = r.getCentreX() - 46.0f, y = r.getCentreY();
        p.addTriangle (x, y - 6.0f, x, y + 6.0f, x + 10.0f, y);
        g.setColour (GK::text);
        g.fillPath (p);
    };
    listen.onClick = [this] { if (auto* e = selectedEntry(); e != nullptr && onAudition) onAudition (e->ref); };
    load.fill = GK::accent;
    load.ink = GK::onAccent;
    load.fontSize = 16.0f;
    load.outline = false;
    load.onClick = [this] { if (auto* e = selectedEntry(); e != nullptr && onLoad) onLoad (strip, e->ref); };
    for (auto* b : { &back, &addFolder, &importFile, &listen, &load, &octaveDown, &octaveUp, &hideButton }) addAndMakeVisible (b);
    octaveDown.fontSize = octaveUp.fontSize = 20.0f;
    octaveDown.onClick = [this] { if (auto* e = selectedEntry(); e != nullptr && onShiftOctave) { onShiftOctave (e->ref, -1); list.repaint(); repaint (detailPanel); } };
    octaveUp.onClick = [this] { if (auto* e = selectedEntry(); e != nullptr && onShiftOctave) { onShiftOctave (e->ref, 1); list.repaint(); repaint (detailPanel); } };
    hideButton.fill = juce::Colours::transparentBlack;
    hideButton.ink = GK::muted;
    hideButton.outline = false;
    hideButton.fontSize = 13.0f;
    hideButton.onClick = [this] { if (auto* e = selectedEntry()) showSoundMenu (*e); };

    search.setTextToShowWhenEmpty ("Buscar por nombre o carpeta", GK::muted);
    search.setFont (GK::font (15.0f));
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::textColourId, GK::text);
    search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    search.setIndents (4, 12);
    search.onTextChange = [this] { applyFilter(); };
    addAndMakeVisible (search);

    for (auto& name : categoryNames())
    {
        auto* b = categoryButtons.add (new FlatButton (name));
        b->outline = false;
        b->radius = 0.0f;
        b->fontSize = 15.0f;
        b->justification = juce::Justification::centredLeft;
        b->textInset = 14;
        b->onClick = [this, n = name] { category = n; styleChips(); applyFilter(); };
        addAndMakeVisible (b);
    }
    for (auto* name : formatNames)
    {
        auto* b = formatButtons.add (new FlatButton (name));
        b->radius = 16.0f;
        b->fontSize = 13.0f;
        b->onClick = [this, n = juce::String (name)] { format = n; styleChips(); applyFilter(); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < 8; ++i)
    {
        auto* b = stripButtons.add (new FlatButton (gk::stripNames[i]));
        b->fontSize = 11.0f;
        b->radius = 5.0f;
        b->onClick = [this, i] { strip = i; styleChips(); repaint(); };
        addAndMakeVisible (b);
    }

    list.setRowHeight (56);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, GK::track);
    addAndMakeVisible (list);
    styleChips();
}

void LibraryComponent::open (int s, const gk::SoundRef& current)
{
    strip = s;
    category = s == 9 ? juce::String::fromUTF8 ("Percusión") : juce::String ("Todos");
    selectedRef = current;
    styleChips();
    refreshEntries();
    setVisible (true);
    toFront (true);
}

void LibraryComponent::setFolders (const juce::StringArray& f)
{
    folders = f;
    repaint();
}

void LibraryComponent::refreshEntries()
{
    all = library.entries();
    detected.clear();
    for (auto& e : all)
    {
        detected[gk::soundKey (e.ref)] = e.category;
        if (categoryFor)
            if (auto chosen = categoryFor (e.ref); chosen.isNotEmpty()) e.category = chosen;
    }
    applyFilter();
}

void LibraryComponent::applyFilter()
{
    visible.clear();
    const auto query = search.getText().trim().toLowerCase();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        auto& e = all[(size_t) i];
        if (category != "Todos" && e.category != category) continue;
        if (format != "Todos" && formatOf (e) != format) continue;
        if (query.isNotEmpty() && ! (e.ref.name.toLowerCase().contains (query) || e.source.toLowerCase().contains (query))) continue;
        visible.push_back (i);
    }
    list.updateContent();
    int row = -1;
    for (int r = 0; r < (int) visible.size(); ++r)
        if (all[(size_t) visible[(size_t) r]].ref == selectedRef) row = r;
    if (row < 0 && ! visible.empty()) row = 0;
    if (row >= 0) list.selectRow (row, false, true);
    else list.deselectAllRows();
    list.repaint();
    repaint();
}

void LibraryComponent::styleChips()
{
    for (int i = 0; i < categoryButtons.size(); ++i)
    {
        const bool on = category == categoryNames()[i];
        categoryButtons[i]->fill = on ? GK::raised : juce::Colours::transparentBlack;
        categoryButtons[i]->ink = on ? juce::Colours::white : juce::Colour (0xffbdbdbd);
        categoryButtons[i]->decorate = on ? std::function<void (juce::Graphics&, juce::Rectangle<float>)> (
            [] (juce::Graphics& g, juce::Rectangle<float> r) { g.setColour (GK::accent); g.fillRect (r.withWidth (3.0f)); }) : nullptr;
        categoryButtons[i]->repaint();
    }
    for (int i = 0; i < formatButtons.size(); ++i)
    {
        const bool on = format == formatNames[i];
        formatButtons[i]->fill = on ? GK::accent : juce::Colours::transparentBlack;
        formatButtons[i]->ink = on ? GK::onAccent : juce::Colour (0xffbdbdbd);
        formatButtons[i]->outline = ! on;
        formatButtons[i]->repaint();
    }
    for (int i = 0; i < stripButtons.size(); ++i)
    {
        const bool on = strip == i;
        stripButtons[i]->fill = on ? GK::strips[i] : juce::Colour (0xff333333);
        stripButtons[i]->ink = on ? juce::Colour (0xff121212) : juce::Colour (0xffbdbdbd);
        stripButtons[i]->repaint();
    }
    load.setButtonText (strip == 9 ? juce::String::fromUTF8 ("Usar en los pads de percusión")
                        : strip == 8 ? juce::String ("Cargar en el pad") : "Cargar en " + juce::String (gk::stripNames[strip]));
}

const LibraryEntry* LibraryComponent::selectedEntry() const
{
    const int row = list.getSelectedRow();
    if (row < 0 || row >= (int) visible.size()) return nullptr;
    return &all[(size_t) visible[(size_t) row]];
}

void LibraryComponent::selectedRowsChanged (int)
{
    if (auto* e = selectedEntry()) selectedRef = e->ref;
    repaint (detailPanel);
}

void LibraryComponent::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= (int) visible.size()) return;
    if (e.mods.isPopupMenu() || e.getLengthOfMousePress() > 550) showSoundMenu (all[(size_t) visible[(size_t) row]]);
}

void LibraryComponent::showSoundMenu (const LibraryEntry& entry)
{
    juce::PopupMenu menu;
    menu.addSectionHeader (entry.ref.name);
    menu.addItem (1, "Subir una octava");
    menu.addItem (2, "Bajar una octava");
    menu.addItem (3, "Octava original");
    menu.addSeparator();
    juce::PopupMenu categories;
    const auto key = gk::soundKey (entry.ref);
    const auto guessed = detected.count (key) > 0 ? detected[key] : entry.category;
    const bool manual = categoryFor && categoryFor (entry.ref).isNotEmpty();
    categories.addItem (100, juce::String::fromUTF8 ("Automática (") + guessed + ")", true, ! manual);
    categories.addSeparator();
    for (int i = 1; i < categoryNames().size(); ++i)
        categories.addItem (100 + i, categoryNames()[i], true, manual && entry.category == categoryNames()[i]);
    menu.addSubMenu (juce::String::fromUTF8 ("Mover a categoría"), categories);
    menu.addSeparator();
    menu.addItem (4, "Quitar de la biblioteca");
    auto ref = entry.ref;
    juce::Component::SafePointer<LibraryComponent> safe (this);
    menu.showMenuAsync ({}, [safe, ref] (int r)
    {
        if (safe == nullptr) return;
        if (r >= 1 && r <= 3 && safe->onShiftOctave) safe->onShiftOctave (ref, r == 1 ? 1 : r == 2 ? -1 : 0);
        if (r >= 100 && r < 100 + categoryNames().size() && safe->onSetCategory)
        {
            safe->onSetCategory (ref, r == 100 ? juce::String() : categoryNames()[r - 100]);
            safe->refreshEntries();
        }
        if (r == 4)
        {
            const auto text = juce::String::fromUTF8 ("Se quitará de la lista; el archivo no se borra de tu disco. "
                                                      "Los canales que lo usan conservan el sonido hasta que elijas otro. "
                                                      "Para verlo de nuevo: menú > Restaurar sonidos quitados.");
            auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon,
                                                                         juce::String::fromUTF8 ("¿Quitar «") + ref.name + juce::String::fromUTF8 ("»?"),
                                                                         text, "Quitar", "Cancelar", safe.getComponent());
            juce::AlertWindow::showAsync (options, [safe, ref] (int choice)
            {
                if (safe != nullptr && choice == 1 && safe->onHide) safe->onHide (ref);
            });
        }
        if (safe != nullptr) { safe->list.repaint(); safe->repaint(); }
    });
}

void LibraryComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (row >= 0 && row < (int) visible.size() && onLoad) onLoad (strip, all[(size_t) visible[(size_t) row]].ref);
}

void LibraryComponent::chooseFolder (bool fileMode)
{
    chooser = std::make_unique<juce::FileChooser> (fileMode ? juce::String::fromUTF8 ("Elige uno o varios sonidos (SF2, SFZ o WAV)")
                                                            : juce::String::fromUTF8 ("Elige una carpeta con sonidos"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   fileMode ? "*.sf2;*.sfz;*.wav;*.aif;*.aiff;*.flac" : "");
    const int flags = juce::FileBrowserComponent::openMode
                    | (fileMode ? juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems
                                : juce::FileBrowserComponent::canSelectDirectories);
    chooser->launchAsync (flags, [this, fileMode] (const juce::FileChooser& fc)
    {
        const auto picked = fc.getResults();
        if (picked.isEmpty()) return;
        if (fileMode)
        {
            // Only the chosen files are added, never the folder they are in.
            juce::StringArray paths;
            for (auto& file : picked) if (file.existsAsFile()) paths.add (file.getFullPathName());
            if (paths.isEmpty()) return;
            const auto& last = picked.getLast();
            selectedRef = {};
            selectedRef.path = last.getFullPathName();
            selectedRef.kind = last.hasFileExtension ("sfz") ? "sfz" : last.hasFileExtension ("sf2") ? "sf2" : "wav";
            if (onFilesAdded) onFilesAdded (paths);
        }
        else if (! folders.contains (picked[0].getFullPathName()))
        {
            folders.add (picked[0].getFullPathName());
            if (onFoldersChanged) onFoldersChanged (folders);
        }
        repaint();
    });
}

void LibraryComponent::mouseUp (const juce::MouseEvent& e)
{
    // Right-click a folder to remove it from the library.
    if (platform::isAndroid || ! foldersPanel.contains (e.getPosition())) return;
    if (! e.mods.isPopupMenu() && e.getLengthOfMousePress() < 550) return;
    const int index = (e.getPosition().y - foldersPanel.getY() - 36) / 46;
    if (index < 0 || index >= folders.size()) return;
    juce::PopupMenu menu;
    menu.addItem (1, "Quitar de la biblioteca");
    menu.showMenuAsync ({}, [this, index] (int r)
    {
        if (r != 1 || index >= folders.size()) return;
        folders.remove (index);
        if (onFoldersChanged) onFoldersChanged (folders);
        repaint();
    });
}

// MARK: - Layout and painting

void LibraryComponent::resized()
{
    auto r = getLocalBounds();
    header = r.removeFromTop (68);
    {
        auto h = header.reduced (12, 0);
        back.setBounds (h.removeFromLeft (130).withSizeKeepingCentre (130, 44));
        importFile.setBounds (h.removeFromRight (160).withSizeKeepingCentre (160, 44));
        h.removeFromRight (10);
        addFolder.setBounds (h.removeFromRight (170).withSizeKeepingCentre (170, 44));
        h.removeFromRight (10);
        searchBox = h.removeFromRight (300).withSizeKeepingCentre (300, 44);
        search.setBounds (searchBox.withTrimmedLeft (34));
    }
    auto body = r.reduced (8);
    auto left = body.removeFromLeft (220);
    body.removeFromLeft (8);
    detailPanel = body.removeFromRight (300);
    body.removeFromRight (8);
    listPanel = body;

    categoriesPanel = left.removeFromTop (20 + 36 + 40 * categoryNames().size());
    left.removeFromTop (8);
    formatsPanel = left.removeFromTop (20 + 30 + 2 * 38);
    left.removeFromTop (8);
    foldersPanel = left;

    for (int i = 0; i < categoryButtons.size(); ++i)
        categoryButtons[i]->setBounds (categoriesPanel.getX() + 1, categoriesPanel.getY() + 36 + i * 40, categoriesPanel.getWidth() - 2, 40);
    {
        auto f = formatsPanel.reduced (12, 0).withTrimmedTop (40);
        int x = f.getX(), y = f.getY();
        for (auto* b : formatButtons)
        {
            const int w = GK::font (13.0f, true).getStringWidth (b->getButtonText()) + 26;
            if (x + w > f.getRight()) { x = f.getX(); y += 38; }
            b->setBounds (x, y, w, 32);
            x += w + 6;
        }
    }

    listHeader = listPanel.withHeight (36);
    list.setBounds (listPanel.reduced (1).withTrimmedTop (36));

    auto d = detailPanel.reduced (16);
    load.setBounds (d.removeFromBottom (48));
    d.removeFromBottom (14);
    auto grid = d.removeFromBottom (77);
    const int w = (grid.getWidth() - 15) / 4;
    for (int i = 0; i < 8; ++i)
        stripButtons[i]->setBounds (grid.getX() + (i % 4) * (w + 5), grid.getY() + (i / 4) * 41, w, 36);
    d.removeFromBottom (36);
    listen.setBounds (d.removeFromBottom (44));
    d.removeFromBottom (10);
    octaveRow = d.removeFromBottom (44);
    octaveUp.setBounds (octaveRow.withLeft (octaveRow.getRight() - 44));
    octaveDown.setBounds (octaveRow.withLeft (octaveRow.getRight() - 44 - 50 - 44).withWidth (44));
    d.removeFromBottom (4);
    hideButton.setBounds (d.removeFromBottom (30));
}

void LibraryComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= (int) visible.size()) return;
    auto& e = all[(size_t) visible[(size_t) row]];
    auto r = juce::Rectangle<int> (0, 0, width, height);
    if (selected)
    {
        g.setColour (GK::raised);
        g.fillRect (r);
        g.setColour (GK::accent);
        g.fillRect (r.withWidth (3));
    }
    g.setColour (GK::well);
    g.fillRect (r.withTop (height - 1));
    r = r.reduced (14, 0);
    auto sizeCol = r.removeFromRight (90);
    auto formatCol = r.removeFromRight (80);
    auto catCol = r.removeFromRight (110);

    g.setColour (GK::text);
    g.setFont (GK::font (16.0f, selected));
    g.drawText (e.ref.name, r.withTrimmedRight (10).withY (8).withHeight (22), juce::Justification::centredLeft, true);
    g.setColour (juce::Colour (0xff8a8a8a));
    g.setFont (GK::mono (11.0f));
    g.drawText (e.source, r.withTrimmedRight (10).withY (31).withHeight (16), juce::Justification::centredLeft, true);

    g.setColour (juce::Colour (0xffbdbdbd));
    g.setFont (GK::font (14.0f));
    g.drawText (e.category, catCol, juce::Justification::centredLeft);
    if (const int oct = octaveFor ? octaveFor (e.ref) : 0; oct != 0)
    {
        g.setColour (GK::warn);
        g.setFont (GK::mono (11.0f, true));
        g.drawText ((oct > 0 ? "OCT +" : "OCT ") + juce::String (oct), catCol.withX (catCol.getX() - 64).withWidth (60),
                    juce::Justification::centredRight);
    }

    const auto f = formatOf (e);
    auto badge = formatCol.withSizeKeepingCentre (GK::font (12.0f, true).getStringWidth (f) + 16, 24).withX (formatCol.getX());
    g.setColour (GK::well);
    g.fillRoundedRectangle (badge.toFloat(), 4.0f);
    g.setColour (formatColour (f));
    g.setFont (GK::font (12.0f, true));
    g.drawText (f, badge, juce::Justification::centred);

    g.setColour (GK::muted);
    g.setFont (GK::mono (12.0f));
    g.drawText (sizeText (e.bytes), sizeCol, juce::Justification::centredRight);
}

void LibraryComponent::paint (juce::Graphics& g)
{
    g.fillAll (GK::ground);
    g.setColour (GK::bar);
    g.fillRect (header);
    g.setColour (GK::line);
    g.fillRect (header.withTop (header.getBottom() - 1));
    {
        auto t = header.withLeft (back.getRight() + 16).withRight (searchBox.getX() - 12);
        t = t.withSizeKeepingCentre (t.getWidth(), 46);
        GK::label (g, library.isScanning() ? juce::String::fromUTF8 ("BIBLIOTECA DE SONIDOS · BUSCANDO…") : juce::String ("BIBLIOTECA DE SONIDOS"),
                   t.removeFromTop (16));
        g.setFont (GK::font (22.0f, true));
        const juce::String lead = "Elige el sonido para ";
        g.setColour (GK::text);
        g.drawText (lead, t, juce::Justification::centredLeft);
        g.setColour (targetColour (strip));
        g.drawText (targetName (strip), t.withTrimmedLeft (GK::font (22.0f, true).getStringWidth (lead)), juce::Justification::centredLeft, true);
    }
    // Search box and icon
    {
        auto s = searchBox.toFloat();
        g.setColour (GK::ground);
        g.fillRoundedRectangle (s, 6.0f);
        g.setColour (search.hasKeyboardFocus (false) ? GK::accent : GK::line);
        g.drawRoundedRectangle (s.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (GK::muted);
        g.drawEllipse (s.getX() + 13.0f, s.getCentreY() - 7.0f, 11.0f, 11.0f, 2.0f);
        g.drawLine (s.getX() + 22.0f, s.getCentreY() + 3.0f, s.getX() + 27.0f, s.getCentreY() + 8.0f, 2.0f);
    }

    GK::panelBox (g, categoriesPanel);
    GK::label (g, juce::String::fromUTF8 ("CATEGORÍAS"), categoriesPanel.withHeight (36).withTrimmedLeft (14).withTrimmedTop (6));
    GK::panelBox (g, formatsPanel);
    GK::label (g, "FORMATO", formatsPanel.withHeight (36).withTrimmedLeft (14).withTrimmedTop (6));
    GK::panelBox (g, foldersPanel);
    GK::label (g, "CARPETAS", foldersPanel.withHeight (36).withTrimmedLeft (14).withTrimmedTop (6));
    {
        auto f = foldersPanel.reduced (14, 0).withTrimmedTop (36);
        if (platform::isAndroid)
        {
            g.setColour (GK::muted);
            g.setFont (GK::font (13.0f));
            const auto hint = platform::hasAllFilesAccess()
                ? juce::String::fromUTF8 ("Copia tus SF2, SFZ o carpetas de WAV a la carpeta G-KEYS del almacenamiento interno del tablet y pulsa Actualizar.")
                : juce::String::fromUTF8 ("Pulsa \"Permitir archivos\" y activa el acceso a todos los archivos para G-KEYS. Luego copia tus sonidos a la carpeta G-KEYS del tablet.");
            g.drawFittedText (hint, f.removeFromTop (96), juce::Justification::topLeft, 6);
            f.removeFromTop (8);
        }
        else if (folders.isEmpty())
        {
            g.setColour (GK::muted);
            g.setFont (GK::font (13.0f));
            g.drawFittedText (juce::String::fromUTF8 ("Agrega la carpeta donde guardas tus SF2, SFZ o WAV. Clic derecho para quitar una."),
                              f.removeFromTop (60), juce::Justification::topLeft, 4);
        }
        for (auto& path : folders)
        {
            auto row = f.removeFromTop (46);
            if (row.getHeight() < 46) break;
            juce::File folder (path);
            g.setColour (GK::text);
            g.setFont (GK::font (14.0f));
            g.drawText (folder.getFileName(), row.removeFromTop (22).withTrimmedTop (4), juce::Justification::centredLeft, true);
            g.setColour (juce::Colour (0xff8a8a8a));
            g.setFont (GK::mono (11.0f));
            g.drawText (folder.getParentDirectory().getFullPathName(), row.removeFromTop (18), juce::Justification::centredLeft, true);
        }
    }

    GK::panelBox (g, listPanel);
    {
        auto h = listHeader.reduced (14, 0);
        g.setColour (GK::line);
        g.fillRect (listHeader.withTop (listHeader.getBottom() - 1).reduced (1, 0));
        GK::label (g, juce::String::fromUTF8 ("TAMAÑO"), h.removeFromRight (90), juce::Justification::centredRight);
        GK::label (g, "FORMATO", h.removeFromRight (80));
        GK::label (g, juce::String::fromUTF8 ("CATEGORÍA"), h.removeFromRight (110));
        GK::label (g, "NOMBRE", h);
    }
    if (visible.empty())
    {
        g.setColour (GK::muted);
        g.setFont (GK::font (16.0f));
        g.drawFittedText (all.empty() && (folders.isEmpty() || platform::isAndroid)
                              ? (platform::isAndroid ? juce::String::fromUTF8 ("Copia tus sonidos a la carpeta G-KEYS del tablet y pulsa Actualizar.")
                                                     : juce::String::fromUTF8 ("Agrega una carpeta para ver aquí tus sonidos."))
                              : juce::String::fromUTF8 ("No hay sonidos con este filtro."),
                          listPanel.withTrimmedTop (36).reduced (30), juce::Justification::centred, 3);
    }

    GK::panelBox (g, detailPanel);
    auto d = detailPanel.reduced (16);
    GK::label (g, "SONIDO SELECCIONADO", d.removeFromTop (16));
    d.removeFromTop (12);
    auto* e = selectedEntry();
    if (e == nullptr) return;
    g.setColour (GK::text);
    g.setFont (GK::font (26.0f, true));
    g.drawFittedText (e->ref.name, d.removeFromTop (62), juce::Justification::topLeft, 2, 1.0f);
    d.removeFromTop (8);
    {
        auto badges = d.removeFromTop (24);
        const auto f = formatOf (*e);
        auto b1 = badges.removeFromLeft (GK::font (12.0f, true).getStringWidth (f) + 16);
        g.setColour (GK::well);
        g.fillRoundedRectangle (b1.toFloat(), 4.0f);
        g.setColour (formatColour (f));
        g.setFont (GK::font (12.0f, true));
        g.drawText (f, b1, juce::Justification::centred);
        badges.removeFromLeft (6);
        auto b2 = badges.removeFromLeft (GK::font (12.0f, true).getStringWidth (e->category) + 16);
        g.setColour (GK::well);
        g.fillRoundedRectangle (b2.toFloat(), 4.0f);
        g.setColour (juce::Colour (0xffbdbdbd));
        g.drawText (e->category, b2, juce::Justification::centred);
    }
    d.removeFromTop (14);
    auto stat = [&] (juce::Rectangle<int> box, const juce::String& label, const juce::String& value)
    {
        g.setColour (GK::well);
        g.fillRoundedRectangle (box.toFloat(), 6.0f);
        auto inner = box.reduced (10, 8);
        GK::label (g, label, inner.removeFromTop (14));
        g.setColour (GK::text);
        g.setFont (GK::mono (15.0f));
        g.drawText (value, inner, juce::Justification::centredLeft);
    };
    auto statsRow1 = d.removeFromTop (52);
    d.removeFromTop (10);
    auto statsRow2 = d.removeFromTop (52);
    const int half = (statsRow1.getWidth() - 10) / 2;
    stat (statsRow1.removeFromLeft (half), "RANGO", e->hasInfo ? gk::midiName (e->info.lowKey) + " - " + gk::midiName (e->info.highKey) : juce::String ("-"));
    stat (statsRow1.withTrimmedLeft (10), "CAPAS VEL.", e->hasInfo ? juce::String (e->info.velocityLayers) : juce::String ("-"));
    stat (statsRow2.removeFromLeft (half), "MUESTRAS", e->hasInfo ? juce::String (e->info.zones) : juce::String ("-"));
    stat (statsRow2.withTrimmedLeft (10), "ARCHIVOS", sizeText (e->bytes));
    d.removeFromTop (14);
    if (e->hasInfo)
    {
        auto zone = d.removeFromTop (34);
        g.setColour (GK::well);
        g.fillRoundedRectangle (zone.toFloat(), 4.0f);
        const float x0 = (float) zone.getX() + zone.getWidth() * (float) (e->info.lowKey - 21) / 87.0f;
        const float x1 = (float) zone.getX() + zone.getWidth() * (float) (e->info.highKey - 21 + 1) / 87.0f;
        g.setColour (targetColour (strip).withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (juce::jmax ((float) zone.getX(), x0), (float) zone.getY(),
                                            juce::jmin ((float) zone.getRight(), x1) - juce::jmax ((float) zone.getX(), x0), (float) zone.getHeight()));
        g.setColour (GK::text);
        g.setFont (GK::mono (10.0f));
        g.drawText ("A0", zone.reduced (6, 3), juce::Justification::bottomLeft);
        g.drawText ("C8", zone.reduced (6, 3), juce::Justification::bottomRight);
        d.removeFromTop (14);
    }
    g.setColour (GK::muted);
    g.setFont (GK::font (13.0f));
    g.drawFittedText (e->note, d.removeFromTop (60), juce::Justification::topLeft, 4);
    {
        const int oct = octaveFor ? octaveFor (e->ref) : 0;
        GK::label (g, "OCTAVA DEL SONIDO", octaveRow.withRight (octaveDown.getX() - 6));
        g.setColour (oct == 0 ? GK::text : GK::warn);
        g.setFont (GK::mono (18.0f, true));
        g.drawText (oct > 0 ? "+" + juce::String (oct) : juce::String (oct),
                    octaveRow.withLeft (octaveDown.getRight()).withRight (octaveUp.getX()), juce::Justification::centred);
    }
    GK::label (g, strip >= 8 ? juce::String ("O CARGAR EN UN CANAL") : juce::String ("CARGAR EN EL CANAL"), stripButtons[0]->getBounds().withY (stripButtons[0]->getY() - 26).withHeight (16).withWidth (200));
}
