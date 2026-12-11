#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "PluginProcessor.h"

namespace guitar_dsp::app {

// A round-cornered button that draws a transport icon (shared look with the
// TextButtons around it). Text, if set, is drawn after the icon (e.g. "120").
class IconButton : public juce::Button {
public:
    enum class Icon { Record, Stop, Play, Loop, Metronome, More };
    explicit IconButton(Icon i) : juce::Button({}), icon_(i) {}
    void setIcon(Icon i) { if (i != icon_) { icon_ = i; repaint(); } }
    void setFill(juce::Colour c) { if (c != fill_) { fill_ = c; repaint(); } }
    void setIconColour(juce::Colour c) { if (c != ink_) { ink_ = c; repaint(); } }
    void setLabel(const juce::String& s) { if (s != label_) { label_ = s; repaint(); } }
    void setNeedle(float v) { if (std::abs(v - needle_) > 0.01f) { needle_ = v; repaint(); } }   // metronome: -1 .. 1
    void paintButton(juce::Graphics&, bool over, bool down) override;
private:
    Icon icon_;
    juce::Colour fill_ { 0xff17191f }, ink_ { 0xfff2f3f5 };
    juce::String label_;
    float needle_ = 1.0f;
};

// Capture (design doc D23.3):
//   [Square Lead · as recorded ▾]
//   [ waveform of the whole take, played part lit, playhead; click/drag = jump ]
//   [●] [▶] [↻] [metronome 120]   -0:12   [⋯]
// Record waits for your first note (no silence at the start); with the
// metronome on it counts in one bar instead and keeps takes to whole bars.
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
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

    static constexpr int kPreferredHeight = 26 + 52 + 8 + 36;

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
    void saveRegion();                   // the handles' positions, into the take's take.json
    bool loadDemo_();                    // the bundled demo riff (G26); false = try again later
    bool demoDone_ = false;
    std::vector<float> demoSamples_;     // decoded once
    double demoRate_ = 0.0;
    int demoWait_ = 0;                   // timer ticks until the next try
    juce::File currentFolder_;           // where the current take is saved (if it is)
    void updatePeaks();
    void seekTo(int x);
    void paintWave(juce::Graphics&);
    juce::String playbackLabel() const;

    PluginProcessor& processor_;
    void showMetronome();
    IconButton recordBtn_ { IconButton::Icon::Record }, playBtn_ { IconButton::Icon::Play },
               loopBtn_ { IconButton::Icon::Loop }, metroBtn_ { IconButton::Icon::Metronome },
               moreBtn_ { IconButton::Icon::More };
    juce::TextButton soundChip_;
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
    // Play/loop range handles on the waveform.
    enum class Drag { None, Seek, Start, End };
    Drag drag_ = Drag::None;
    juce::Rectangle<float> waveInner() const { return waveArea_.toFloat().reduced(10.0f, 6.0f); }
    float sampleToX(double s) const;
    int   xToSample(float x) const;
    // Metronome needle: flips on every click and swings over ~0.12 s.
    int   lastClickCount_ = 0;
    float needle_ = 1.0f, needleTarget_ = 1.0f;
};

} // namespace guitar_dsp::app
