// NewNoteDetector on let-ring patterns: each new pluck lands while earlier
// strings keep ringing (no damping). Reports how often it names the new note.
#include "audio/NewNoteDetector.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using namespace guitar_dsp::audio;
struct Str { std::vector<float> dl; std::size_t i = 0; float loss = 0.996f; float amp = 1.0f;
  float tick() { if (dl.empty()) return 0.0f; auto p = i % dl.size(), q = (i + 1) % dl.size(); float y = dl[p]; dl[p] = loss * 0.5f * (dl[p] + dl[q]); ++i; return y * amp; } };
int run(const std::vector<std::pair<int,float>>& seq, double gap, float newAmp, unsigned seed, bool verbose) {
    const double sr = 48000; std::mt19937 rng(seed); std::uniform_real_distribution<float> u(-1, 1);
    NewNoteDetector d; d.prepare(sr);
    std::vector<Str> strings; int ok = 0, total = 0;
    const int per = static_cast<int>(gap * sr);
    for (std::size_t k = 0; k < seq.size(); ++k) {
        Str s; const int N = static_cast<int>(std::lround(sr / (440.0 * std::pow(2.0, (seq[k].first - 69) / 12.0))));
        s.dl.resize(N); for (auto& v : s.dl) v = u(rng) * 0.5f; s.amp = seq[k].second * newAmp; s.loss = 0.9985f;
        // A re-plucked pitch replaces its string; others keep ringing.
        for (auto& o : strings) if (o.dl.size() == s.dl.size()) o.amp = 0.0f;
        strings.push_back(s);
        if (strings.size() > 6) strings.erase(strings.begin());   // a guitar has six strings
        bool marked = false;
        for (int j = 0; j < per; ++j) {
            float x = 0; for (auto& o : strings) x += o.tick();
            if (j == 0) { d.markOnset(); marked = true; }
            d.push(x);
            if (marked && d.ready()) {
                const int got = d.result(); ++total; ok += got == seq[k].first;
                if (verbose || got != seq[k].first) std::printf("  pluck %2zu want %d got %d (conf %.2f)%s\n", k, seq[k].first, got, d.confidence(), got == seq[k].first ? "" : "  <-- miss");
                d.consume(); marked = false;
            }
        }
    }
    return total ? 100 * ok / total : 0;
}
int main() {
    // Arpeggio over an open low string that keeps ringing (One-style fingerpicking).
    std::vector<std::pair<int,float>> arp = {{47,1},{55,.7},{59,.7},{62,.7},{59,.7},{55,.7},{45,1},{55,.7},{57,.7},{60,.7},{57,.7},{55,.7},
                                             {43,1},{55,.7},{59,.7},{62,.7},{64,.7},{62,.7}};
    std::printf("let-ring arpeggio: %d%% right\n", run(arp, 0.22, 1.0f, 1, false));
    std::printf("same, softer new notes (-6 dB): %d%% right\n", run(arp, 0.22, 0.5f, 2, false));
    std::vector<std::pair<int,float>> halfsteps; for (int i = 0; i < 12; ++i) halfsteps.push_back({i % 2 ? 60 : 59, 1});
    std::printf("half steps B3/C4, ringing: %d%% right\n", run(halfsteps, 0.2, 1.0f, 3, false));
    std::vector<std::pair<int,float>> chrom; for (int m = 40; m <= 76; ++m) chrom.push_back({m, 1});
    std::printf("chromatic E2..E5 over ringing strings: %d%% right\n", run(chrom, 0.18, 1.0f, 4, false));
}
