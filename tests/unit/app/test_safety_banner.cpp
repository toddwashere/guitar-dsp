#include <catch2/catch_test_macros.hpp>
#include "app/SafetyBanner.h"

#include <juce_gui_basics/juce_gui_basics.h>

using guitar_dsp::app::SafetyBanner;
using guitar_dsp::audio::Banner;

namespace {
// SAFETY_BANNER_PNG=<folder> writes each banner as a PNG for a look.
void maybeSave(SafetyBanner& b, const juce::String& name) {
    const auto dir = juce::SystemStats::getEnvironmentVariable("SAFETY_BANNER_PNG", {});
    if (dir.isEmpty()) return;
    juce::Image img(juce::Image::ARGB, b.getWidth() + 24, b.getHeight() + 24, true);
    {
        juce::Graphics g(img);
        g.fillAll(juce::Colour(0xff0e0f12));
        g.setOrigin(12, 12);
        b.paintEntireComponent(g, false);
    }
    juce::File(dir).createDirectory();
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    out.setPosition(0); out.truncate();
    juce::PNGImageFormat().writeImageToStream(img, out);
}
}  // namespace

TEST_CASE("SafetyBanner: each banner lays out with its copy and buttons", "[app][route_safety]") {
    juce::ScopedJuceInitialiser_GUI gui;
    struct Case { Banner banner; bool mac; const char* name; };
    for (const auto& c : {Case{Banner::Feedback, false, "A1-feedback"}, Case{Banner::SpeakerAnyway, false, "A2-speaker-anyway"},
                          Case{Banner::Unplugged, false, "A3-unplugged"}, Case{Banner::Bluetooth, false, "A4-bluetooth"},
                          Case{Banner::Feedback, true, "M1-feedback-mac"}}) {
        SafetyBanner b;
        b.show(c.banner, c.mac);
        CHECK(b.isVisible());
        const int h = b.preferredHeight(366);
        CHECK(h >= 56);
        CHECK(h < 260);
        b.setSize(366, h);
        const auto copy = SafetyBanner::copyFor(c.banner, c.mac);
        CHECK(copy.title.isNotEmpty());
        CHECK(b.getTitle().contains(copy.title));
        // Buttons sit inside the card and don't overlap the text column's end.
        for (auto* child : b.getChildren())
            if (child->isVisible()) CHECK(b.getLocalBounds().contains(child->getBounds()));
        maybeSave(b, c.name);
    }
}

TEST_CASE("SafetyBanner: hidden for no banner; Mac wording differs", "[app][route_safety]") {
    juce::ScopedJuceInitialiser_GUI gui;
    SafetyBanner b;
    b.show(Banner::None, false);
    CHECK_FALSE(b.isVisible());
    CHECK(b.preferredHeight(366) == 0);
    CHECK(SafetyBanner::copyFor(Banner::Feedback, true).body.contains("Mac"));
    CHECK_FALSE(SafetyBanner::copyFor(Banner::Feedback, false).body.contains("Mac"));
}

TEST_CASE("SafetyBanner: buttons call the right handler", "[app][route_safety]") {
    juce::ScopedJuceInitialiser_GUI gui;
    SafetyBanner b;
    int overrides = 0, mutes = 0, dismissals = 0;
    b.onOverride = [&] { ++overrides; };
    b.onMute = [&] { ++mutes; };
    b.onDismiss = [&] { ++dismissals; };
    auto clickVisible = [&b] {
        for (auto* child : b.getChildren())
            if (auto* btn = dynamic_cast<juce::Button*>(child); btn != nullptr && btn->isVisible() && btn->onClick) btn->onClick();
    };
    b.show(Banner::Feedback, false); b.setSize(366, b.preferredHeight(366));
    clickVisible();
    b.show(Banner::SpeakerAnyway, false); b.setSize(366, b.preferredHeight(366));
    clickVisible();
    b.show(Banner::Bluetooth, false); b.setSize(366, b.preferredHeight(366));
    clickVisible();
    CHECK(overrides == 1);
    CHECK(mutes == 1);
    CHECK(dismissals == 1);
}
