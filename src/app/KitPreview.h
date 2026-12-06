#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <memory>

namespace guitar_dsp { class PluginProcessor; }

namespace guitar_dsp::app {

// Plays a kit's listening demo (preview.mp3 inside the .gspeak) for the ▶︎
// button in the Sounds list (design doc §24, D24.6). Reading and decoding run
// on a background thread; the decoded buffer goes to the processor by pointer
// swap (PluginProcessor::playKitPreview). One preview at a time.
// Message thread only (apart from the private worker).
class KitPreview {
public:
    explicit KitPreview(PluginProcessor& p);
    ~KitPreview();

    // Starts `key`'s preview (replacing any other). Does nothing while muted.
    void play(const juce::File& kit, const juce::String& key);
    void stop();
    // The preview loading or playing ("" none). Call from a timer: it notices
    // when the processor stopped one by itself (end, guitar played, muted).
    juce::String activeKey();
    bool isLoading() const noexcept { return loading_; }

private:
    PluginProcessor& p_;
    juce::ThreadPool pool_ {1};
    std::shared_ptr<int> generation_ = std::make_shared<int>(0);   // newest request; stale results are dropped
    juce::String key_;
    bool loading_ = false;
    int  startsAtPlay_ = -1;   // processor start count when ours began
};

} // namespace guitar_dsp::app
