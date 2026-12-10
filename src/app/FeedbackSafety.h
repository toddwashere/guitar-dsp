#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include <functional>
#include <memory>

#include "audio/RouteSafety.h"

namespace guitar_dsp {
class PluginProcessor;
namespace ai { class AppPreferences; }
}

namespace guitar_dsp::app {

// Feedback safety for the standalone app (plan G25a). Reads the audio route a
// few times a second, runs the RouteSafety rule, applies its mute to the
// processor's safety mute and keeps the banner state for the UI. Created by
// the standalone shell only; a plugin host never has one (D46).
// Message thread only. The processor is looked up on every check, because
// the Mac standalone's "Reset to default state" replaces it.
class FeedbackSafety : private juce::Timer {
public:
    using ProcessorLookup = std::function<PluginProcessor*()>;
    FeedbackSafety(ProcessorLookup currentProcessor, juce::AudioDeviceManager& devices);
    ~FeedbackSafety() override;

    audio::SafetyDecision decision() const noexcept { return rule_.current(); }
    // The route as last read, for the banner's wording (Mac vs phone, etc.).
    const audio::Route& route() const noexcept { return route_; }

    void overrideSpeaker();     // "Play through speaker anyway" / muted volume button
    void endOverride();         // the speaker strip's "Mute"
    void dismissBanner();
    void setAutoMuteEnabled(bool enabled);   // Settings > Developer
    bool autoMuteEnabled() const noexcept { return rule_.autoMuteEnabled(); }

    void refreshNow();          // read the route now (also called by the timer)

private:
    void timerCallback() override { refreshNow(); }
    void apply_(audio::SafetyDecision d);
    PluginProcessor* attach_();   // binds to the current processor; null if none

    ProcessorLookup currentProcessor_;
    PluginProcessor* attached_ = nullptr;
    juce::AudioDeviceManager& devices_;
    std::unique_ptr<class RouteChangeListener> listener_;
    audio::RouteSafety rule_;
    audio::Route route_;
    bool applied_ = false;
    audio::SafetyDecision appliedDecision_;
};

}  // namespace guitar_dsp::app
