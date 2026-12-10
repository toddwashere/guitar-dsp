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

FeedbackSafety::FeedbackSafety(PluginProcessor& processor, juce::AudioDeviceManager& devices, ai::AppPreferences& prefs)
    : processor_(processor), devices_(devices), prefs_(prefs) {
    rule_.setAutoMuteEnabled(prefs_.feedbackAutoMute());
    std::set<std::string> seen;
    for (const auto& id : prefs_.bluetoothNoteSeen()) seen.insert(id.toStdString());
    rule_.setDismissedBluetooth(std::move(seen));
    processor_.setFeedbackSafety(this);
    refreshNow();
    startTimer(250);
}

FeedbackSafety::~FeedbackSafety() {
    stopTimer();
    processor_.setFeedbackSafety(nullptr);
}

void FeedbackSafety::refreshNow() {
    const auto setup = devices_.getAudioDeviceSetup();
    const auto* device = devices_.getCurrentAudioDevice();
    const bool inputOpen = device != nullptr && device->getActiveInputChannels().countNumberOfSetBits() > 0;
    route_ = readAudioRoute(setup.outputDeviceName, setup.inputDeviceName, inputOpen);
    apply_(rule_.onRoute(route_));
}

void FeedbackSafety::overrideSpeaker() { apply_(rule_.overrideSpeaker()); }

void FeedbackSafety::endOverride() { apply_(rule_.endOverride()); }

void FeedbackSafety::dismissBanner() {
    const bool bluetooth = rule_.current().banner == audio::Banner::Bluetooth;
    apply_(rule_.dismissBanner());
    if (bluetooth) {
        juce::StringArray ids;
        for (const auto& id : rule_.dismissedBluetooth()) ids.add(juce::String(id));
        prefs_.setBluetoothNoteSeen(ids);
    }
}

void FeedbackSafety::setAutoMuteEnabled(bool enabled) {
    prefs_.setFeedbackAutoMute(enabled);
    rule_.setAutoMuteEnabled(enabled);
    apply_(rule_.current());
}

// Only a change in the decision touches the mute, so a dev demo that clears
// the safety mute on purpose keeps it cleared until the route changes.
void FeedbackSafety::apply_(audio::SafetyDecision d) {
    if (applied_ && d == appliedDecision_) return;
    applied_ = true;
    appliedDecision_ = d;
    processor_.setSafetyMuted(d.mute);
    log::info(juce::String("Feedback safety: ") + name(route_.output) + " + " + name(route_.input)
              + (d.mute ? " -> muted" : " -> live") + ", banner " + name(d.banner));
}

}  // namespace guitar_dsp::app
