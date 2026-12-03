#define JUCE_CORE_INCLUDE_JNI_HELPERS 1
#include "AndroidSupport.h"

namespace platform
{
#if JUCE_ANDROID
juce::File androidSoundsFolder() { return juce::File ("/storage/emulated/0/G-KEYS"); }

bool hasAllFilesAccess()
{
    if (juce::getAndroidSDKVersion() < 30) return true; // older Android: the read permission is enough
    auto* env = juce::getEnv();
    jclass environment = env->FindClass ("android/os/Environment");
    if (environment == nullptr) { env->ExceptionClear(); return false; }
    jmethodID method = env->GetStaticMethodID (environment, "isExternalStorageManager", "()Z");
    bool allowed = method != nullptr && env->CallStaticBooleanMethod (environment, method);
    env->DeleteLocalRef (environment);
    return allowed;
}

void openAllFilesAccessSettings()
{
    auto* env = juce::getEnv();
    juce::LocalRef<jobject> uri (env->CallStaticObjectMethod (juce::AndroidUri, juce::AndroidUri.parse,
                                                             juce::javaString ("package:app.gkeys.android").get()));
    juce::LocalRef<jobject> intent (env->NewObject (juce::AndroidIntent, juce::AndroidIntent.constructWithUri,
                                                    juce::javaString ("android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION").get(),
                                                    uri.get()));
    env->CallObjectMethod (intent.get(), juce::AndroidIntent.setFlags, (jint) 0x10000000); // FLAG_ACTIVITY_NEW_TASK
    env->CallVoidMethod (juce::getAppContext().get(), juce::AndroidContext.startActivity, intent.get());
    if (env->ExceptionCheck()) env->ExceptionClear();
}
#else
juce::File androidSoundsFolder() { return {}; }
bool hasAllFilesAccess() { return true; }
void openAllFilesAccessSettings() {}
#endif
} // namespace platform
