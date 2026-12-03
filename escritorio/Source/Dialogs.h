#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Model.h"
#include "Widgets.h"

/// Opens a non-modal dialog window that owns its content.
void openDialog (const juce::String& title, juce::Component* content, juce::Component* parent);

/// Edits the current song: name, key and each layer's sound, zone and transposition.
class SongEditor : public juce::Component
{
public:
    SongEditor (const gk::Song&, std::function<void (const gk::Song&, bool reload)> onChange);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct LayerRow
    {
        juce::Label name;
        juce::ComboBox sound;
        juce::Slider low, high, transpose;
    };
    void push (bool reload);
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

/// MIDI Learn: assign controller numbers to faders and buttons.
class MidiLearnPanel : public juce::Component, private juce::Timer
{
public:
    struct Host
    {
        std::function<int (const juce::String&)> assignment; // -1 when none
        std::function<juce::String()> learning;
        std::function<void (const juce::String&)> begin, clear;
        std::function<int()> midiInputs;
    };
    explicit MidiLearnPanel (Host);
    ~MidiLearnPanel() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { refresh(); }
    void refresh();
    Host host;
    juce::OwnedArray<FlatButton> assign, remove;
};
