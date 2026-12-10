#include "KitPreview.h"

#include "PackStore.h"
#include "PluginProcessor.h"

namespace guitar_dsp::app {

KitPreview::KitPreview(PluginProcessor& p) : p_(p) {}

KitPreview::~KitPreview() {
    ++*generation_;            // results still on their way are ignored
    pool_.removeAllJobs(true, 2000);
    p_.stopKitPreview();
}

void KitPreview::play(const juce::File& kit, const juce::String& key) {
    stop();
    if (p_.isOutputSilenced() || !kit.existsAsFile()) return;
    key_ = key;
    loading_ = true;
    const int gen = ++*generation_;
    std::weak_ptr<int> alive = generation_;
    const double rate = p_.getSampleRate() > 0.0 ? p_.getSampleRate() : 48000.0;
    pool_.addJob([this, kit, gen, alive, rate] {
        std::shared_ptr<const std::vector<float>> pcm;
        if (auto bytes = PackStore::readPreview(kit)) pcm = PackStore::decodePreview(*bytes, rate);
        juce::MessageManager::callAsync([this, gen, alive, pcm] {
            auto g = alive.lock();
            if (g == nullptr || *g != gen) return;   // gone, or another preview was asked for since
            loading_ = false;
            if (pcm == nullptr || p_.isOutputSilenced()) { key_.clear(); return; }
            p_.playKitPreview(pcm);
            startsAtPlay_ = p_.kitPreviewStarts();
        });
    });
}

void KitPreview::stop() {
    ++*generation_;
    loading_ = false;
    if (key_.isNotEmpty()) p_.stopKitPreview();
    key_.clear();
    startsAtPlay_ = -1;
}

juce::String KitPreview::activeKey() {
    if (key_.isEmpty() || loading_) return key_;
    if (p_.isOutputSilenced()) { stop(); return {}; }
    // Ours finished (or was stopped by the guitar) once the processor says
    // nothing plays and no newer preview replaced it.
    if (!p_.kitPreviewPlaying() || p_.kitPreviewStarts() != startsAtPlay_) { key_.clear(); startsAtPlay_ = -1; }
    return key_;
}

} // namespace guitar_dsp::app
