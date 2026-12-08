#include <catch2/catch_test_macros.hpp>
#include "audio/SungDirectPath.h"
#include "audio/TTSClip.h"
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

using guitar_dsp::audio::SungDirectPath;
using guitar_dsp::audio::TTSClip;

TEST_CASE("SungDirectPath produces non-silent output after an onset",
          "[sung-direct-path]") {
    const double sr = 48000.0;
    SungDirectPath p;
    p.prepare(sr, 256);

    // Build a tiny bank with one grain (0.25 s of a 220 Hz sine).
    // WORLD analysis + pre-render cost scales with grain length; 1 s overran
    // the setup deadline in the sanitizer build on a loaded machine.
    auto c = std::make_shared<TTSClip>();
    c->sampleRate = sr;
    c->samples.assign(static_cast<std::size_t>(sr / 4.0), 0.0f);
    for (int i = 0; i < (int) c->samples.size(); ++i)
        c->samples[(std::size_t) i] = 0.3f * std::sin(2.0 * M_PI * 220.0 * i / sr);
    c->bankKey       = "sung_ah";
    c->anchorPitchHz = 220.0f;
    p.setGrainsForBank({ std::const_pointer_cast<const TTSClip>(c) });

    // setGrainsForBank now runs WORLD analysis + pre-render on a
    // background thread. Wait for it to finish before driving audio
    // through process() (the audio thread emits silence while loading).
    const auto start    = std::chrono::steady_clock::now();
    const auto deadline = start + std::chrono::seconds(60);
    const auto elapsedSecs = [start] {
        return std::chrono::duration<double>(
                   std::chrono::steady_clock::now() - start).count();
    };
    while (p.loadState() != SungDirectPath::LoadState::Ready) {
        if (std::chrono::steady_clock::now() >= deadline)
            FAIL("SungDirectPath pre-render setup timed out after "
                 << elapsedSecs() << " s at " << p.loadProgressPercent()
                 << "% (state " << static_cast<int>(p.loadState()) << ")");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const double setupSecs = elapsedSecs();
    WARN("SungDirectPath setup took " << setupSecs << " s");
    INFO("setup took " << setupSecs << " s");

    // Drain bank-swap, then strike.
    std::vector<float> in(256, 0.0f), out(256, 0.0f);
    p.process(in.data(), 220.0f, out.data(), 256);
    in[0] = 1.0f;
    double energy = 0.0;
    for (int b = 0; b < 20; ++b) {
        p.process(in.data(), 220.0f, out.data(), 256);
        for (float v : out) {
            REQUIRE(! std::isnan(v));
            REQUIRE(! std::isinf(v));
            energy += static_cast<double>(v) * v;
        }
        in[0] = 0.0f;  // single onset
    }
    CHECK(energy > 1e-4);
}
