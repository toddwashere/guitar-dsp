// Mac standalone app: JUCE's default StandaloneFilterApp, plus opening
// .gspeak kits that the user double-clicks in Finder (design doc D23.2).
// Built only when JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1 (Mac, see
// src/app/CMakeLists.txt). iPhone keeps JUCE's own app and picks kits up
// from Documents/Inbox instead (KitInbox).
#include <juce_core/system/juce_TargetPlatform.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP && JUCE_MAC

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "KitInbox.h"
#include "PluginProcessor.h"
#include "TalkDemo.h"
#include "KitDemo.h"

namespace guitar_dsp::app {

class GuitarSpeakStandaloneApp final : public juce::JUCEApplication {
public:
    GuitarSpeakStandaloneApp() {
        juce::PropertiesFile::Options options;
        options.applicationName     = juce::CharPointer_UTF8(JucePlugin_Name);
        options.filenameSuffix      = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.folderName          = "";
        appProperties_.setStorageParameters(options);
    }

    const juce::String getApplicationName() override    { return juce::CharPointer_UTF8(JucePlugin_Name); }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    // Finder "open document" events arrive here (paths, quoted if they
    // contain spaces), both at launch and while running.
    void anotherInstanceStarted(const juce::String& commandLine) override {
        KitInbox::postFromCommandLine(commandLine);
        if (window_ != nullptr) window_->toFront(true);
    }

    void initialise(const juce::String& commandLine) override {
        window_.reset(createWindow());
        if (window_ != nullptr) window_->setVisible(true);
        else pluginHolder_ = createPluginHolder();
        KitInbox::postFromCommandLine(commandLine);
        startTalkDemoIfAsked_();
    }

    void shutdown() override {
        talkDemo_ = nullptr;
        kitDemo_ = nullptr;
        aiDemo_ = nullptr;
        pluginHolder_ = nullptr;
        window_ = nullptr;
        appProperties_.saveIfNeeded();
    }

    void systemRequestedQuit() override {
        if (pluginHolder_ != nullptr) pluginHolder_->savePluginState();
        if (window_ != nullptr) window_->pluginHolder->savePluginState();
        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents()) {
            juce::Timer::callAfterDelay(100, [] {
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit();
            });
        } else {
            quit();
        }
    }

private:
    // Developer check (TalkDemo.h): GUITAR_SPEAK_TALK_DEMO=<folder>.
    void startTalkDemoIfAsked_() {
        // Speak Kits v2 check (KitDemo.h): GUITAR_SPEAK_KIT_DEMO=<folder>.
        const auto kitDir = juce::SystemStats::getEnvironmentVariable("GUITAR_SPEAK_KIT_DEMO", {});
        if (kitDir.isNotEmpty() && window_ != nullptr && window_->getContentComponent() != nullptr)
            if (auto* proc = dynamic_cast<PluginProcessor*>(window_->pluginHolder->processor.get()))
                juce::Timer::callAfterDelay(2500, [this, proc, kitDir] {
                    kitDemo_ = std::make_unique<KitDemo>(*proc, *window_->getContentComponent(), juce::File(kitDir),
                        [] { juce::Timer::callAfterDelay(500, [] {
                                 if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); }); });
                });
        // Ask the AI check (KitDemo.h): GUITAR_SPEAK_AI_DEMO=<folder>.
        const auto aiDir = juce::SystemStats::getEnvironmentVariable("GUITAR_SPEAK_AI_DEMO", {});
        if (aiDir.isNotEmpty() && window_ != nullptr && window_->getContentComponent() != nullptr)
            if (auto* proc = dynamic_cast<PluginProcessor*>(window_->pluginHolder->processor.get()))
                juce::Timer::callAfterDelay(2500, [this, proc, aiDir] {
                    aiDemo_ = std::make_unique<AiDemo>(*proc, *window_->getContentComponent(), juce::File(aiDir),
                        [] { juce::Timer::callAfterDelay(500, [] {
                                 if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); }); });
                });
        const auto dir = juce::SystemStats::getEnvironmentVariable("GUITAR_SPEAK_TALK_DEMO", {});
        if (dir.isEmpty() || window_ == nullptr || window_->getContentComponent() == nullptr) return;
        auto* proc = dynamic_cast<PluginProcessor*>(window_->pluginHolder->processor.get());
        if (proc == nullptr) return;
        // Give the audio device and scenes a moment to start.
        juce::Timer::callAfterDelay(2500, [this, proc, dir] {
            talkDemo_ = std::make_unique<TalkDemo>(*proc, *window_->getContentComponent(), juce::File(dir),
                [] { juce::Timer::callAfterDelay(500, [] {
                         if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); }); });
        });
    }

    juce::StandaloneFilterWindow* createWindow() {
        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty()) return nullptr;
        return new juce::StandaloneFilterWindow(
            getApplicationName(),
            juce::LookAndFeel::getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId),
            createPluginHolder());
    }

    std::unique_ptr<juce::StandalonePluginHolder> createPluginHolder() {
       #ifdef JucePlugin_PreferredChannelConfigurations
        constexpr juce::StandalonePluginHolder::PluginInOuts channels[] { JucePlugin_PreferredChannelConfigurations };
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig(channels, juce::numElementsInArray(channels));
       #else
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig;
       #endif
        return std::make_unique<juce::StandalonePluginHolder>(appProperties_.getUserSettings(), false, juce::String{},
                                                              nullptr, channelConfig, false);
    }

    juce::ApplicationProperties appProperties_;
    std::unique_ptr<juce::StandaloneFilterWindow> window_;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder_;
    std::unique_ptr<TalkDemo> talkDemo_;
    std::unique_ptr<KitDemo> kitDemo_;
    std::unique_ptr<AiDemo> aiDemo_;
};

} // namespace guitar_dsp::app

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new guitar_dsp::app::GuitarSpeakStandaloneApp(); }

#endif
