#include <juce_gui_extra/juce_gui_extra.h>
#include "MainComponent.h"

class GKeysApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "G-KEYS"; }
    const juce::String getApplicationVersion() override { return "0.24.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
       #if JUCE_ANDROID
        juce::RuntimePermissions::request (juce::RuntimePermissions::readExternalStorage, [] (bool) {});
        // Fit the 1180 x 760 stage layout on smaller tablets.
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = display->totalArea;
            const float scale = juce::jmin (1.0f, (float) area.getWidth() / 1180.0f, (float) area.getHeight() / 740.0f);
            if (scale < 0.99f) juce::Desktop::getInstance().setGlobalScaleFactor (scale);
        }
       #endif
        window = std::make_unique<MainWindow>();
    }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow() : DocumentWindow ("G-KEYS", GK::ground, DocumentWindow::allButtons)
        {
            setContentOwned (new MainComponent(), true);
           #if JUCE_ANDROID
            setTitleBarHeight (0);
            setFullScreen (true);
           #else
            setUsingNativeTitleBar (true);
            setResizable (true, false);
            // The content already chose the interface size (Tamaño de la interfaz);
            // the window fits inside the screen at that size.
            if (auto* content = dynamic_cast<MainComponent*> (getContentComponent()))
                content->applyInterfaceScale (true);
            else
                centreWithSize (getWidth(), getHeight());
           #endif
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (GKeysApplication)
