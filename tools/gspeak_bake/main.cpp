// gspeak_bake: pre-render Sung Direct (Scene 12) voice packs offline.
//
// For each .gspeak given, this does exactly what the plugin does on the first
// Scene 12 activation (SungDirectPath::setGrainsForBank, slow path), but ahead of
// time and on every CPU core:
//   1. GspeakBundle::read(file, engineRate)          (resamples if needed)
//   2. split the master clip into per-vowel grains    (copy of
//      PluginProcessor::splitMasterClipIntoBank_, kept in step by hand)
//   3. bundleHash = PrerenderCache::hashBytes(master samples)
//   4. per grain: analyseGrain (WORLD Harvest/CheapTrick/D4C) →
//      FormantShifter::preRenderGrain (37 pitch variants)
//   5. PrerenderCache::write(<out>/<hash>.bake, ...)
// The plugin then finds <hash>.bake and loads it in well under a second.
//
// The hash covers the resampled audio, so bake at the rate the plugin will run
// at (48 kHz on iPhone and on Todd's Mac setup).
//
// Usage: gspeak_bake [--rate 48000] [--out DIR] [--threads N] file.gspeak...

#include "FormantShifter.h"
#include "GrainAnalyser.h"
#include "GspeakBundle.h"
#include "PrerenderCache.h"
#include "TTSClip.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace guitar_dsp::audio;

namespace {

// Keep in step with PluginProcessor::splitMasterClipIntoBank_.
std::vector<TTSClipPtr> splitMasterClipIntoBank(const TTSClipPtr& master) {
    std::vector<TTSClipPtr> out;
    if (!master) return out;
    const std::size_t totalSamples = master->samples.size();
    for (const auto& p : master->phonemes) {
        const std::size_t start = std::min(p.startSample, totalSamples);
        const std::size_t end   = std::min(p.endSample,   totalSamples);
        if (end <= start) continue;

        auto sub = std::make_shared<TTSClip>();
        sub->sampleRate = master->sampleRate;
        sub->samples.assign(master->samples.begin() + static_cast<std::ptrdiff_t>(start),
                            master->samples.begin() + static_cast<std::ptrdiff_t>(end));
        if (!p.bankKey.empty()) {
            sub->bankKey       = p.bankKey;
            sub->anchorPitchHz = p.anchorPitchHz;
        } else {
            if      (p.label == "a") sub->bankKey = "sung_ah";
            else if (p.label == "e") sub->bankKey = "sung_eh";
            else if (p.label == "i") sub->bankKey = "sung_ee";
            else if (p.label == "o") sub->bankKey = "sung_oh";
            else if (p.label == "u") sub->bankKey = "sung_oo";
            else                     sub->bankKey = "sung_ah";
            sub->anchorPitchHz = 0.0f;
        }
        sub->variantTag = master->variantTag;
        out.push_back(std::const_pointer_cast<const TTSClip>(sub));
    }
    return out;
}

struct Options {
    double rate = 48000.0;
    juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile("prebake");
    int threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<juce::File> inputs;
};

bool bakeOne(const juce::File& file, const Options& opt, juce::var& summary) {
    const auto started = std::chrono::steady_clock::now();
    auto loaded = GspeakBundle::read(file, opt.rate);
    if (!loaded || !loaded->clip || loaded->clip->samples.empty()) {
        std::fprintf(stderr, "  ! couldn't read %s\n", file.getFullPathName().toRawUTF8());
        return false;
    }
    const auto& master = loaded->clip;
    const auto bank = splitMasterClipIntoBank(master);
    const auto hash = PrerenderCache::hashBytes(master->samples.data(),
                                                master->samples.size() * sizeof(float));
    std::printf("%s: %zu grains, %.1f s audio, hash %s\n",
                file.getFileName().toRawUTF8(), bank.size(),
                double(master->samples.size()) / master->sampleRate, hash.c_str());

    // Render every grain, in parallel; keep the plugin's order and indices.
    std::vector<std::shared_ptr<ShifterGrain>> rendered(bank.size());
    std::atomic<std::size_t> next{0}, done{0};
    std::mutex printLock;
    auto worker = [&] {
        for (;;) {
            const std::size_t i = next.fetch_add(1);
            if (i >= bank.size()) return;
            const auto& c = bank[i];
            if (!c || c->samples.empty()) continue;
            auto raw = analyseGrain(c->samples.data(), static_cast<int>(c->samples.size()),
                                    static_cast<int>(c->sampleRate));
            if (raw) rendered[i] = FormantShifter::preRenderGrain(raw);
            const auto n = ++done;
            std::lock_guard<std::mutex> lock(printLock);
            std::printf("  grain %zu/%zu (%s)\n", n, bank.size(), c->bankKey.c_str());
            std::fflush(stdout);
        }
    };
    std::vector<std::thread> pool;
    for (int t = 0; t < opt.threads; ++t) pool.emplace_back(worker);
    for (auto& t : pool) t.join();

    std::vector<PrerenderCache::GrainEntry> entries;
    for (std::size_t i = 0; i < bank.size(); ++i) {
        if (!rendered[i]) continue;
        PrerenderCache::GrainEntry e;
        e.phonemeIdx    = static_cast<int>(i);
        e.anchorPitchHz = bank[i]->anchorPitchHz;
        e.grain         = rendered[i];
        entries.push_back(std::move(e));
    }

    opt.outDir.createDirectory();
    const auto bakeFile = opt.outDir.getChildFile(juce::String(hash) + ".bake");
    const int rate = static_cast<int>(bank.empty() || !bank.front() ? opt.rate : bank.front()->sampleRate);
    if (!PrerenderCache::write(bakeFile, hash, rate, FormantShifter::kSemitoneRange, entries)) {
        std::fprintf(stderr, "  ! write failed: %s\n", bakeFile.getFullPathName().toRawUTF8());
        return false;
    }
    // Round-trip check: the plugin's own reader must accept it.
    const auto check = PrerenderCache::read(bakeFile, hash, FormantShifter::kSemitoneRange);
    const bool ok = check.has_value() && check->size() == entries.size();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::printf("  → %s (%.1f MB, %zu grains, read-back %s) in %.0f s\n",
                bakeFile.getFileName().toRawUTF8(), bakeFile.getSize() / 1e6,
                entries.size(), ok ? "OK" : "FAILED", seconds);

    auto* item = new juce::DynamicObject();
    item->setProperty("gspeak", file.getFileName());
    item->setProperty("bake", bakeFile.getFileName());
    item->setProperty("bundleHash", juce::String(hash));
    item->setProperty("sampleRate", rate);
    item->setProperty("grains", static_cast<int>(entries.size()));
    item->setProperty("semitoneRange", FormantShifter::kSemitoneRange);
    item->setProperty("bytes", static_cast<juce::int64>(bakeFile.getSize()));
    summary.append(juce::var(item));
    return ok;
}

} // namespace

int main(int argc, char* argv[]) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--rate" && i + 1 < argc)         opt.rate = std::stod(argv[++i]);
        else if (a == "--out" && i + 1 < argc)     opt.outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[++i]);
        else if (a == "--threads" && i + 1 < argc) opt.threads = std::max(1, std::stoi(argv[++i]));
        else opt.inputs.push_back(juce::File::getCurrentWorkingDirectory().getChildFile(argv[i]));
    }
    if (opt.inputs.empty()) {
        std::fprintf(stderr, "usage: gspeak_bake [--rate 48000] [--out DIR] [--threads N] file.gspeak...\n");
        return 2;
    }
    std::printf("Baking %zu voice(s) at %.0f Hz on %d threads → %s\n", opt.inputs.size(), opt.rate,
                opt.threads, opt.outDir.getFullPathName().toRawUTF8());

    juce::var summary;
    summary.resize(0);
    bool allOk = true;
    for (const auto& f : opt.inputs) allOk = bakeOne(f, opt, summary) && allOk;

    // index.json: which .bake belongs to which voice pack (for the app and for humans).
    auto* root = new juce::DynamicObject();
    root->setProperty("tool", "gspeak_bake");
    root->setProperty("voices", summary);
    opt.outDir.getChildFile("index.json").replaceWithText(juce::JSON::toString(juce::var(root)));
    return allOk ? 0 : 1;
}
