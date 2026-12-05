#pragma once
#include <memory>
#include <string>
#include <vector>

#include "TTSClip.h"

namespace guitar_dsp::audio {

class AppleTTSSource;
class TTSPrewarmer;

// "One word at a time" for Talk: speaks every word of a phrase on its own
// (several Apple synthesizers in parallel, each with its own worker thread)
// and joins the results with joinWordClips, so each slice is exactly one
// word. Used when the user picks it in Settings, and automatically when the
// engine's word marks don't match the typed words.
//
// Message thread: start(), poll(). Synthesis runs on the workers.
class PerWordSynth {
public:
    explicit PerWordSynth(int workers = 4);
    ~PerWordSynth();

    // Output sample rate. Call before start(); recreates the workers.
    void prepare(double sampleRate);
    // Apple voice id ("" = system default). Changing it drops cached words.
    void setVoice(const std::string& voiceId);

    // Queue every word (idempotent: words already done or queued are reused).
    void start(const std::vector<std::string>& words);
    // 0 = still working, 1 = ready (`out` set), -1 = a word failed.
    int poll(const std::vector<std::string>& words, TTSClipPtr& out) const;

private:
    struct Worker;
    void rebuild_();
    std::size_t workerFor_(const std::string& word) const;

    int         n_;
    double      sampleRate_ = 48000.0;
    std::string voice_;
    std::vector<std::unique_ptr<Worker>> workers_;
};

} // namespace guitar_dsp::audio
