// JUCE's standalone shell, with Finder document handling on Mac and
// safe-area placement of the audio-input warning on iOS.
#include <juce_core/system/juce_TargetPlatform.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP && (JUCE_MAC || JUCE_IOS)

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/juce_audio_plugin_client.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "FeedbackSafety.h"
#include "KitInbox.h"
#include "MicPermission.h"
#include "PluginProcessor.h"
#include "TalkDemo.h"
#include "KitDemo.h"

namespace guitar_dsp::app {

#if JUCE_IOS
class SafeAreaStandaloneWindow final : public juce::StandaloneFilterWindow, private juce::Timer {
public:
    SafeAreaStandaloneWindow(const juce::String& name, juce::Colour background,
                             std::unique_ptr<juce::StandalonePluginHolder> holder)
        : StandaloneFilterWindow(name, background, std::move(holder)) {
        startTimerHz(5);
    }

    juce::BorderSize<int> getContentComponentBorder() const override {
        const auto frame = getScreenBounds();
        const auto& displays = juce::Desktop::getInstance().getDisplays();
        if (const auto* display = displays.getDisplayForRect(frame)) {
            const auto safe = display->safeAreaInsets.subtractedFrom(display->userBounds.getLargestIntegerWithin())
                .getIntersection(frame);
            if (!safe.isEmpty())
                return {safe.getY() - frame.getY(), safe.getX() - frame.getX(),
                        frame.getBottom() - safe.getBottom(), frame.getRight() - safe.getRight()};
        }
        return StandaloneFilterWindow::getContentComponentBorder();
    }

private:
    void timerCallback() override {
        const auto border = getContentComponentBorder();
        if (border == appliedBorder_) return;
        appliedBorder_ = border;
        resized();
    }

    juce::BorderSize<int> appliedBorder_;
};
#endif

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
        // Never let the microphone prompt hold up launch (macOS blocks the
        // first input open until it's answered): when we haven't asked yet,
        // show a small window, ask, and start audio once there's an answer.
        if (mic::status() == mic::Access::NotAsked && ! juce::Desktop::getInstance().getDisplays().displays.isEmpty()) {
            micWait_ = std::make_unique<MicWaitWindow>();
            std::weak_ptr<bool> alive = alive_;
            mic::request([this, alive, commandLine](bool granted) {
                if (alive.expired()) return;
                micWait_ = nullptr;
                startWithAudio_(commandLine);
                if (! granted) explainMicOff_();
            });
            return;
        }
        startWithAudio_(commandLine);
        if (mic::status() == mic::Access::Denied) explainMicOff_();
    }

    // Without the microphone the input is silent; say why instead of looking broken.
    static void explainMicOff_() {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "The microphone is off",
            "Guitar Speech can't hear your guitar. Turn it on in System Settings > Privacy & Security > Microphone, "
            "then reopen the app.");
    }

    void startWithAudio_(const juce::String& commandLine) {
        window_.reset(createWindow());
        if (window_ != nullptr) {
#if JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE
            juce::Desktop::getInstance().setKioskModeComponent(window_.get(), false);
#endif
            window_->setVisible(true);
        } else {
            pluginHolder_ = createPluginHolder();
        }
        startFeedbackSafety_();
        KitInbox::postFromCommandLine(commandLine);
        startTalkDemoIfAsked_();
    }

    void shutdown() override {
        alive_.reset();
        micWait_ = nullptr;
        feedbackSafety_ = nullptr;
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
    // Shown only while macOS asks for the microphone (first launch).
    class MicWaitWindow final : public juce::DocumentWindow {
    public:
        MicWaitWindow() : juce::DocumentWindow(juce::CharPointer_UTF8(JucePlugin_Name), juce::Colour(0xff11151b),
                                               juce::DocumentWindow::closeButton) {
            setUsingNativeTitleBar(true);
            setContentOwned(new Body(), false);
            centreWithSize(420, 150);
            setVisible(true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::quit(); }
    private:
        struct Body final : juce::Component {
            void paint(juce::Graphics& g) override {
                g.fillAll(juce::Colour(0xff11151b));
                g.setColour(juce::Colours::white); g.setFont(juce::FontOptions(17.0f, juce::Font::bold));
                g.drawText("Allow the microphone", getLocalBounds().reduced(24, 0).withTrimmedBottom(getHeight() / 2),
                           juce::Justification::bottomLeft);
                g.setColour(juce::Colour(0xffaab4c0)); g.setFont(juce::FontOptions(14.0f));
                g.drawFittedText("Guitar Speech hears your guitar through it.",
                                 getLocalBounds().reduced(24, 0).withTrimmedTop(getHeight() / 2 + 6),
                                 juce::Justification::topLeft, 2);
            }
        };
    };

    // Feedback safety (plan G25a): the route rule owns muting in the
    // standalone app. It replaces JUCE's stock "Audio input is muted to avoid
    // feedback loop", which silenced every setup, interfaces included.
    void startFeedbackSafety_() {
        auto* holder = window_ != nullptr ? window_->pluginHolder.get() : pluginHolder_.get();
        if (holder == nullptr) return;
        holder->getMuteInputValue().setValue(false);
        // Looked up each time: "Reset to default state" replaces the processor.
        feedbackSafety_ = std::make_unique<FeedbackSafety>(
            [holder] { return dynamic_cast<PluginProcessor*>(holder->processor.get()); }, holder->deviceManager);
#if JUCE_IOS
        // Keep the screen awake while playing (G26, Settings); the sound itself
        // keeps running when the phone locks (background audio, CMakeLists).
        if (auto* p = dynamic_cast<PluginProcessor*>(holder->processor.get()))
            juce::Desktop::getInstance().setScreenSaverEnabled(!p->appPreferences().keepScreenOn());
#endif
    }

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
#if JUCE_IOS
        using Window = SafeAreaStandaloneWindow;
#else
        using Window = juce::StandaloneFilterWindow;
#endif
        return new Window(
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
#if JUCE_IOS && !JUCE_DONT_AUTO_OPEN_MIDI_DEVICES_ON_MOBILE
        constexpr bool autoOpenMidi = true;
#else
        constexpr bool autoOpenMidi = false;
#endif
        // JUCE reads its saved input mute while opening the device; G25a's
        // route rule replaces it, so it's always off.
        appProperties_.getUserSettings()->setValue("shouldMuteInput", false);
        return std::make_unique<juce::StandalonePluginHolder>(appProperties_.getUserSettings(), false, juce::String{},
                                                              nullptr, channelConfig, autoOpenMidi);
    }

    juce::ApplicationProperties appProperties_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    std::unique_ptr<MicWaitWindow> micWait_;
    std::unique_ptr<juce::StandaloneFilterWindow> window_;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder_;
    std::unique_ptr<FeedbackSafety> feedbackSafety_;
    std::unique_ptr<TalkDemo> talkDemo_;
    std::unique_ptr<KitDemo> kitDemo_;
    std::unique_ptr<AiDemo> aiDemo_;
};

} // namespace guitar_dsp::app

JUCE_CREATE_APPLICATION_DEFINE(guitar_dsp::app::GuitarSpeakStandaloneApp)

#if JUCE_IOS
bool JUCE_CALLTYPE juce_isInterAppAudioConnected() {
    auto* holder = juce::StandalonePluginHolder::getInstance();
    return holder != nullptr && holder->isInterAppAudioConnected();
}

void JUCE_CALLTYPE juce_switchToHostApplication() {
    if (auto* holder = juce::StandalonePluginHolder::getInstance()) holder->switchToHostApplication();
}

juce::Image JUCE_CALLTYPE juce_getIAAHostIcon(int size) {
    if (auto* holder = juce::StandalonePluginHolder::getInstance()) return holder->getIAAHostIcon(size);
    return {};
}
#endif

#endif
