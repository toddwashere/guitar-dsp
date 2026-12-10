#include <catch2/catch_test_macros.hpp>
#include "audio/RouteSafety.h"

using namespace guitar_dsp::audio;

namespace {
Route route(OutputKind out, InputKind in, std::string id = "dev") {
    return Route{out, in, std::move(id)};
}
const Route kSpeakerMic   = route(OutputKind::BuiltInSpeaker, InputKind::BuiltInMic, "spk");
const Route kHeadphones   = route(OutputKind::Headphones, InputKind::BuiltInMic, "hp");
const Route kHeadset      = route(OutputKind::Headphones, InputKind::Other, "hp");
const Route kInterface    = route(OutputKind::Interface, InputKind::Other, "irig");
const Route kBluetooth    = route(OutputKind::Bluetooth, InputKind::BuiltInMic, "airpods");
const Route kHdmiMic      = route(OutputKind::RoomExternal, InputKind::BuiltInMic, "tv");
const Route kAirPlayMic   = route(OutputKind::RoomExternal, InputKind::BuiltInMic, "homepod");
const Route kSpeakerUsbIn = route(OutputKind::BuiltInSpeaker, InputKind::Other, "spk");
}

TEST_CASE("RouteSafety: built-in speaker + built-in mic mutes with the feedback banner", "[route_safety]") {
    RouteSafety s;
    const auto d = s.onRoute(kSpeakerMic);
    CHECK(d.mute);
    CHECK(d.banner == Banner::Feedback);
}

TEST_CASE("RouteSafety: any room speaker + built-in mic mutes (HDMI, AirPlay)", "[route_safety]") {
    RouteSafety s;
    CHECK(s.onRoute(kHdmiMic).mute);
    CHECK(s.current().banner == Banner::Feedback);
    CHECK(s.onRoute(kAirPlayMic).mute);
}

TEST_CASE("RouteSafety: headphones, headsets and interfaces play live with no banner", "[route_safety]") {
    for (const auto& r : {kHeadphones, kHeadset, kInterface, kSpeakerUsbIn}) {
        RouteSafety s;
        const auto d = s.onRoute(r);
        CHECK_FALSE(d.mute);
        CHECK(d.banner == Banner::None);
    }
}

TEST_CASE("RouteSafety: plugging headphones in clears the mute and the banner", "[route_safety]") {
    RouteSafety s;
    REQUIRE(s.onRoute(kSpeakerMic).mute);
    const auto d = s.onRoute(kHeadphones);
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::None);
}

TEST_CASE("RouteSafety: pulling headphones out mutes with the unplugged banner", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kHeadphones);
    const auto d = s.onRoute(kSpeakerMic);
    CHECK(d.mute);
    CHECK(d.banner == Banner::Unplugged);
}

TEST_CASE("RouteSafety: Bluetooth going away to the speaker is also an unplug", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kBluetooth);
    CHECK(s.onRoute(kSpeakerMic).banner == Banner::Unplugged);
}

TEST_CASE("RouteSafety: launching on the speaker shows feedback, not unplugged", "[route_safety]") {
    RouteSafety s;
    CHECK(s.onRoute(kSpeakerMic).banner == Banner::Feedback);
}

TEST_CASE("RouteSafety: override plays through the speaker with the slim strip", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kSpeakerMic);
    const auto d = s.overrideSpeaker();
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::SpeakerAnyway);
}

TEST_CASE("RouteSafety: the same route reported again keeps the override", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kSpeakerMic);
    s.overrideSpeaker();
    const auto d = s.onRoute(kSpeakerMic);
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::SpeakerAnyway);
}

TEST_CASE("RouteSafety: a route change ends the override", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kSpeakerMic);
    s.overrideSpeaker();
    s.onRoute(kHeadphones);
    const auto d = s.onRoute(kSpeakerMic);
    CHECK(d.mute);
    CHECK(d.banner == Banner::Unplugged);
}

TEST_CASE("RouteSafety: override does nothing when there is no feedback risk", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kHeadphones);
    const auto d = s.overrideSpeaker();
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::None);
}

TEST_CASE("RouteSafety: Bluetooth plays live with a dismissible note", "[route_safety]") {
    RouteSafety s;
    auto d = s.onRoute(kBluetooth);
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::Bluetooth);
    d = s.dismissBanner();
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::None);
}

TEST_CASE("RouteSafety: the Bluetooth note shows once per device", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kBluetooth);
    s.dismissBanner();
    s.onRoute(kHeadphones);
    CHECK(s.onRoute(kBluetooth).banner == Banner::None);
    CHECK(s.onRoute(route(OutputKind::Bluetooth, InputKind::BuiltInMic, "speaker2")).banner == Banner::Bluetooth);
}

TEST_CASE("RouteSafety: dismissed Bluetooth devices can be saved and restored", "[route_safety]") {
    RouteSafety a;
    a.onRoute(kBluetooth);
    a.dismissBanner();
    RouteSafety b;
    b.setDismissedBluetooth(a.dismissedBluetooth());
    CHECK(b.onRoute(kBluetooth).banner == Banner::None);
}

TEST_CASE("RouteSafety: feedback banners cannot be dismissed, only overridden", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kSpeakerMic);
    const auto d = s.dismissBanner();
    CHECK(d.mute);
    CHECK(d.banner == Banner::Feedback);
}

TEST_CASE("RouteSafety: the slim strip can be dismissed without unmuting", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kSpeakerMic);
    s.overrideSpeaker();
    const auto d = s.dismissBanner();
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::None);
}

TEST_CASE("RouteSafety: turning auto-mute off (developer setting) never mutes", "[route_safety]") {
    RouteSafety s;
    s.setAutoMuteEnabled(false);
    const auto d = s.onRoute(kSpeakerMic);
    CHECK_FALSE(d.mute);
    CHECK(d.banner == Banner::None);
    s.setAutoMuteEnabled(true);
    CHECK(s.current().mute);
}

TEST_CASE("RouteSafety: unknown routes play live", "[route_safety]") {
    RouteSafety s;
    CHECK_FALSE(s.onRoute(route(OutputKind::Unknown, InputKind::BuiltInMic)).mute);
    CHECK_FALSE(s.onRoute(route(OutputKind::BuiltInSpeaker, InputKind::None)).mute);
}

TEST_CASE("RouteSafety: before any route is known nothing is muted", "[route_safety]") {
    RouteSafety s;
    CHECK_FALSE(s.current().mute);
    CHECK(s.current().banner == Banner::None);
}

TEST_CASE("RouteSafety: the strip's Mute ends the override and mutes again", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kSpeakerMic);
    s.overrideSpeaker();
    const auto d = s.endOverride();
    CHECK(d.mute);
    CHECK(d.banner == Banner::Feedback);
}

TEST_CASE("RouteSafety: endOverride without an override changes nothing", "[route_safety]") {
    RouteSafety s;
    s.onRoute(kHeadphones);
    CHECK(s.endOverride() == SafetyDecision{});
}
