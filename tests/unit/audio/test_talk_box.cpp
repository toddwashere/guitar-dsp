// G12a vowel talk box: GuitarSynth's TalkBox sound.
#include <catch2/catch_test_macros.hpp>
#include <juce_dsp/juce_dsp.h>

#include "audio/GuitarSynth.h"

#include <algorithm>
#include <cmath>
#include <vector>

using guitar_dsp::audio::GuitarSynth;

namespace {
constexpr double kSr = 48000.0;

void talkBox(GuitarSynth& g) {
    g.prepare(kSr, 512);
    GuitarSynth::Settings s;
    s.sound = GuitarSynth::Sound::TalkBox;
    s.tone = 1.0f; s.drive = 0.0f; s.glide = 0.0f; s.space = 0.0f; s.wah = 0.0f; s.talk = 0.9f; s.sub = 0.0f;
    g.setSettings(s);
}

std::vector<float> noise(std::size_t n, float level) {
    std::vector<float> b(n);
    unsigned s = 0x12345u;
    for (auto& v : b) { s = s * 1664525u + 1013904223u; v = level * ((static_cast<float>(s >> 9) / 8388608.0f) - 1.0f); }
    return b;
}

std::vector<float> run(GuitarSynth& g, const std::vector<float>& in) {
    std::vector<float> out(in.size());
    for (std::size_t i = 0; i < in.size(); i += 512) {
        const auto n = std::min<std::size_t>(512, in.size() - i);
        g.process(in.data() + i, 0.0f, out.data() + i, n);
    }
    return out;
}

// Welch power spectrum (Hann, 8192-point), lightly smoothed.
std::vector<float> spectrum(const std::vector<float>& x) {
    constexpr int order = 13, n = 1 << order;
    juce::dsp::FFT fft(order);
    std::vector<float> acc(n / 2, 0.0f), buf(2 * n);
    int frames = 0;
    for (std::size_t start = 0; start + n <= x.size(); start += n / 2, ++frames) {
        std::fill(buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i)
            buf[static_cast<std::size_t>(i)] = x[start + static_cast<std::size_t>(i)]
                * 0.5f * (1.0f - std::cos(2.0f * 3.14159265f * static_cast<float>(i) / (n - 1)));
        fft.performFrequencyOnlyForwardTransform(buf.data());
        for (int k = 0; k < n / 2; ++k) acc[static_cast<std::size_t>(k)] += buf[static_cast<std::size_t>(k)] * buf[static_cast<std::size_t>(k)];
    }
    std::vector<float> sm(acc.size(), 0.0f);
    for (std::size_t k = 4; k + 4 < acc.size(); ++k)
        for (int d = -4; d <= 4; ++d) sm[k] += acc[static_cast<std::size_t>(static_cast<int>(k) + d)];
    return sm;
}

float peakHz(const std::vector<float>& spec, float lo, float hi) {
    const double binHz = kSr / 8192.0;
    std::size_t best = 0;
    for (auto k = static_cast<std::size_t>(lo / binHz); k <= static_cast<std::size_t>(hi / binHz); ++k)
        if (best == 0 || spec[k] > spec[best]) best = k;
    return static_cast<float>(best * binHz);
}
} // namespace

TEST_CASE("Talk box: each anchor vowel puts its formants where they belong", "[talkbox][g12a]") {
    const float pos[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    const char* names[5] = {"EE", "EH", "AH", "OH", "OO"};
    for (int v = 0; v < 5; ++v) {
        GuitarSynth g; talkBox(g);
        g.setMouthManual(true);
        g.setMouth(pos[v], 1.0f);
        g.reset();   // start the smoothed mouth at the target
        const auto out = run(g, noise(static_cast<std::size_t>(kSr * 3), 0.3f));
        const std::vector<float> tail(out.begin() + static_cast<long>(kSr / 2), out.end());
        const auto spec = spectrum(tail);
        const auto want = GuitarSynth::vowelAt(pos[v]);
        const float f1 = peakHz(spec, want.f1 * 0.75f, want.f1 * 1.25f);
        const float f2 = peakHz(spec, want.f2 * 0.8f, want.f2 * 1.2f);
        INFO(names[v] << ": F1 " << f1 << " (want " << want.f1 << "), F2 " << f2 << " (want " << want.f2 << ")");
        CHECK(std::abs(f1 - want.f1) <= want.f1 * 0.10f);
        CHECK(std::abs(f2 - want.f2) <= want.f2 * 0.10f);
    }
}

TEST_CASE("Talk box: the vowel table is the textbook one, and EE and OO really differ", "[talkbox][g12a]") {
    auto near = [](float a, float b) { return std::abs(a - b) <= b * 0.02f; };
    CHECK(near(GuitarSynth::vowelAt(0.0f).f1, 270.0f));  CHECK(near(GuitarSynth::vowelAt(0.0f).f2, 2300.0f));
    CHECK(near(GuitarSynth::vowelAt(0.5f).f1, 700.0f));  CHECK(near(GuitarSynth::vowelAt(0.5f).f2, 1220.0f));
    CHECK(near(GuitarSynth::vowelAt(1.0f).f1, 300.0f));  CHECK(near(GuitarSynth::vowelAt(1.0f).f2, 870.0f));
    // Measured, not from the table: EE's second peak sits far above OO's.
    float f2[2] {};
    for (int k = 0; k < 2; ++k) {
        GuitarSynth g; talkBox(g);
        g.setMouthManual(true); g.setMouth(k == 0 ? 0.0f : 1.0f, 1.0f); g.reset();
        const auto out = run(g, noise(static_cast<std::size_t>(kSr * 2), 0.3f));
        f2[k] = peakHz(spectrum(out), 650.0f, 2800.0f);
    }
    CHECK(f2[0] > 2000.0f);
    CHECK(f2[1] < 1100.0f);
}

TEST_CASE("Talk box: silence in, silence out; a closed mouth is quieter", "[talkbox][g12a]") {
    GuitarSynth g; talkBox(g);
    g.setMouthManual(true); g.setMouth(0.5f, 1.0f); g.reset();
    std::vector<float> zeros(static_cast<std::size_t>(kSr), 0.0f);
    for (float v : run(g, zeros)) REQUIRE(std::abs(v) < 1e-6f);
    auto rms = [](const std::vector<float>& x) { double s = 0; for (float v : x) s += v * v; return std::sqrt(s / x.size()); };
    GuitarSynth open; talkBox(open); open.setMouthManual(true); open.setMouth(0.5f, 1.0f); open.reset();
    GuitarSynth shut; talkBox(shut); shut.setMouthManual(true); shut.setMouth(0.5f, 0.0f); shut.reset();
    const auto in = noise(static_cast<std::size_t>(kSr), 0.3f);
    CHECK(rms(run(shut, in)) < 0.6 * rms(run(open, in)));
}

TEST_CASE("Talk box: the mouth glides to a new spot instead of jumping", "[talkbox][g12a]") {
    GuitarSynth g; talkBox(g);
    g.setMouthManual(true);
    g.setMouth(0.0f, 0.0f);
    g.reset();
    std::vector<float> in(64, 0.1f), out(64);
    g.process(in.data(), 0.0f, out.data(), in.size());
    g.setMouth(1.0f, 1.0f);   // a jump across the whole pad
    g.process(in.data(), 0.0f, out.data(), in.size());
    CHECK(g.mouthVowelNow() < 0.15f);    // ~1.3 ms in: still near where it was
    CHECK(g.mouthOpenNow() < 0.15f);
    std::vector<float> longer(static_cast<std::size_t>(kSr * 0.3), 0.1f), o2(longer.size());
    g.process(longer.data(), 0.0f, o2.data(), longer.size());
    CHECK(g.mouthVowelNow() > 0.95f);    // and there within 300 ms
    CHECK(g.mouthOpenNow() > 0.95f);
}

TEST_CASE("Talk box: fast pad sweeps stay finite", "[talkbox][g12a]") {
    GuitarSynth g; talkBox(g);
    g.setMouthManual(true);
    const auto in = noise(static_cast<std::size_t>(kSr * 2), 0.8f);
    std::vector<float> out(in.size());
    for (std::size_t i = 0; i < in.size(); i += 256) {
        const float t = static_cast<float>(i) / 256.0f;
        g.setMouth(0.5f + 0.5f * std::sin(t * 0.7f), 0.5f + 0.5f * std::cos(t * 1.3f));
        g.process(in.data() + i, 0.0f, out.data() + i, std::min<std::size_t>(256, in.size() - i));
    }
    for (float v : out) REQUIRE(std::isfinite(v));   // (the output tanh already bounds it)
}

TEST_CASE("Talk box auto: picking opens the mouth", "[talkbox][g12a]") {
    GuitarSynth g; talkBox(g);
    g.setMouthManual(false);
    // A pluck: loud, then decaying to quiet.
    std::vector<float> in(static_cast<std::size_t>(kSr * 1.5)), out(in.size());
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = 0.6f * std::exp(-static_cast<float>(i) / static_cast<float>(kSr * 0.25)) * std::sin(2.0f * 3.14159265f * 196.0f * static_cast<float>(i) / static_cast<float>(kSr));
    g.process(in.data(), 0.0f, out.data(), 2400);   // 50 ms in: the bloom
    const float openAtBloom = g.mouthOpenNow();
    g.process(in.data() + 2400, 0.0f, out.data() + 2400, in.size() - 2400);
    CHECK(openAtBloom > 0.6f);
    CHECK(g.mouthOpenNow() < openAtBloom);
}
