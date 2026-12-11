// Speak Kits v2 (design doc §24) in KeyedPlayer: sustain loops on held notes,
// release fades with no click, nothing loops on over silence, kits without
// loops unchanged, choke groups, and GM key lookup.
#include <catch2/catch_test_macros.hpp>

#include "audio/KeyedPlayer.h"

#include <algorithm>
#include <cmath>
#include <vector>

using guitar_dsp::audio::KeyedPlayer;
using guitar_dsp::audio::TTSClip;
using guitar_dsp::audio::TTSClipPtr;

namespace {
constexpr double kSr = 48000.0;      // engine rate
constexpr double kClipSr = 44100.0;  // kit files are 44.1 kHz: the player folds the difference into the rate
constexpr float kPi = 3.14159265f;

// 441 Hz at 44.1 kHz = exactly 100 samples per cycle, so a loop on whole
// cycles is seamless, like the builder's crossfaded loops.
TTSClipPtr sustainedClip(double seconds) {
    auto c = std::make_shared<TTSClip>();
    c->sampleRate = kClipSr;
    const int n = static_cast<int>(kClipSr * seconds);
    for (int i = 0; i < n; ++i) {
        const float ph = 2.0f * kPi * static_cast<float>(i) / 100.0f;
        const float attack = std::min(1.0f, static_cast<float>(i) / 2000.0f);
        c->samples.push_back(attack * (0.4f * std::sin(ph) + 0.1f * std::sin(2.0f * ph)));
    }
    return c;
}

TTSClipPtr constantClip(float hz, double seconds, float amp) {
    auto c = std::make_shared<TTSClip>();
    c->sampleRate = kSr;
    for (int i = 0; i < static_cast<int>(kSr * seconds); ++i)
        c->samples.push_back(amp * std::sin(2.0f * kPi * hz * static_cast<float>(i / kSr)));
    return c;
}

KeyedPlayer::Map loopMap(bool hold) {
    KeyedPlayer::Map m;
    KeyedPlayer::Sound s;
    s.name = "Flute"; s.clip = sustainedClip(2.0); s.lo = 60; s.hi = 80; s.root = 69; s.followPitch = true;
    s.loopStart = 22000.0; s.loopEnd = 66100.0;   // whole cycles, ~1 s
    m.sounds.push_back(s);
    m.unmapped = KeyedPlayer::Unmapped::Silent;
    m.sustainHold = hold;
    return m;
}

// A guitar note: pluck at 0.1 s, rings (slow decay) until `muteAt`, then silence.
// The tracker reports A4 (69) while it rings.
struct Run { std::vector<float> in, out; };
Run play(KeyedPlayer::Map m, double seconds, double muteAt) {
    KeyedPlayer p;
    p.prepare(kSr, 256);
    p.setOnsetSensitivityDb(-32.0f);
    p.setMap(std::move(m));
    Run r;
    const auto n = static_cast<std::size_t>(kSr * seconds);
    r.in.assign(n, 0.0f); r.out.assign(n, 0.0f);
    const auto start = static_cast<std::size_t>(kSr * 0.1), stop = static_cast<std::size_t>(kSr * muteAt);
    for (std::size_t i = start; i < std::min(n, stop); ++i) {
        const double t = static_cast<double>(i - start) / kSr;
        r.in[i] = static_cast<float>(0.4 * std::sin(2.0 * M_PI * 440.0 * t) * std::exp(-t / 4.0));
    }
    for (std::size_t i = 0; i < n; i += 256) {
        const auto len = std::min<std::size_t>(256, n - i);
        const int midi = (i >= start && i < stop) ? 69 : -1;
        p.process(r.in.data() + i, midi, r.out.data() + i, len, midi > 0 ? 440.0f : 0.0f);
    }
    return r;
}

double rms(const std::vector<float>& x, double from, double to) {
    const auto a = static_cast<std::size_t>(from * kSr), b = std::min(x.size(), static_cast<std::size_t>(to * kSr));
    double e = 0.0;
    for (auto i = a; i < b; ++i) e += static_cast<double>(x[i]) * x[i];
    return b > a ? std::sqrt(e / static_cast<double>(b - a)) : 0.0;
}

float maxStep(const std::vector<float>& x, double from, double to) {
    const auto a = static_cast<std::size_t>(from * kSr), b = std::min(x.size(), static_cast<std::size_t>(to * kSr));
    float m = 0.0f;
    for (auto i = std::max<std::size_t>(a, 1); i < b; ++i) m = std::max(m, std::abs(x[i] - x[i - 1]));
    return m;
}
} // namespace

TEST_CASE("KeyedPlayer v2: a held note on a looped sound keeps sounding", "[keyed][v2][loop]") {
    const auto r = play(loopMap(true), 6.5, 6.0);
    const double early = rms(r.out, 0.6, 0.9);
    REQUIRE(early > 0.1);
    REQUIRE(rms(r.out, 5.0, 5.1) > 0.8 * early);   // still at full level at 5 s (the clip is 2 s)
    REQUIRE(rms(r.out, 2.5, 2.6) > 0.8 * early);
}

TEST_CASE("KeyedPlayer v2: no click at the loop seam", "[keyed][v2][loop]") {
    const auto r = play(loopMap(true), 6.5, 6.0);
    // The clip's own steepest slope, read at the played rate (44.1k clip at 48k).
    const float clipSlope = (0.4f * 2.0f * kPi / 100.0f + 0.1f * 4.0f * kPi / 100.0f) * static_cast<float>(kClipSr / kSr);
    REQUIRE(maxStep(r.out, 0.5, 5.9) < 1.15f * clipSlope);
}

TEST_CASE("KeyedPlayer v2: muting fades a looping sound smoothly", "[keyed][v2][loop]") {
    const auto r = play(loopMap(true), 6.6, 4.0);
    REQUIRE(rms(r.out, 3.8, 3.95) > 0.1);
    REQUIRE(rms(r.out, 4.4, 6.6) < 1e-4);            // gone soon after the strings stop
    const float clipSlope = (0.4f * 2.0f * kPi / 100.0f + 0.1f * 4.0f * kPi / 100.0f) * static_cast<float>(kClipSr / kSr);
    REQUIRE(maxStep(r.out, 3.95, 4.5) < 1.15f * clipSlope);   // a fade, not a jump
}

TEST_CASE("KeyedPlayer v2: a looping sound never plays on over silence", "[keyed][v2][loop]") {
    // The string dies away on its own (no mute): the loop still ends.
    auto m = loopMap(true);
    KeyedPlayer p; p.prepare(kSr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(m);
    const auto n = static_cast<std::size_t>(kSr * 8.0);
    std::vector<float> in(n, 0.0f), out(n, 0.0f);
    const auto start = static_cast<std::size_t>(kSr * 0.1);
    for (std::size_t i = start; i < n; ++i) {
        const double t = static_cast<double>(i - start) / kSr;
        in[i] = static_cast<float>(0.4 * std::sin(2.0 * M_PI * 440.0 * t) * std::exp(-t / 0.6));   // fast decay
    }
    for (std::size_t i = 0; i < n; i += 256)
        p.process(in.data() + i, i >= start ? 69 : -1, out.data() + i, std::min<std::size_t>(256, n - i), i >= start ? 440.0f : 0.0f);
    REQUIRE(rms(out, 0.5, 0.8) > 0.1);
    REQUIRE(rms(out, 6.0, 8.0) < 1e-5);
}

TEST_CASE("KeyedPlayer v2: kits without hold play exactly as before", "[keyed][v2][loop]") {
    // Same sound, loop points present but the kit isn't a "hold" kit, versus no loop at all.
    auto withLoop = loopMap(false);
    auto noLoop = loopMap(false);
    noLoop.sounds[0].loopStart = noLoop.sounds[0].loopEnd = -1.0;
    const auto a = play(withLoop, 4.0, 3.5);
    const auto b = play(noLoop, 4.0, 3.5);
    REQUIRE(a.out == b.out);
    REQUIRE(rms(a.out, 0.6, 0.9) > 0.1);
    REQUIRE(rms(a.out, 2.6, 3.4) < 1e-6);   // the 2 s clip ended (at 44.1k read at 48k: ~2.18 s)
}

TEST_CASE("KeyedPlayer v2: glide on a looping sound keeps looping", "[keyed][v2][loop]") {
    auto m = loopMap(true);
    m.glide = true;
    KeyedPlayer p; p.prepare(kSr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(m);
    const auto n = static_cast<std::size_t>(kSr * 5.0);
    std::vector<float> in(n, 0.0f), out(n, 0.0f);
    const auto start = static_cast<std::size_t>(kSr * 0.1);
    for (std::size_t i = start; i < n; ++i) {
        const double t = static_cast<double>(i - start) / kSr;
        in[i] = static_cast<float>(0.4 * std::sin(2.0 * M_PI * 440.0 * t) * std::exp(-t / 4.0));
    }
    for (std::size_t i = 0; i < n; i += 256) {
        const double t = static_cast<double>(i) / kSr;
        const float hz = static_cast<float>(440.0 * std::pow(2.0, std::sin(t * 2.0) * 2.0 / 12.0));   // bends ±2 semitones
        p.process(in.data() + i, i >= start ? 69 : -1, out.data() + i, std::min<std::size_t>(256, n - i), i >= start ? hz : 0.0f);
    }
    REQUIRE(rms(out, 4.0, 4.5) > 0.1);
    for (float v : out) REQUIRE(std::isfinite(v));
}

namespace {
// Two drum hits: `first` at 0.1 s, `second` at 0.4 s (guitar notes; the
// tracker reports them). Returns output and when the second sound started.
struct Hits { std::vector<float> out; std::size_t secondAt = 0; };
Hits twoHits(const KeyedPlayer::Map& m, int first, int second, int secondIndex) {
    KeyedPlayer p; p.prepare(kSr, 64); p.setOnsetSensitivityDb(-32.0f); p.setMap(m);
    const auto n = static_cast<std::size_t>(kSr * 0.8);
    std::vector<float> in(n, 0.0f);
    Hits h; h.out.assign(n, 0.0f);
    const auto a = static_cast<std::size_t>(kSr * 0.1), b = static_cast<std::size_t>(kSr * 0.4);
    for (std::size_t i = a; i < n; ++i) {
        const auto s = i >= b ? b : a;
        const double t = static_cast<double>(i - s) / kSr;
        in[i] = static_cast<float>(0.5 * std::sin(2.0 * M_PI * 150.0 * t) * std::exp(-t / 0.03));
    }
    for (std::size_t i = 0; i < n; i += 64) {
        const int midi = i >= b ? second : (i >= a ? first : -1);
        p.process(in.data() + i, midi, h.out.data() + i, std::min<std::size_t>(64, n - i));
        if (h.secondAt == 0 && i >= b && p.lastSoundIndex() == secondIndex) h.secondAt = i + 64;
    }
    return h;
}

KeyedPlayer::Map drumMap() {
    KeyedPlayer::Map m;
    m.unmapped = KeyedPlayer::Unmapped::Silent;
    auto add = [&](const char* name, int note, int gm, TTSClipPtr clip, int group) {
        KeyedPlayer::Sound s; s.name = name; s.clip = std::move(clip); s.lo = s.hi = s.root = note;
        s.followPitch = false; s.gm = gm; s.chokeGroup = group;
        m.sounds.push_back(s);
    };
    add("Open Hi-Hat", 52, 46, constantClip(3000.0f, 1.0, 0.3f), 0);    // rings for a second
    add("Closed Hi-Hat", 50, 42, constantClip(3000.0f, 1.0, 0.0f), 0);  // silent here, so the open hat's tail is all we hear
    add("Bass Drum 1", 40, 36, constantClip(60.0f, 1.0, 0.0f), -1);
    return m;
}
} // namespace

TEST_CASE("KeyedPlayer v2: a closed hi-hat chokes the open one within ~10 ms", "[keyed][v2][choke]") {
    const auto choked = twoHits(drumMap(), 52, 50, 1);
    const auto kicked = twoHits(drumMap(), 52, 40, 2);   // not in the group: the usual 45 ms overlap
    REQUIRE(choked.secondAt > 0);
    REQUIRE(kicked.secondAt > 0);
    auto tail = [](const Hits& h, double fromMs, double toMs) {
        const double t0 = static_cast<double>(h.secondAt) / kSr;
        return rms(h.out, t0 + fromMs / 1000.0, t0 + toMs / 1000.0);
    };
    REQUIRE(tail(choked, -20.0, -5.0) > 0.1);     // the open hat was ringing
    REQUIRE(tail(choked, 12.0, 40.0) < 1e-4);     // ...and is gone 12 ms after the closed hat
    REQUIRE(tail(kicked, 12.0, 30.0) > 0.02);     // a kick lets it fade more slowly
}

TEST_CASE("KeyedPlayer v2: GM key lookup", "[keyed][v2]") {
    const auto m = drumMap();
    REQUIRE(KeyedPlayer::findGm(m, 42) == 1);
    REQUIRE(KeyedPlayer::findGm(m, 46) == 0);
    REQUIRE(KeyedPlayer::findGm(m, 36) == 2);
    REQUIRE(KeyedPlayer::findGm(m, 49) == -1);
    REQUIRE(KeyedPlayer::findGm(m, -1) == -1);
}

TEST_CASE("KeyedPlayer v2: drum kits ring out; choke groups still cut", "[keyed][v2][choke][drums]") {
    auto m = drumMap();
    m.oneShot = true;
    auto tail = [](const Hits& h, double fromMs, double toMs) {
        const double t0 = static_cast<double>(h.secondAt) / kSr;
        return rms(h.out, t0 + fromMs / 1000.0, t0 + toMs / 1000.0);
    };
    // Open hat, then a kick: the hat keeps ringing at full level (not the 45 ms fade).
    const auto kicked = twoHits(m, 52, 40, 2);
    REQUIRE(kicked.secondAt > 0);
    const double before = tail(kicked, -20.0, -5.0);
    REQUIRE(before > 0.1);
    REQUIRE(tail(kicked, 100.0, 150.0) > 0.9 * before);
    // Open hat, then the closed hat: choked within ~10 ms all the same.
    const auto choked = twoHits(m, 52, 50, 1);
    REQUIRE(choked.secondAt > 0);
    REQUIRE(tail(choked, 12.0, 40.0) < 1e-4);
}

TEST_CASE("KeyedPlayer v2: a glide kit ignores a tap's junk high pitch (theremin squeal, G26)", "[keyed][v2][glide]") {
    auto m = loopMap(true);
    m.glide = true;
    auto run = [&](float junkHz) {
        KeyedPlayer p; p.prepare(kSr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(m);
        const auto n = static_cast<std::size_t>(kSr * 2.0);
        std::vector<float> in(n, 0.0f), out(n, 0.0f);
        const auto start = static_cast<std::size_t>(kSr * 0.1);
        for (std::size_t i = start; i < n; ++i) {
            const double t = static_cast<double>(i - start) / kSr;
            in[i] = static_cast<float>(0.4 * std::sin(2.0 * 3.141592653589793 * 440.0 * t) * std::exp(-t / 4.0));
        }
        const auto tapFrom = static_cast<std::size_t>(kSr * 1.0), tapTo = tapFrom + 512;   // ~10 ms of junk
        for (std::size_t i = 0; i < n; i += 256) {
            float hz = i >= start ? 440.0f : 0.0f;
            if (i >= tapFrom && i < tapTo) hz = junkHz;
            p.process(in.data() + i, i >= start ? 69 : -1, out.data() + i, std::min<std::size_t>(256, n - i), hz);
        }
        // Zero crossings in 1.0..1.2 s: the pitch it played right after the tap.
        int zc = 0;
        for (std::size_t i = tapFrom + 1; i < static_cast<std::size_t>(kSr * 1.2); ++i)
            if ((out[i - 1] < 0.0f) != (out[i] < 0.0f)) ++zc;
        return zc;
    };
    const int steady = run(440.0f);
    REQUIRE(steady > 0);
    CHECK(run(3000.0f) <= steady * 1.1);   // above the guitar's range: ignored
    CHECK(run(1200.0f) <= steady * 1.1);   // in range but a brief jump: not believed
}

TEST_CASE("KeyedPlayer: a riff kit plays the riff's next note on every pluck, whatever was played (G26)", "[keyed][riff]") {
    auto m = loopMap(false);
    m.sounds[0].lo = 40; m.sounds[0].hi = 90;
    m.riff = {64, 67, 69};
    KeyedPlayer p; p.prepare(kSr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(m);
    const auto n = static_cast<std::size_t>(kSr * 2.2);
    std::vector<float> in(n, 0.0f), out(n, 0.0f);
    // Four plucks of the same open A string, 0.5 s apart.
    for (int k = 0; k < 4; ++k) {
        const auto s0 = static_cast<std::size_t>(kSr * (0.1 + 0.5 * k));
        for (std::size_t i = s0; i < std::min(n, s0 + static_cast<std::size_t>(kSr * 0.35)); ++i) {
            const double t = static_cast<double>(i - s0) / kSr;
            in[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.141592653589793 * 110.0 * t) * std::exp(-t / 0.1));
        }
    }
    std::vector<int> played;
    int last = p.startCount();
    for (std::size_t i = 0; i < n; i += 256) {
        p.process(in.data() + i, 45, out.data() + i, std::min<std::size_t>(256, n - i), 110.0f);
        if (p.startCount() != last) { last = p.startCount(); played.push_back(p.lastNoteMidi()); }
    }
    REQUIRE(played == std::vector<int>{64, 67, 69, 64});   // the riff, wrapping, not the A played
    CHECK(p.riffStep() == 1);
}

TEST_CASE("KeyedPlayer: several notes ringing at once don't clip (limiter, G26)", "[keyed][limiter]") {
    auto m = loopMap(false);
    m.sounds[0].lo = 40; m.sounds[0].hi = 90; m.sounds[0].gain = 1.0f;
    m.sounds[0].loopStart = 0.0; m.sounds[0].loopEnd = 0.0;   // play out, overlapping
    m.riff = {69, 72, 76, 81, 69, 72, 76, 81};
    m.oneShot = true;   // every note rings out under the next (drum kits, let-ring riffs)
    auto run = [&](const KeyedPlayer::Map& map, float& peak, float& minGain) {
        KeyedPlayer p; p.prepare(kSr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(map);
        const auto n = static_cast<std::size_t>(kSr * 1.5);
        std::vector<float> in(n, 0.0f), out(n, 0.0f);
        for (int k = 0; k < 8; ++k) {   // eight quick plucks: notes stack up
            const auto s0 = static_cast<std::size_t>(kSr * (0.1 + 0.12 * k));
            for (std::size_t i = s0; i < std::min(n, s0 + static_cast<std::size_t>(kSr * 0.1)); ++i) {
                const double t = static_cast<double>(i - s0) / kSr;
                in[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.141592653589793 * 110.0 * t) * std::exp(-t / 0.03));
            }
        }
        peak = 0.0f; minGain = 1.0f;
        for (std::size_t i = 0; i < n; i += 256) {
            p.process(in.data() + i, 45, out.data() + i, std::min<std::size_t>(256, n - i), 110.0f);
            minGain = std::min(minGain, p.limiterGain());
        }
        for (float v : out) peak = std::max(peak, std::abs(v));
    };
    float peak = 0.0f, minGain = 1.0f;
    run(m, peak, minGain);
    CHECK(peak <= 1.0f);
    CHECK(minGain < 0.95f);   // it had to work
    auto one = m; one.riff = {69};
    one.sounds[0].gain = 0.5f;
    float p1 = 0.0f, g1 = 1.0f;
    KeyedPlayer::Map single = one;
    single.riff = {69};
    // One quiet note at a time: the limiter stays out of the way.
    {
        KeyedPlayer p; p.prepare(kSr, 256); p.setOnsetSensitivityDb(-32.0f); p.setMap(single);
        const auto n = static_cast<std::size_t>(kSr * 0.6);
        std::vector<float> in(n, 0.0f), out(n, 0.0f);
        for (std::size_t i = static_cast<std::size_t>(kSr * 0.1); i < static_cast<std::size_t>(kSr * 0.2); ++i)
            in[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.141592653589793 * 110.0 * (static_cast<double>(i) / kSr)));
        for (std::size_t i = 0; i < n; i += 256) {
            p.process(in.data() + i, 45, out.data() + i, std::min<std::size_t>(256, n - i), 110.0f);
            g1 = std::min(g1, p.limiterGain());
        }
        for (float v : out) p1 = std::max(p1, std::abs(v));
    }
    CHECK(p1 > 0.1f);
    CHECK(g1 == 1.0f);
}
