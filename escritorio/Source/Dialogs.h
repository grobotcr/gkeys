#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Model.h"
#include "Widgets.h"

/// Opens a non-modal dialog window that owns its content.
void openDialog (const juce::String& title, juce::Component* content, juce::Component* parent);

/// Edits the current song: name, key and each layer's sound, zone and transposition.
class SongEditor : public juce::Component, private juce::Timer
{
public:
    SongEditor (const gk::Song&, std::function<void (const gk::Song&, bool reload)> onChange,
                std::function<void (int layer)> onChooseSound, std::function<gk::SoundRef (int layer)> currentSound);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct LayerRow
    {
        juce::Label name;
        FlatButton sound;
        juce::Slider low, high, transpose;
    };
    void push (bool reload);
    void timerCallback() override;
    std::function<void (int)> chooseSound;
    std::function<gk::SoundRef (int)> soundFor;
    gk::Song song;
    std::function<void (const gk::Song&, bool)> changed;
    juce::Label titleLabel { {}, "Nombre" }, keyLabel { {}, "Tonalidad" };
    juce::TextEditor title;
    juce::ComboBox key;
    juce::Label header;
    juce::Viewport viewport;
    juce::Component rowsHolder;
    std::array<LayerRow, 8> rows;
};

/// MIDI panel: monitor, keyboard channel, percussion pads, free assignments and ignored controls.
class MidiLearnPanel : public juce::Component, private juce::Timer
{
public:
    struct Host
    {
        std::function<const gk::Session&()> session;
        std::function<juce::String()> learning;      // action being learned, or ""
        std::function<bool()> detectingDrums;
        std::function<juce::String()> lastEvent;
        std::function<int()> midiInputs;
        std::function<void (const juce::String&)> begin; // "" cancels
        std::function<void (const juce::String& action)> clear;
        std::function<void (int index)> removeBinding;  // index in session.bindings
        std::function<void (int)> setKeyboardChannel;
        std::function<void (int)> setDrumChannel;
        std::function<void()> detectDrumChannel;
        std::function<void (double)> setDrumVolume;
        std::function<void()> chooseDrumSound;
    };
    explicit MidiLearnPanel (Host);
    ~MidiLearnPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Line { juce::Rectangle<int> area; juce::String text; int style; }; // 0 header, 1 body, 2 accent, 3 hint
    struct Content : juce::Component
    {
        std::vector<Line> lines;
        void paint (juce::Graphics&) override;
    };
    void timerCallback() override { refresh(); }
    void refresh();
    void layout();

    Host host;
    juce::Viewport viewport;
    Content content;
    juce::ComboBox keyboardChannel, drumChannel;
    juce::Slider drumVolume;
    FlatButton drumSound, detect, ignoreButton;
    juce::StringArray actions;
    juce::OwnedArray<FlatButton> assign, clearButtons, ignoredRemove;
    std::vector<int> ignoredIndex;
};
