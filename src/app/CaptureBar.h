#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

namespace guitar_dsp::app {

// Capture (design doc D23.3): the whole take as a waveform (played part
// highlighted, playhead; click or drag to jump), and below it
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
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;

    static constexpr int kPreferredHeight = 40 + 8 + 52;

    std::function<juce::Colour()> accent;   // the mode colour, for the active buttons

private:
    void timerCallback() override;
    void refresh();
    void showMenu();
    void saveTake();
    void openRecording();
    void updatePeaks();
    void seekTo(int x);
    void paintWave(juce::Graphics&);

    PluginProcessor& processor_;
    juce::TextButton recordBtn_, playBtn_, loopBtn_ {"Loop"}, moreBtn_;
    juce::Rectangle<int> timeArea_, waveArea_;
    // Peak of each block of kPeakBlock samples, filled as the take grows.
    static constexpr int kPeakBlock = 256;
    std::vector<float> peaks_;
    int peaksSamples_ = 0, peaksVersion_ = -1;
    double lastDrawnLen_ = -1.0;
    juce::String timeText_;
    std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace guitar_dsp::app
