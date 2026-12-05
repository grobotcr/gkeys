#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Widgets.h"
#include "Library.h"
#include "LibraryComponent.h"
#include <set>

/// The stage screen: top bar, setlist, tonic pad, eight channels, effects and keyboard.
class MainComponent : public juce::Component, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    /// Sizes the whole interface: a percentage, or 0 to fit the screen.
    void applyInterfaceScale (bool resizeWindow);

private:
    // Session operations (mirror the iPad app's PerformanceModel).
    gk::Song* current();
    int currentIndex() const;
    void select (int index);
    void step (int delta);
    void addSong();
    void update (const gk::Song&, bool reload);
    void save();
    void refresh();
    void togglePad (int key);
    void handleEvent (const gk::MidiEventInfo&);
    void pushRouting();
    void pushShifts();
    int soundOctave (const gk::SoundRef&) const;
    void transposeTo (int key);
    void showTransposeMenu();
    // Sound-effect pads (the pad panel's second mode).
    void setPadPanelMode (int mode);
    void tapFx (int pad);
    void showFxMenu (int pad);
    void chooseFxFile (int pad);
    void refreshFx();
    juce::OwnedArray<FxPadButton> fxButtons;
    FlatButton padsModeButton { "PADS" }, fxModeButton { "EFECTOS" };
    Fader fxLevelFader { false };
    std::unique_ptr<juce::FileChooser> fxChooser;
    int timerTicks = 0;
    void showTempoMenu();
    void setTempo (int bpm);
    void showEffectMenu (int layer, int slot, juce::Rectangle<int> screenArea);
    void showChannelOptions (int layer, juce::Rectangle<int> screenArea);
    // Moving the session to another computer.
    void exportSession();
    void importSession();
    void applyWholeSession();
    bool relinkSounds();                    // finds moved sounds by file name in the library
    std::unique_ptr<juce::FileChooser> sessionChooser;
    void editLayer (int layer, std::function<void (gk::Layer&)> change);
    std::vector<double> tapTimes;
    void setShowingNotes (bool);
    void showMenu();
    void openAudioSettings();
    void openMidiLearn();
    void openEditor();
    void openLibrary (int strip); // 8 = tonic pad
    void shiftOctave (int delta);
    void shiftTranspose (int delta);
    void timerCallback() override;

    Engine engine;
    gk::Session session;
    Library library;
    int padKey = -1;
    juce::String learning;
    bool detectingDrums = false;
    juce::String lastEvent { juce::String::fromUTF8 ("Esperando…") };
    std::set<int> heldButtons;
    bool showingNotes = false;

    FlatButton prev, next, mixTab { "Mezcla" }, notesTab { "Notas" }, panicButton { juce::String::fromUTF8 ("PÁNICO") },
               menuButton, addButton { "+ Agregar" }, midiStatus, audioStatus,
               octaveDown { "-" }, octaveUp { "+" }, transposeButton, tempoButton, padSoundButton;
    Fader master { false }, padLevel { false }, reverb { false }, brightness { false };
    juce::OwnedArray<FlatButton> padKeys;
    juce::OwnedArray<ChannelStrip> strips;
    SongList songList;
    juce::Viewport songViewport;
    KeyboardView keyboard;
    juce::TextEditor notes;
    LibraryComponent libraryView { library };

    juce::Rectangle<int> octaveBox, transposeBox, tempoBox, topBar, titleArea, keyBox, masterBox, setlistPanel, padPanel, mixerPanel,
                         effectsArea, keyboardPanel, notesPanel, padStatusArea;
};
