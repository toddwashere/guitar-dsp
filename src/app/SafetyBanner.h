#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "audio/RouteSafety.h"

namespace guitar_dsp::app {

// The feedback-safety banner (plan G25a, mockups A1-A4): a card under the
// header with the Talking Pick on the left. Feedback and Unplugged are
// orange with "Play through speaker anyway"; the speaker-anyway strip is
// slim with "Mute"; Bluetooth is blue with a dismiss button.
class SafetyBanner : public juce::Component {
public:
    SafetyBanner();

    // Hidden for Banner::None. `mac` picks the Mac wording.
    void show(audio::Banner banner, bool mac);
    audio::Banner banner() const noexcept { return banner_; }
    int preferredHeight(int width) const;

    std::function<void()> onOverride;   // "Play through speaker anyway"
    std::function<void()> onMute;       // the strip's "Mute"
    std::function<void()> onDismiss;    // Bluetooth ×

    void paint(juce::Graphics&) override;
    void resized() override;

    struct Copy { juce::String kicker, title, body, action; };
    static Copy copyFor(audio::Banner banner, bool mac);   // every string in one place

private:
    struct Layout {
        juce::Rectangle<float> art;
        juce::Rectangle<float> kicker, title, body;
        juce::Rectangle<int> action, close;
        int height = 0;
    };
    Layout layout_(int width) const;
    bool slim_() const noexcept { return banner_ == audio::Banner::SpeakerAnyway; }

    audio::Banner banner_ = audio::Banner::None;
    bool mac_ = false;
    Copy copy_;
    juce::TextButton action_;
    juce::TextButton close_;
};

}  // namespace guitar_dsp::app
