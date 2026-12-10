#include "audio/RouteSafety.h"

#include <utility>

namespace guitar_dsp::audio {

namespace {
bool sameRoute(const Route& a, const Route& b) {
    return a.output == b.output && a.input == b.input && a.outputId == b.outputId;
}
// Listening the player does on their own: headphones, an interface's outputs,
// Bluetooth. Losing it for a room speaker is an "unplug".
bool isPersonal(OutputKind k) {
    return k == OutputKind::Headphones || k == OutputKind::Interface || k == OutputKind::Bluetooth;
}
}  // namespace

bool RouteSafety::isFeedbackRisk(const Route& route) noexcept {
    const bool roomSpeaker = route.output == OutputKind::BuiltInSpeaker
                          || route.output == OutputKind::RoomExternal;
    return roomSpeaker && route.input == InputKind::BuiltInMic;
}

SafetyDecision RouteSafety::onRoute(const Route& route) {
    if (haveRoute_ && sameRoute(route, route_)) return decision_;
    unplugged_ = haveRoute_ && isPersonal(route_.output) && isFeedbackRisk(route);
    overridden_ = false;
    stripDismissed_ = false;
    route_ = route;
    haveRoute_ = true;
    decision_ = decide_();
    return decision_;
}

SafetyDecision RouteSafety::overrideSpeaker() {
    if (haveRoute_ && autoMute_ && isFeedbackRisk(route_)) {
        overridden_ = true;
        stripDismissed_ = false;
        decision_ = decide_();
    }
    return decision_;
}

SafetyDecision RouteSafety::endOverride() {
    if (overridden_) {
        overridden_ = false;
        decision_ = decide_();
    }
    return decision_;
}

SafetyDecision RouteSafety::dismissBanner() {
    if (decision_.banner == Banner::Bluetooth) dismissedBluetooth_.insert(route_.outputId);
    else if (decision_.banner == Banner::SpeakerAnyway) stripDismissed_ = true;
    decision_ = decide_();
    return decision_;
}

void RouteSafety::setAutoMuteEnabled(bool enabled) {
    autoMute_ = enabled;
    decision_ = decide_();
}

void RouteSafety::setDismissedBluetooth(std::set<std::string> ids) {
    dismissedBluetooth_ = std::move(ids);
    decision_ = decide_();
}

SafetyDecision RouteSafety::decide_() const {
    if (!haveRoute_) return {};
    if (route_.output == OutputKind::Bluetooth)
        return {false, dismissedBluetooth_.count(route_.outputId) ? Banner::None : Banner::Bluetooth};
    if (!autoMute_ || !isFeedbackRisk(route_)) return {};
    if (overridden_) return {false, stripDismissed_ ? Banner::None : Banner::SpeakerAnyway};
    return {true, unplugged_ ? Banner::Unplugged : Banner::Feedback};
}

}  // namespace guitar_dsp::audio
