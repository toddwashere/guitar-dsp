// Renders a kit over a plucked-guitar phrase: kit_demo <kit.gspeak> <out.wav> [tone] [wah]
#include "app/PackStore.h"
#include "audio/KeyedPlayer.h"
#include "audio/PitchTrackedCarrier.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <random>
#include <string>
using namespace guitar_dsp;
int main(int argc, char** argv) {
    const double sr = 48000; const int block = 256;
    auto kit = app::PackStore::read(juce::File(juce::String(argv[1])));
    if (!kit) return 1;
    audio::KeyedPlayer::Map m;
    m.unmapped = static_cast<audio::KeyedPlayer::Unmapped>(kit->unmapped);
    m.tone = argc > 3 ? static_cast<float>(atof(argv[3])) : kit->tone;
    m.wah  = argc > 4 ? static_cast<float>(atof(argv[4])) : kit->wah;
    m.glide = kit->glide; m.glideMs = kit->glideMs; m.legato = kit->legato; m.followLevel = kit->followLevel;
    for (auto& k : kit->sounds) {
        auto c = std::make_shared<audio::TTSClip>(); c->sampleRate = k.sampleRate; c->samples = *k.samples;
        m.sounds.push_back({k.name, c, k.lo, k.hi, k.root, k.followPitch, k.gain});
    }
    audio::KeyedPlayer kp; kp.prepare(sr, block); kp.setOnsetSensitivityDb(-32.0f); kp.setMap(m);
    audio::PitchTrackedCarrier pc; pc.prepare(sr, block);
    // A "talking" phrase: note, length (s). Pitches around the trombone/trumpet range.
    const std::pair<int, double> phrase[] = {{57,0.22},{57,0.18},{60,0.35},{58,0.2},{57,0.5},{0,0.25},
        {62,0.18},{62,0.18},{60,0.18},{58,0.4},{60,0.22},{57,0.7},{0,0.3},{59,0.25},{60,0.25},{61,0.25},{62,0.6}};
    std::vector<float> in; std::mt19937 rng(5); std::uniform_real_distribution<float> u(-1, 1);
    for (auto [note, len] : phrase) {
        const int n = static_cast<int>(len * sr);
        if (note == 0) { in.insert(in.end(), n, 0.0f); continue; }
        const int N = static_cast<int>(sr / (440.0 * std::pow(2.0, (note - 69) / 12.0)));
        std::vector<float> dl(N); for (auto& v : dl) v = u(rng) * 0.4f;
        for (int j = 0; j < n; ++j) { auto p = j % N, q = (j + 1) % N; float y = dl[p]; dl[p] = 0.997f * 0.5f * (dl[p] + dl[q]);
            const float rel = j > n - 0.03 * sr ? (n - j) / (0.03f * sr) : 1.0f; in.push_back(y * rel); }
    }
    if (argc > 5 && std::string(argv[5]) == "slide") {
        // Slide guitar: pluck, slide up an octave, hold, slide down, re-pluck, bends.
        in.clear();
        auto seg = [&](double m0, double m1, double dur, bool pluck) {
            static double ph = 0.0; static float amp = 0.0f;
            if (pluck) amp = 0.5f;
            const int n = static_cast<int>(dur * sr);
            for (int j = 0; j < n; ++j) {
                const double mm = m0 + (m1 - m0) * (0.5 - 0.5 * std::cos(M_PI * j / n));
                ph += 2 * M_PI * 440.0 * std::pow(2.0, (mm - 69) / 12.0) / sr;
                float y = 0; for (int h = 1; h <= 6; ++h) y += std::sin(h * ph) / h;
                in.push_back(y * amp); amp *= 0.99995f;
            }
        };
        seg(52, 52, 0.35, true); seg(52, 64, 0.8, false); seg(64, 64, 0.3, false); seg(64, 57, 0.7, false);
        seg(57, 57, 0.25, false); seg(55, 55, 0.3, true); seg(55, 56, 0.15, false); seg(56, 55, 0.15, false);
        seg(55, 56, 0.15, false); seg(56, 55, 0.15, false); seg(55, 67, 0.5, false); seg(67, 67, 0.4, false);
    }
    in.resize(in.size() + sr, 0.0f);
    std::vector<float> out(in.size()), scratch(block);
    for (std::size_t i = 0; i + block <= in.size(); i += block) {
        auto st = pc.process(in.data() + i, scratch.data(), block);
        kp.process(in.data() + i, st.midiNote, out.data() + i, block, st.freqHz);
    }
    float pk = 0; for (float v : out) pk = std::max(pk, std::abs(v)); for (auto& v : out) v *= 0.8f / std::max(pk, 1e-6f);
    juce::WavAudioFormat wav;
    juce::File(juce::String(argv[2])).deleteFile();   // FileOutputStream appends
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream>(juce::File(juce::String(argv[2])));
    auto w = wav.createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(sr).withNumChannels(1).withBitsPerSample(16));
    const float* ch[1] = { out.data() }; w->writeFromFloatArrays(ch, 1, static_cast<int>(out.size()));
    return 0;
}
