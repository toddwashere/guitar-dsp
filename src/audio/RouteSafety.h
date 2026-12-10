#pragma once

#include <set>
#include <string>

namespace guitar_dsp::audio {

// Feedback safety (plan G25a, decision D47 as widened 2026-12-10).
//
// A pure rule: the platform route monitors describe where sound goes and where
// it comes from; this decides whether the standalone app mutes its output and
// which banner it shows. No Apple, JUCE GUI or audio-thread code here.
//
// Mute when the built-in mic is listening and sound goes to a speaker in the
// room (built-in speaker or receiver, display/HDMI, AirPlay). Headphones,
// interfaces and Bluetooth play live; Bluetooth shows a one-time latency note.
// The player can override ("Play through speaker anyway") until the route
// changes. A mute the player sets themselves is separate and never touched.

enum class OutputKind {
    Unknown,
    BuiltInSpeaker,   // phone speaker or receiver, MacBook speakers
    RoomExternal,     // display / HDMI / DisplayPort, AirPlay, car audio
    Headphones,       // wired, USB-C or headphone-jack headphones
    Bluetooth,        // AirPods or a Bluetooth speaker: can't tell which
    Interface,        // USB / Thunderbolt audio interface, line out, aggregate
};

enum class InputKind {
    None,
    BuiltInMic,       // the phone's or Mac's own microphone
    Other,            // headset mic, interface input, USB mic, Bluetooth mic
};

struct Route {
    OutputKind output = OutputKind::Unknown;
    InputKind input = InputKind::None;
    std::string outputId;   // stable device id or name; tells routes and Bluetooth devices apart
};

enum class Banner {
    None,
    Feedback,        // A1: "Plug in headphones or the room will start screaming."
    SpeakerAnyway,   // A2: "Playing through the speaker. Keep it low."
    Unplugged,       // A3: "Headphones out. I muted you so nothing howls."
    Bluetooth,       // A4: "Bluetooth is too laggy for live playing."
};

struct SafetyDecision {
    bool mute = false;
    Banner banner = Banner::None;
    bool operator==(const SafetyDecision&) const = default;
};

class RouteSafety {
public:
    // A new or re-reported route. A route that differs from the last one ends
    // any override and re-shows dismissible banners where they still apply.
    SafetyDecision onRoute(const Route& route);

    // "Play through speaker anyway", or tapping the muted volume button.
    // Only has an effect while the feedback rule is muting.
    SafetyDecision overrideSpeaker();

    // The speaker strip's "Mute": back to the rule's mute.
    SafetyDecision endOverride();

    // The banner's dismiss button (Bluetooth note, speaker strip). Feedback
    // and Unplugged banners can't be dismissed; they go when the route is safe.
    SafetyDecision dismissBanner();

    // Developer setting "Auto-mute on speaker" (default on).
    void setAutoMuteEnabled(bool enabled);
    bool autoMuteEnabled() const noexcept { return autoMute_; }

    SafetyDecision current() const noexcept { return decision_; }

    // Bluetooth devices whose note was dismissed, for saving between launches.
    const std::set<std::string>& dismissedBluetooth() const noexcept { return dismissedBluetooth_; }
    void setDismissedBluetooth(std::set<std::string> ids);

    static bool isFeedbackRisk(const Route& route) noexcept;

private:
    SafetyDecision decide_() const;

    bool haveRoute_ = false;
    Route route_;
    bool unplugged_ = false;          // the last change took personal listening away
    bool overridden_ = false;
    bool stripDismissed_ = false;
    bool autoMute_ = true;
    std::set<std::string> dismissedBluetooth_;
    SafetyDecision decision_;
};

}  // namespace guitar_dsp::audio
