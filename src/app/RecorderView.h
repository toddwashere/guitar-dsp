#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

#include "PluginProcessor.h"
#include "PackStore.h"

namespace guitar_dsp::app {

// Guided recorder for a Speak Kit sound (design doc §22, D22.2).
//
// "Match a pitch" on (default): pick a target note, sing it; once you hold it
// steady for half a second we count 3, 2, 1 and record 2 seconds. Off: count
// in, then record any word or sound until you tap (up to 10 s). Then review:
// play it back, choose "follow my pitch", Keep or Retry. The output is muted
// while recording so the speakers don't end up in the take.
class RecorderView : public juce::Component, private juce::Timer {
public:
    RecorderView(PluginProcessor& p, std::function<void(Pack::KitSound)> onKeep, std::function<void()> onCancel);
    ~RecorderView() override;

    // Opens on the setup page. suggestedNote: target note to start with.
    void open(int suggestedNote, const juce::String& suggestedName, bool matchPitch = true);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void tap_(const juce::MouseEvent&);   // a tap's action, on release
    bool keyPressed(const juce::KeyPress&) override;

private:
    enum class Stage { Setup, Tune, Countdown, Recording, Review };
    void timerCallback() override;
    void setStage_(Stage s);
    void startTuneOrCountdown_();
    void beginRecording_();
    void finishRecording_();
    void close_(bool keep);
    void restoreMute_();
    float centsOff_(float hz) const;   // vs target, +/- 600

    PluginProcessor& processor_;
    std::function<void(Pack::KitSound)> onKeep_;
    std::function<void()> onCancel_;

    Stage stage_ = Stage::Setup;
    bool matchPitch_ = true;
    bool followPitch_ = true;
    int target_ = 57;                 // A3
    juce::TextEditor name_;

    double steadyFor_ = 0.0;          // seconds within +/-25 cents
    double stageTime_ = 0.0;          // seconds since the stage began
    juce::int64 lastTick_ = 0;
    float liveHz_ = 0.0f;
    std::vector<float> takeHz_;       // pitch readings while recording
    std::vector<float> take_;         // trimmed take
    double sampleRate_ = 48000.0;
    float takeCents_ = 0.0f;
    bool  takeSteady_ = false;
    bool  hadMute_ = false, muting_ = false;

    // Layout (set in resized()).
    juce::Rectangle<int> top_, cancel_, matchRow_, noteRow_, noteMinus_, notePlus_, nameRow_,
        primary_, secondary_, importLink_, big_, wave_, followRow_, play_;
public:
    std::function<void()> onImport;   // "Or import a sound file..."
};

} // namespace guitar_dsp::app
