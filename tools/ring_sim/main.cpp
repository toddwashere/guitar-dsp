// Let-ring riff through the real tracker + KeyedPlayer: does each pluck start
// the right note? Compares the normal mode with "Let notes ring".
#include "audio/KeyedPlayer.h"
#include "audio/PitchTrackedCarrier.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <random>
#include <vector>
using namespace guitar_dsp::audio;
struct Str { std::vector<float> dl; std::size_t i = 0; float amp = 1; float tick() { auto p = i % dl.size(), q = (i + 1) % dl.size(); float y = dl[p]; dl[p] = 0.9985f * 0.5f * (dl[p] + dl[q]); ++i; return y * amp; } };
static TTSClipPtr clip(double sr) { auto c = std::make_shared<TTSClip>(); c->sampleRate = sr; c->samples.assign(static_cast<std::size_t>(sr * 3), 0.05f); return c; }
int main(int argc, char** argv) {
    const double sr = 48000; const int block = 256; const double gap = argc > 1 ? atof(argv[1]) : 0.22; const unsigned seed = argc > 2 ? static_cast<unsigned>(atoi(argv[2])) : 9; const float vary = argc > 3 ? static_cast<float>(atof(argv[3])) : 0.0f;
    std::vector<int> seq = {47,55,59,62,59,55, 45,55,57,60,57,55, 43,55,59,62,64,62, 47,55,59,62,59,55};
    for (int ring = 0; ring <= 1; ++ring) {
        KeyedPlayer::Map m; m.letRing = ring;
        for (int n = 40; n <= 88; ++n) m.sounds.push_back({"n" + std::to_string(n), clip(sr), n, n, n, false, 1.0f});
        KeyedPlayer kp; kp.prepare(sr, block); kp.setOnsetSensitivityDb(-32.0f); kp.setMap(m);
        PitchTrackedCarrier pc; pc.prepare(sr, block);
        std::mt19937 rng(seed); std::uniform_real_distribution<float> u(-1, 1);
        std::vector<float> in; std::vector<Str> strs;
        for (int k = 0; k < static_cast<int>(seq.size()); ++k) {
            Str s; s.dl.resize(static_cast<std::size_t>(std::lround(sr / (440.0 * std::pow(2.0, (seq[k] - 69) / 12.0))))); { const float a = 0.4f * (1.0f - vary * 0.5f * (1.0f + u(rng))); for (auto& v : s.dl) v = u(rng) * a; }
            for (auto& o : strs) if (o.dl.size() == s.dl.size()) o.amp = 0;
            strs.push_back(s); if (strs.size() > 6) strs.erase(strs.begin());
            for (int j = 0; j < gap * sr; ++j) { float x = 0; for (auto& o : strs) x += o.tick(); in.push_back(x); }
        }
        in.resize(in.size() + static_cast<std::size_t>(sr), 0.0f);
        std::vector<float> out(block), scratch(block);
        std::vector<std::vector<int>> startsPerPluck(seq.size()); int lastStarts = 0;
        for (std::size_t i = 0; i + block <= in.size(); i += block) {
            auto st = pc.process(in.data() + i, scratch.data(), block);
            kp.process(in.data() + i, st.midiNote, out.data(), block, st.freqHz);
            if (kp.startCount() != lastStarts) {
                lastStarts = kp.startCount();
                const auto k = static_cast<std::size_t>(static_cast<double>(i) / (gap * sr));
                if (k < seq.size()) startsPerPluck[k].push_back(kp.lastNoteMidi());
            }
        }
        int right = 0, wrongExtra = 0, missed = 0;
        for (std::size_t k = 0; k < seq.size(); ++k) {
            bool ok = false; for (int n : startsPerPluck[k]) { if (n == seq[k]) ok = true; else ++wrongExtra; }
            right += ok; missed += startsPerPluck[k].empty();
        }
        if (ring) for (std::size_t k = 0; k < seq.size(); ++k) { std::printf("  pluck %2zu want %d:", k, seq[k]); for (int n : startsPerPluck[k]) std::printf(" %d", n); std::printf("\n"); }
        std::printf("%-15s right note on %2d/%zu plucks, wrong starts %d, plucks with nothing %d\n",
                    ring ? "Let notes ring:" : "Normal:", right, seq.size(), wrongExtra, missed);
    }
}
