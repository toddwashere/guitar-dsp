#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace guitar_dsp { class PluginProcessor; }

namespace guitar_dsp::app {

// Developer check for Speak Kits v2, run inside the real Mac standalone app:
//   GUITAR_SPEAK_KIT_DEMO=/some/folder "Guitar Speech.app/Contents/MacOS/Guitar Speech"
// Lists the kits the Sounds list shows, decodes every kit's preview, opens the
// Sounds list (all / a search / drums) with screenshots, plays a preview from
// its row button and measures the output, then checks that closing the list
// stops it. Writes kitdemo.txt + PNGs to the folder, restores what it
// changed and quits. Never runs unless the variable is set.
class KitDemo : private juce::Timer {
public:
    KitDemo(PluginProcessor& p, juce::Component& window, juce::File outDir, std::function<void()> onFinished);
    ~KitDemo() override;

private:
    void timerCallback() override;
    void snapshot(const juce::String& name);
    void log(const juce::String& line);

    PluginProcessor& p_;
    juce::Component& window_;
    juce::File out_;
    std::function<void()> onFinished_;
    juce::String report_;
    int step_ = 0, ticks_ = 0;
    float peak_ = 0.0f;
    bool sawPlaying_ = false;
    bool savedMuted_ = false;
    float savedVolumeDb_ = 0.0f;
    juce::String restoreKey_;   // the sound that was current, picked again at the end
};

// Developer check for Ask the AI, in the real Mac standalone app:
//   GUITAR_SPEAK_AI_DEMO=/some/folder "Guitar Speech.app/Contents/MacOS/Guitar Speech"
// Asks through the app's own Ask path: a question to the configured chain,
// a follow-up (the conversation carries on), then with Claude first and no key
// (falls back), then with Ollama first. Writes aidemo.txt + screenshots
// (ask, settings), restores the AI settings it changed, and quits.
class AiDemo : private juce::Timer {
public:
    AiDemo(PluginProcessor& p, juce::Component& window, juce::File outDir, std::function<void()> onFinished);
    ~AiDemo() override;
private:
    void timerCallback() override;
    void snapshot(const juce::String& name);
    PluginProcessor& p_;
    juce::Component& window_;
    juce::File out_;
    std::function<void()> onFinished_;
    juce::String report_;
    int step_ = 0, ticks_ = 0;
    juce::int64 askedAt_ = 0;
    std::string savedFirst_, savedKey_;
    bool savedMuted_ = false;
};

} // namespace guitar_dsp::app
