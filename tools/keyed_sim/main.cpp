// Plucked notes alternating by a half step, through the real pitch tracker and
// KeyedPlayer: which sounds start, and when. (Bug report: B3/C4 back and forth
// on Harmon Trumpet jumped between four sounds.)
#include "audio/KeyedPlayer.h"
#include "audio/PitchTrackedCarrier.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
using namespace guitar_dsp::audio;
static TTSClipPtr tone(double sr) { auto c = std::make_shared<TTSClip>(); c->sampleRate = sr; c->samples.assign(static_cast<std::size_t>(sr * 2), 0.1f); return c; }
int main(int argc, char** argv) {
    const double sr = 48000; const int block = 256;
    const int a = argc > 1 ? std::atoi(argv[1]) : 59, b = argc > 2 ? std::atoi(argv[2]) : 60;
    const double gap = argc > 3 ? std::atof(argv[3]) : 0.35;
    // Trumpet-like map: roots 58 (53-59), 60 (60-61), 63 (62-65), 68 (66-69)
    KeyedPlayer::Map m;
    int roots[4] = {58, 60, 63, 68}, lo[4] = {53, 60, 62, 66}, hi[4] = {59, 61, 65, 69};
    for (int i = 0; i < 4; ++i) m.sounds.push_back({"s" + std::to_string(roots[i]), tone(sr), lo[i], hi[i], roots[i], true, 1.0f});
    KeyedPlayer kp; kp.prepare(sr, block); kp.setOnsetSensitivityDb(-32.0f); kp.setMap(m);
    PitchTrackedCarrier pc; pc.prepare(sr, block);
    // Karplus-Strong plucks, each `gap` seconds, ringing into the next (like real playing).
    const int notes = 12, len = static_cast<int>(sr * (gap * notes + 0.5));
    std::vector<float> in(static_cast<std::size_t>(len), 0.0f);
    std::mt19937 rng(3); std::uniform_real_distribution<float> u(-1, 1);
    for (int k = 0; k < notes; ++k) {
        const int midi = (k % 2) ? b : a; const double hz = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
        const int N = static_cast<int>(sr / hz); std::vector<float> dl(static_cast<std::size_t>(N)); for (auto& v : dl) v = u(rng) * 0.5f;
        const int start = static_cast<int>(k * gap * sr);
        // previous string keeps ringing quietly (left hand lifts: decays fast)
        for (int i = start, j = 0; i < len; ++i, ++j) {
            const std::size_t p = static_cast<std::size_t>(j % N), q = static_cast<std::size_t>((j + 1) % N);
            const float y = dl[p]; dl[p] = 0.996f * 0.5f * (dl[p] + dl[q]);
            const float damp = (i - start) > gap * sr ? std::exp(-((i - start) - gap * sr) / (0.03 * sr)) : 1.0f;
            in[static_cast<std::size_t>(i)] += y * static_cast<float>(damp);
        }
    }
    std::vector<float> scratch(block), out(block);
    int lastNote = -2, lastSound = -2; int started = 0, retuned = 0;
    for (int i = 0; i + block <= len; i += block) {
        const auto st = pc.process(in.data() + i, scratch.data(), block);
        kp.process(in.data() + i, st.midiNote, out.data(), block, st.freqHz);
        if (kp.lastNoteMidi() != lastNote || kp.lastSoundIndex() != lastSound || kp.startCount() != started || kp.retuneCount() != retuned) {
            const bool bend = kp.retuneCount() != retuned; retuned = kp.retuneCount();
            lastNote = kp.lastNoteMidi(); lastSound = kp.lastSoundIndex(); started = kp.startCount();
            const int k = static_cast<int>(i / (gap * sr));
            std::printf("t=%6.3f  pluck %2d (%d)  +%3.0f ms  note %d  sound %s%s\n", i / sr, k, (k % 2) ? b : a,
                        1000.0 * (i - k * gap * sr) / sr, lastNote, lastSound >= 0 ? m.sounds[static_cast<std::size_t>(lastSound)].name.c_str() : "-", bend ? "  (bent)" : "");
        }
    }
}
