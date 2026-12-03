// Checks for KeyedPlayer: note -> sound picking, pitch following, guitar pass-through.
#include "audio/KeyedPlayer.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)
using namespace guitar_dsp::audio;
static TTSClipPtr tone(float hz, double sr, double sec) {
    auto c = std::make_shared<TTSClip>(); c->sampleRate = sr;
    for (int i = 0; i < static_cast<int>(sr * sec); ++i) c->samples.push_back(0.5f * std::sin(2 * M_PI * hz * i / sr));
    return c;
}
int main() {
    const double sr = 48000;
    KeyedPlayer::Map m;
    m.sounds.push_back({"Hey", tone(200, sr, 0.3), 40, 40, 40, false, 1.0f});
    m.sounds.push_back({"Woo", tone(300, sr, 0.3), 42, 43, 42, true, 1.0f});
    double rate;
    CHECK(KeyedPlayer::pick(m, 40, rate) == 0 && rate == 1.0);
    CHECK(KeyedPlayer::pick(m, 43, rate) == 1 && std::abs(rate - std::pow(2.0, 1 / 12.0)) < 1e-9);
    CHECK(KeyedPlayer::pick(m, 60, rate) == -1);                 // unmapped -> guitar
    m.unmapped = KeyedPlayer::Unmapped::NearestPitched;
    CHECK(KeyedPlayer::pick(m, 45, rate) == 1 && std::abs(rate - std::pow(2.0, 3 / 12.0)) < 1e-9);
    m.unmapped = KeyedPlayer::Unmapped::NearestAsIs;
    CHECK(KeyedPlayer::pick(m, 38, rate) == 0 && rate == 1.0);
    m.unmapped = KeyedPlayer::Unmapped::Guitar;

    KeyedPlayer p; p.prepare(sr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(m);
    // Silence, then a plucked burst detected as E2 (40): expect "Hey" playing, guitar muted.
    std::vector<float> in(9600, 0.0f), out(9600);
    for (int i = 4800; i < 9600; ++i) in[static_cast<std::size_t>(i)] = 0.4f * std::sin(2 * M_PI * 82.4 * i / sr) * std::exp(-(i - 4800) / 4000.0);
    for (std::size_t i = 0; i < in.size(); i += 256) p.process(in.data() + i, i >= 4800 ? 40 : -1, out.data() + i, std::min<std::size_t>(256, in.size() - i));
    CHECK(p.lastSoundIndex() == 0 && p.lastNoteMidi() == 40);
    double e = 0; for (int i = 9000; i < 9600; ++i) e += out[static_cast<std::size_t>(i)] * out[static_cast<std::size_t>(i)];
    CHECK(e > 1.0);   // the sound is playing
    // Now an unmapped note (C4 = 60): guitar comes through, no sound.
    std::vector<float> in2(9600, 0.0f), out2(9600);
    for (int i = 4800; i < 9600; ++i) in2[static_cast<std::size_t>(i)] = 0.4f * std::sin(2 * M_PI * 261.6 * i / sr) * std::exp(-(i - 4800) / 8000.0);
    for (std::size_t i = 0; i < in2.size(); i += 256) p.process(in2.data() + i, i >= 4800 ? 60 : -1, out2.data() + i, std::min<std::size_t>(256, in2.size() - i));
    CHECK(p.lastSoundIndex() == -1);
    double diff = 0; for (int i = 9200; i < 9600; ++i) diff += std::abs(out2[static_cast<std::size_t>(i)] - in2[static_cast<std::size_t>(i)]);
    CHECK(diff < 1e-3);   // pure guitar (Hey's tail long finished? it faded on the new note)
    std::printf("keyed tests OK\n");
}
