#include "PerWordSynth.h"

#include "AppleTTSSource.h"
#include "TTSPrewarmer.h"
#include "WordClips.h"

#include <functional>

namespace guitar_dsp::audio {

struct PerWordSynth::Worker {
    // Prewarmer declared after the source so it is destroyed (joined) first.
    std::unique_ptr<AppleTTSSource> source;
    std::unique_ptr<TTSPrewarmer>   prewarmer;
};

PerWordSynth::PerWordSynth(int workers) : n_(workers < 1 ? 1 : workers) { rebuild_(); }

PerWordSynth::~PerWordSynth() {
    for (auto& w : workers_) w->prewarmer.reset();   // join before the sources go
}

void PerWordSynth::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    rebuild_();
}

void PerWordSynth::setVoice(const std::string& voiceId) {
    if (voiceId == voice_) return;
    voice_ = voiceId;
    rebuild_();
}

void PerWordSynth::rebuild_() {
    for (auto& w : workers_) w->prewarmer.reset();
    workers_.clear();
    for (int i = 0; i < n_; ++i) {
        auto w = std::make_unique<Worker>();
        w->source = std::make_unique<AppleTTSSource>();
        w->source->prepare(sampleRate_);
        w->source->setVoice(voice_);
        w->prewarmer = std::make_unique<TTSPrewarmer>(*w->source);
        workers_.push_back(std::move(w));
    }
}

// The same word always goes to the same worker, so its cached clip is found.
std::size_t PerWordSynth::workerFor_(const std::string& word) const {
    return std::hash<std::string>{}(word) % workers_.size();
}

void PerWordSynth::start(const std::vector<std::string>& words) {
    // Distinct words hash across the workers, so a phrase runs in parallel.
    for (const auto& w : words) workers_[workerFor_(w)]->prewarmer->enqueue(w);
}

int PerWordSynth::poll(const std::vector<std::string>& words, TTSClipPtr& out) const {
    if (words.empty()) return -1;
    std::vector<TTSClipPtr> clips;
    for (const auto& w : words) {
        const auto& pw = *workers_[workerFor_(w)]->prewarmer;
        if (!pw.isCached(w)) return 0;
        auto c = pw.takeIfReady(w);
        if (!c || c->samples.empty()) return -1;
        clips.push_back(std::move(c));
    }
    out = joinWordClips(clips, words, sampleRate_, 40.0);
    return out ? 1 : -1;
}

} // namespace guitar_dsp::audio
