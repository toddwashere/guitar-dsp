#include "FeedbackSafety.h"

#include "AudioRouteMonitor.h"
#include "PluginProcessor.h"
#include "ai/AppPreferences.h"
#include "util/PluginLogger.h"

namespace guitar_dsp::app {

namespace {
const char* name(audio::OutputKind k) {
    using K = audio::OutputKind;
    switch (k) {
        case K::BuiltInSpeaker: return "built-in speaker";
        case K::RoomExternal:   return "room speaker (display/HDMI/AirPlay)";
        case K::Headphones:     return "headphones";
        case K::Bluetooth:      return "Bluetooth";
        case K::Interface:      return "interface";
        case K::Unknown:        break;
    }
    return "unknown";
}
const char* name(audio::InputKind k) {
    return k == audio::InputKind::BuiltInMic ? "built-in mic" : k == audio::InputKind::Other ? "other input" : "no input";
}
const char* name(audio::Banner b) {
    using B = audio::Banner;
    switch (b) {
        case B::Feedback:      return "feedback";
        case B::SpeakerAnyway: return "speaker anyway";
        case B::Unplugged:     return "unplugged";
        case B::Bluetooth:     return "bluetooth";
        case B::None:          break;
    }
    return "none";
}
}  // namespace

FeedbackSafety::FeedbackSafety(ProcessorLookup currentProcessor, juce::AudioDeviceManager& devices)
    : currentProcessor_(std::move(currentProcessor)), devices_(devices) {
    // Route changes refresh at once; the timer is the backstop for changes
    // with no notification (a data-source switch on older Macs).
    listener_ = std::make_unique<RouteChangeListener>([this] { refreshNow(); });
    refreshNow();
    startTimer(250);
}

FeedbackSafety::~FeedbackSafety() {
    stopTimer();
    listener_ = nullptr;
    if (auto* p = currentProcessor_ ? currentProcessor_() : nullptr; p != nullptr && p == attached_)
        p->setFeedbackSafety(nullptr);
}

PluginProcessor* FeedbackSafety::attach_() {
    auto* p = currentProcessor_ ? currentProcessor_() : nullptr;
    if (p != attached_) {
        // New processor (first run or after "Reset to default state"): it
        // starts safety-muted, so re-apply the decision and re-read its prefs.
        attached_ = p;
        applied_ = false;
        if (p != nullptr) {
            p->setFeedbackSafety(this);
            auto& prefs = p->appPreferences();
            rule_.setAutoMuteEnabled(prefs.feedbackAutoMute());
            std::set<std::string> seen;
            for (const auto& id : prefs.bluetoothNoteSeen()) seen.insert(id.toStdString());
            rule_.setDismissedBluetooth(std::move(seen));
        }
    }
    return p;
}

void FeedbackSafety::refreshNow() {
    if (attach_() == nullptr) return;
    const auto setup = devices_.getAudioDeviceSetup();
    const auto* device = devices_.getCurrentAudioDevice();
    const bool inputOpen = device != nullptr && device->getActiveInputChannels().countNumberOfSetBits() > 0;
    route_ = readAudioRoute(setup.outputDeviceName, setup.inputDeviceName, inputOpen);
    if (auto* dev = devices_.getCurrentAudioDevice()) {   // pluck-to-sound delay for the main screen (G26)
        const double sr = dev->getCurrentSampleRate();
        // macOS: CoreAudio's latencies already include one buffer each way.
        // iOS: AVAudioSession's leave the I/O buffers out, so add them.
#if JUCE_IOS
        const int buffers = 2 * dev->getCurrentBufferSizeSamples();
#else
        const int buffers = 0;
#endif
        if (sr > 0.0)
            if (auto* p = attach_())
                p->setDeviceLatencyMs(static_cast<float>(1000.0 * (dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples()
                                                                   + buffers) / sr));
    }
    // Developer check: GUITAR_SPEAK_FAKE_ROUTE=speaker|bluetooth|headphones shows
    // a banner without changing the Mac's audio settings. "unplugged" starts on
    // headphones and switches to the speaker after 3 s.
    static const auto fake = juce::SystemStats::getEnvironmentVariable("GUITAR_SPEAK_FAKE_ROUTE", {});
    if (fake.isNotEmpty()) {
        using audio::OutputKind;
        static const auto start = juce::Time::getMillisecondCounter();
        const bool unplugLater = fake == "unplugged" && juce::Time::getMillisecondCounter() - start < 3000;
        route_.input = audio::InputKind::BuiltInMic;
        route_.output = fake == "bluetooth" ? OutputKind::Bluetooth
                      : (fake == "headphones" || unplugLater) ? OutputKind::Headphones : OutputKind::BuiltInSpeaker;
        route_.outputId = "fake-" + std::string(fake.toRawUTF8()) + (unplugLater ? "-hp" : "");
    }
    apply_(rule_.onRoute(route_));
}

void FeedbackSafety::overrideSpeaker() { apply_(rule_.overrideSpeaker()); }

void FeedbackSafety::endOverride() { apply_(rule_.endOverride()); }

void FeedbackSafety::dismissBanner() {
    const bool bluetooth = rule_.current().banner == audio::Banner::Bluetooth;
    apply_(rule_.dismissBanner());
    if (auto* p = attach_(); bluetooth && p != nullptr) {
        juce::StringArray ids;
        for (const auto& id : rule_.dismissedBluetooth()) ids.add(juce::String(id));
        p->appPreferences().setBluetoothNoteSeen(ids);
    }
}

void FeedbackSafety::setAutoMuteEnabled(bool enabled) {
    if (auto* p = attach_()) p->appPreferences().setFeedbackAutoMute(enabled);
    rule_.setAutoMuteEnabled(enabled);
    apply_(rule_.current());
}

// Only a change in the decision touches the mute, so a dev demo that clears
// the safety mute on purpose keeps it cleared until the route changes.
void FeedbackSafety::apply_(audio::SafetyDecision d) {
    auto* p = attach_();
    if (p == nullptr || (applied_ && d == appliedDecision_)) return;
    applied_ = true;
    appliedDecision_ = d;
    p->setSafetyMuted(d.mute);
    log::info(juce::String("Feedback safety: ") + name(route_.output) + " + " + name(route_.input)
              + (d.mute ? " -> muted" : " -> live") + ", banner " + name(d.banner));
}

}  // namespace guitar_dsp::app
