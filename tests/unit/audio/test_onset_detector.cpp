#include <catch2/catch_test_macros.hpp>
#include "audio/OnsetDetector.h"

#include <cmath>
#include <vector>

using guitar_dsp::audio::OnsetDetector;

namespace {
void pluck(std::vector<float>& buf, int burstLen, int gapLen, float amp, double sr) {
    const int start = static_cast<int>(buf.size());
    for (int i = 0; i < burstLen; ++i) {
        const float env = amp * std::exp(-i / (0.05f * static_cast<float>(sr)));
        buf.push_back(env * std::sin(2.0f*3.14159265f*220.0f*(start+i)/sr));
    }
    for (int i = 0; i < gapLen; ++i) buf.push_back(0.0f);
}
int countOnsets(OnsetDetector& d, const std::vector<float>& buf) {
    int n = 0;
    for (float x : buf) if (d.processSample(x)) ++n;
    return n;
}
}

TEST_CASE("OnsetDetector: one onset per pluck", "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    std::vector<float> buf;
    for (int k = 0; k < 5; ++k) pluck(buf, 4000, 4000, 0.8f, 48000.0);
    REQUIRE(countOnsets(d, buf) == 5);
}

TEST_CASE("OnsetDetector: sustained note fires once", "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    std::vector<float> buf(48000);
    for (size_t i = 0; i < buf.size(); ++i)
        buf[i] = 0.8f * std::sin(2.0f*3.14159265f*220.0f*i/48000.0f);
    REQUIRE(countOnsets(d, buf) == 1);
}

TEST_CASE("OnsetDetector: silence produces no onsets", "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    std::vector<float> buf(48000, 0.0f);
    REQUIRE(countOnsets(d, buf) == 0);
}

TEST_CASE("OnsetDetector: debounce suppresses a rapid double-hit",
          "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    d.setDebounceMs(80.0f);
    std::vector<float> buf;
    pluck(buf, 400, 100, 0.8f, 48000.0);
    pluck(buf, 400, 4000, 0.8f, 48000.0);
    REQUIRE(countOnsets(d, buf) == 1);
}

TEST_CASE("OnsetDetector: 80 ms default debounce blocks a second pulse at 60 ms",
          "[audio][onset_detector][debounce]") {
    // Pulse #1 amp 0.12 so env decays below rearm threshold (0.02) by ~50 ms
    // (release time 30 ms): 0.12 * exp(-50/30) ~= 0.0227, 0.12 * exp(-60/30)
    // ~= 0.0162 < 0.02. That isolates the debounce window from arm/rearm
    // hysteresis: by 60 ms the detector is armed again.
    //
    // Pulse #2 amp 0.08 is just above attack threshold (0.05) -- it would
    // fire instantly IF debounce were <=60 ms (count==2). At the 80 ms
    // default, the gate is closed at t=60 ms; by the time the gate opens at
    // t=80 ms the pulse has decayed to 0.08 * exp(-20/30) ~= 0.041 < attack,
    // so no late-fire either. count==1 pins the 80 ms default.
    using guitar_dsp::audio::OnsetDetector;
    OnsetDetector det;
    det.prepare(48000.0);

    constexpr int kSamples = 48000 / 5;        // 200 ms
    std::vector<float> buf(kSamples, 0.0f);
    buf[0]    = 0.12f;                          // pulse #1 at t=0 (fires)
    buf[2880] = 0.08f;                          // pulse #2 at t=60 ms

    int onsetCount = 0;
    for (float s : buf)
        if (det.processSample(s)) ++onsetCount;
    REQUIRE(onsetCount == 1);
}

namespace {
// Plucks on one ringing string: each has a loud attack that falls fast
// (~40 ms) to a ring that lasts seconds, and plucks overlap the earlier ring.
std::vector<float> ringingString(const std::vector<int>& startsMs, float amp, int totalMs, double sr) {
    std::vector<float> buf(static_cast<std::size_t>(totalMs * sr / 1000.0), 0.0f);
    for (int ms : startsMs) {
        const auto s0 = static_cast<std::size_t>(ms * sr / 1000.0);
        for (std::size_t i = s0; i < buf.size(); ++i) {
            const float t = static_cast<float>(i - s0) / static_cast<float>(sr);
            const float env = amp * (0.7f * std::exp(-t / 0.04f) + 0.3f * std::exp(-t / 1.5f));
            buf[i] += env * std::sin(2.0f * 3.14159265f * 196.0f * t);
        }
    }
    return buf;
}
}

TEST_CASE("OnsetDetector: re-plucks on a ringing string each fire (G26)", "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    d.setAttackThreshold(std::pow(10.0f, -32.0f / 20.0f));
    d.setRearmThreshold(std::pow(10.0f, -40.0f / 20.0f));
    // Four plucks 300 ms apart; the ring never drops below -40 dB in between.
    const auto buf = ringingString({0, 300, 600, 900}, 0.15f, 1400, 48000.0);
    REQUIRE(countOnsets(d, buf) == 4);
}

TEST_CASE("OnsetDetector: a ringing note that only decays fires once (G26)", "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    const auto buf = ringingString({0}, 0.5f, 3000, 48000.0);
    REQUIRE(countOnsets(d, buf) == 1);
}

TEST_CASE("OnsetDetector: adaptive threshold catches soft playing, never below its floor (G26)",
          "[audio][onset]") {
    std::vector<float> soft;
    for (int k = 0; k < 4; ++k) pluck(soft, 4000, 8000, 0.012f, 48000.0);   // about -38 dBFS
    OnsetDetector fixed;
    fixed.prepare(48000.0);   // default -32 dB: misses these
    REQUIRE(countOnsets(fixed, soft) == 0);

    OnsetDetector adaptive;
    adaptive.prepare(48000.0);
    adaptive.setAdaptive(true, 20.0f, -54.0f);
    std::vector<float> warm;
    pluck(warm, 4000, 8000, 0.05f, 48000.0);   // one firmer pluck sets the recent level (-26 dB)
    warm.insert(warm.end(), soft.begin(), soft.end());
    REQUIRE(countOnsets(adaptive, warm) == 5);

    OnsetDetector noise;
    noise.prepare(48000.0);
    noise.setAdaptive(true, 20.0f, -54.0f);
    std::vector<float> hiss;
    for (int k = 0; k < 4; ++k) pluck(hiss, 4000, 8000, 0.001f, 48000.0);   // -60 dB: under the floor
    REQUIRE(countOnsets(noise, hiss) == 0);
}

TEST_CASE("OnsetDetector: two strings beating (deep, slow swells) fire once (G26 review)", "[audio][onset]") {
    for (const double beatHz : {1.0, 3.0, 6.0}) {   // out-of-tune unison, and a fast tremolo-like swell
        OnsetDetector d;
        d.prepare(48000.0);
        std::vector<float> buf(48000 * 4);
        for (std::size_t i = 0; i < buf.size(); ++i) {
            const double t = static_cast<double>(i) / 48000.0;
            const double decay = std::exp(-t / 3.0);
            buf[i] = static_cast<float>(0.25 * decay * (std::sin(6.283185307179586 * 196.0 * t)
                                                       + 0.9 * std::sin(6.283185307179586 * (196.0 + beatHz) * t)));
        }
        INFO("beat " << beatHz << " Hz");
        REQUIRE(countOnsets(d, buf) == 1);
    }
}

TEST_CASE("OnsetDetector: a low A1 (55 Hz) ringing note fires once (G26 review)", "[audio][onset]") {
    OnsetDetector d;
    d.prepare(48000.0);
    std::vector<float> buf(48000 * 3);
    for (std::size_t i = 0; i < buf.size(); ++i) {
        const double t = static_cast<double>(i) / 48000.0;
        buf[i] = static_cast<float>(0.4 * std::exp(-t / 1.5) * std::sin(6.283185307179586 * 55.0 * t));
    }
    REQUIRE(countOnsets(d, buf) == 1);
}
