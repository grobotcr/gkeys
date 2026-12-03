#pragma once
#include <juce_core/juce_core.h>

/// Android helpers. On other systems these do nothing.
namespace platform
{
constexpr bool isAndroid =
#if JUCE_ANDROID
    true;
#else
    false;
#endif

/// The tablet's "G-KEYS" folder in shared storage, where the user copies sounds.
juce::File androidSoundsFolder();
/// True when the app may read every file in shared storage (needed for SF2/SFZ files).
bool hasAllFilesAccess();
/// Opens Android's "All files access" settings page for G-KEYS.
void openAllFilesAccessSettings();
} // namespace platform
