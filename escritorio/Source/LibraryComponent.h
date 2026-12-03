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
    std::function<void()> onRescan;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    int getNumRows() override { return (int) visible.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int row) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    void applyFilter();
    void styleChips();
    void chooseFolder (bool fileMode);
    const LibraryEntry* selectedEntry() const;

    Library& library;
    std::vector<LibraryEntry> all;
    std::vector<int> visible;
    juce::StringArray folders;
    int strip = 0;
    juce::String category = "Todos", format = "Todos";
    gk::SoundRef selectedRef;

    FlatButton back { juce::String::fromUTF8 ("Escenario") }, addFolder { "+ Agregar carpeta" },
               importFile { juce::String::fromUTF8 ("Importar archivo…") }, listen { "Escuchar" }, load;
    juce::TextEditor search;
    juce::OwnedArray<FlatButton> categoryButtons, formatButtons, stripButtons;
    juce::ListBox list { "sonidos", this };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> searchBox, header, categoriesPanel, formatsPanel, foldersPanel, listPanel, detailPanel, listHeader;
};
