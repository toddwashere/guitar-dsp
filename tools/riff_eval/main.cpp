// Runs a real recording through the pitch tracker + KeyedPlayer and prints
// every sound start (time, MIDI note) as CSV, in normal or let-ring mode.
// With a kit, also renders what you'd hear.
//   riff_eval <in.wav> <0|1 let ring> [kit.gspeak out.wav]
#include "app/PackStore.h"
#include "audio/KeyedPlayer.h"
#include "audio/PitchTrackedCarrier.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
using namespace guitar_dsp;
int main(int argc, char** argv) {
    if (argc < 3) return 2;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r(wav.createReaderFor(new juce::FileInputStream(juce::File(juce::String(argv[1]))), true));
    if (!r) { std::printf("can't read\n"); return 1; }
    const int len = static_cast<int>(r->lengthInSamples); const double sr = r->sampleRate;
    juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len); r->read(&buf, 0, len, 0, true, true);
    std::vector<float> in(buf.getReadPointer(0), buf.getReadPointer(0) + len);
    const bool ring = atoi(argv[2]) != 0;
    audio::KeyedPlayer::Map m;
    if (argc > 4) {
        auto kit = app::PackStore::read(juce::File(juce::String(argv[3])));
        if (!kit) return 1;
        m.unmapped = static_cast<audio::KeyedPlayer::Unmapped>(kit->unmapped); m.tone = kit->tone; m.wah = kit->wah;
        for (auto& k : kit->sounds) { auto c = std::make_shared<audio::TTSClip>(); c->sampleRate = k.sampleRate; c->samples = *k.samples;
            m.sounds.push_back({k.name, c, k.lo, k.hi, k.root, k.followPitch, k.gain}); }
    } else {
        for (int n = 28; n <= 96; ++n) { auto c = std::make_shared<audio::TTSClip>(); c->sampleRate = sr; c->samples.assign(static_cast<std::size_t>(sr), 0.05f);
            m.sounds.push_back({"n", c, n, n, n, false, 1.0f}); }
    }
    m.letRing = ring;
    const int block = 256;
    audio::KeyedPlayer kp; kp.prepare(sr, block); kp.setOnsetSensitivityDb(-32.0f); kp.setMap(m);
    audio::PitchTrackedCarrier pc; pc.prepare(sr, block);
    std::vector<float> out(in.size(), 0.0f), scratch(block); int starts = 0;
    for (std::size_t i = 0; i + block <= in.size(); i += block) {
        auto st = pc.process(in.data() + i, scratch.data(), block);
        kp.process(in.data() + i, st.midiNote, out.data() + i, block, st.freqHz);
        if (kp.startCount() != starts) { starts = kp.startCount(); std::printf("%.3f,%d\n", static_cast<double>(i + block) / sr, kp.lastNoteMidi()); }
    }
    if (argc > 4) {
        float pk = 0; for (float v : out) pk = std::max(pk, std::abs(v)); for (auto& v : out) v *= 0.8f / std::max(pk, 1e-6f);
        juce::File o { juce::String(argv[4]) }; o.deleteFile();
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream>(o);
        auto w = wav.createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(sr).withNumChannels(1).withBitsPerSample(16));
        const float* ch[1] = {out.data()}; w->writeFromFloatArrays(ch, 1, static_cast<int>(out.size()));
    }
}
