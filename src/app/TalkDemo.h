#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <string>
#include <vector>

namespace guitar_dsp { class PluginProcessor; }

namespace guitar_dsp::app {
class SimpleView;

// Developer check for Talk slicing, run inside the real Mac standalone app.
// Start it with:   GUITAR_SPEAK_TALK_DEMO=/some/folder open -W "Guitar Speech.app"
// (or run the binary with that variable set).
//
// For each test sentence and each slicing setting (words, syllables, one word
// at a time) it switches to Talk, says the sentence the same way the Say
// button does, writes every slice as a WAV, transcribes each slice with the
// bundled whisper model, then (words setting) plucks through the phrase using
// the app's own "replay last note" (a real recorded pluck mixed into the input)
// and saves a screenshot of the window after every pluck. Results go to
// report.json + report.txt in the folder; the app then restores the settings
// it changed and quits. Last, it checks Bypass: a pluck with Bypass on (raw
// guitar out), then one with it off (the voice again).
// GUITAR_SPEAK_TALK_DEMO_QUICK=1 runs only the first sentence (words). Never runs unless the variable is set.
class TalkDemo : private juce::Timer {
public:
    TalkDemo(PluginProcessor& p, juce::Component& window, juce::File outDir,
             std::function<void()> onFinished);
    ~TalkDemo() override;

private:
    struct Run { std::string text; int setting; };   // 0 words, 1 syllables, 2 one word at a time
    enum class Step { Start, WaitScene, Say, WaitInstall, Pluck, WaitPluck, EndPluck, WaitEndPluck, Settle, Next,
                      BypassOn, WaitBypassOn, BypassOff, WaitBypassOff, Done };

    void timerCallback() override;
    void snapshot(const juce::String& name);
    void applySetting(int setting);
    void reportSlices();
    void finish();
    void tapFavourites(SimpleView* view, int i);
    juce::String favLog_;

    PluginProcessor& p_;
    juce::Component& window_;
    juce::File out_;
    std::function<void()> onFinished_;

    std::vector<Run> runs_;
    std::size_t run_ = 0;
    Step step_ = Step::Start;
    juce::int64 stepStart_ = 0;
    int pluck_ = 0;
    int lastNext_ = -1;
    bool midShot_ = false;
    float inMax_ = 0.0f, outMax_ = 0.0f;   // peaks during the current pluck
    juce::String tag_;
    juce::var report_;
    juce::var runReport_;
    juce::var bypassReport_;
    juce::String text_;

    // Restored at the end.
    bool savedSyl_ = false, savedOneWord_ = false, savedPiper_ = false, savedMuted_ = false;
    float savedVolumeDb_ = 0.0f;
    int savedScene_ = 0;
};

} // namespace guitar_dsp::app
