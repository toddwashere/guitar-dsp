#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "PluginProcessor.h"

namespace guitar_dsp::app {

// Capture (design doc D23.3):
//   [Square Lead · as recorded ▾]
//   [ waveform of the whole take, played part lit, playhead; click/drag = jump ]
//   [● Record] [▶ Play] [↻ Loop]  -0:12  [⋯]
// Every take keeps the dry guitar and the sound as you heard it, and is saved
// to the Recordings folder with the sound it was made with. The chip picks how
// it plays back: as recorded (jam over it in another mode), through the
// current sound, or the raw guitar.
class CaptureBar : public juce::Component, private juce::Timer {
public:
    explicit CaptureBar(PluginProcessor& p);
    ~CaptureBar() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;

    static constexpr int kPreferredHeight = 26 + 52 + 8 + 40;

    std::function<juce::Colour()> accent;          // the mode colour
    std::function<juce::String()> describeSound;   // e.g. "Square Lead (Synth)"

    static juce::File recordingsFolder();

private:
    void timerCallback() override;
    void refresh();
    void showMenu();
    void showPlaybackMenu();
    void exportTake(bool heard);
    void openRecording();
    void openSaved(const juce::File& folder);
    void saveToLibrary();
    void updatePeaks();
    void seekTo(int x);
    void paintWave(juce::Graphics&);
    juce::String playbackLabel() const;

    PluginProcessor& processor_;
    juce::TextButton recordBtn_, playBtn_, loopBtn_, moreBtn_, soundChip_;
    juce::Rectangle<int> timeArea_, waveArea_;
    juce::String timeText_;
    juce::String recordedWith_;          // the sound the current take was made with
    bool wasRecording_ = false;
    std::unique_ptr<juce::FileChooser> chooser_;
    // Peak of each block of kPeakBlock samples, filled as the take grows.
    static constexpr int kPeakBlock = 256;
    std::vector<float> peaks_;
    int peaksSamples_ = 0, peaksVersion_ = -1;
    double lastDrawnLen_ = -1.0;
};

} // namespace guitar_dsp::app
