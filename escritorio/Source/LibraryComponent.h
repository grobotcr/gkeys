#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Library.h"
#include "Widgets.h"

/// Full-window sound browser: categories, formats, folders, list and details.
class LibraryComponent : public juce::Component, private juce::ListBoxModel
{
public:
    explicit LibraryComponent (Library&);
    void open (int strip, const gk::SoundRef& current);
    void refreshEntries();
    void setFolders (const juce::StringArray&);

    std::function<void (int strip, const gk::SoundRef&)> onLoad;
    std::function<void (const gk::SoundRef&)> onAudition;
    std::function<void()> onClose;
    std::function<void (const juce::StringArray&)> onFoldersChanged;
    std::function<void (const juce::StringArray&)> onFilesAdded;   // individual sound files
    std::function<void()> onRescan;
    std::function<int (const gk::SoundRef&)> octaveFor;               // per-sound octave correction
    std::function<void (const gk::SoundRef&, int delta)> onShiftOctave; // delta 0 = back to original
    std::function<void (const gk::SoundRef&)> onHide;                 // remove from the library
    std::function<juce::String (const gk::SoundRef&)> categoryFor;    // chosen by hand, or empty
    std::function<void (const gk::SoundRef&, const juce::String&)> onSetCategory; // "" = automatic

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    int getNumRows() override { return (int) visible.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int row) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void showSoundMenu (const LibraryEntry&);

    void applyFilter();
    void styleChips();
    void chooseFolder (bool fileMode);
    const LibraryEntry* selectedEntry() const;

    Library& library;
    std::vector<LibraryEntry> all;
    std::map<juce::String, juce::String> detected; // sound key → category G-KEYS guessed
    std::vector<int> visible;
    juce::StringArray folders;
    int strip = 0;
    juce::String category = "Todos", format = "Todos";
    gk::SoundRef selectedRef;

    FlatButton back { juce::String::fromUTF8 ("Escenario") }, addFolder { "+ Agregar carpeta" },
               importFile { juce::String::fromUTF8 ("Agregar archivos…") }, listen { "Escuchar" }, load,
               octaveDown { "-" }, octaveUp { "+" }, hideButton { juce::String::fromUTF8 ("Categoría, quitar y más…") };
    juce::TextEditor search;
    juce::OwnedArray<FlatButton> categoryButtons, formatButtons, stripButtons;
    juce::ListBox list { "sonidos", this };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> octaveRow, searchBox, header, categoriesPanel, formatsPanel, foldersPanel, listPanel, detailPanel, listHeader;
};
