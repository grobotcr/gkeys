#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include "Model.h"
#include "Sources.h"

/// A sound found in the library: built-in, an SF2 preset, an SFZ file or a sample folder.
struct LibraryEntry
{
    gk::SoundRef ref;
    juce::String category; // Pianos, Keys, Pads, Synth, Cuerdas, Otros
    juce::String source;   // folder shown to the user
    juce::int64 bytes = 0;
    SoundInfo info;
    bool hasInfo = false;
    juce::String note;
};

/// Scans the user's folders on a background thread.
class Library : private juce::Thread
{
public:
    Library();
    ~Library() override;
    /// files: sounds added one by one (SF2, SFZ or a single audio file), outside those folders.
    void setFolders (const juce::StringArray& folders, const juce::StringArray& hidden = {},
                     const juce::StringArray& files = {});
    std::vector<LibraryEntry> entries() const;
    bool isScanning() const { return isThreadRunning(); }
    std::function<void()> onChanged; // message thread

    static juce::String guessCategory (const juce::String& text);

private:
    void run() override;
    juce::StringArray folders, hiddenKeys, singleFiles;
    std::vector<LibraryEntry> found;
    mutable juce::CriticalSection lock;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
