#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

namespace guitar_dsp::app {

// Capture (design doc D23.3): one row on the simple screen.
//   [● Record] [▶ Play] [Loop]  0:12 / 0:30  [⋯]
// Record the dry guitar, then play it back through the current mode or kit
// (great for trying kits without picking up the guitar). ⋯ = Save as WAV,
// Open a recording, Clear.
class CaptureBar : public juce::Component, private juce::Timer {
public:
    explicit CaptureBar(PluginProcessor& p);
    ~CaptureBar() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<juce::Colour()> accent;   // the mode colour, for the active buttons

private:
    void timerCallback() override;
    void refresh();
    void showMenu();
    void saveTake();
    void openRecording();

    PluginProcessor& processor_;
    juce::TextButton recordBtn_, playBtn_, loopBtn_ {"Loop"}, moreBtn_;
    juce::Rectangle<int> timeArea_;
    juce::String timeText_;
    std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace guitar_dsp::app
