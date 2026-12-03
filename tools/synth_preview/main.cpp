// synth_preview: renders GuitarSynth presets over recorded guitar takes so the
// sounds can be judged by ear without building the plugin.
//
//   synth_preview <out-dir> <in.wav> [more.wav ...]
//
// For every input and every built-in preset writes
//   <out-dir>/<preset>__<input>.wav   (60% synth + 40% guitar, the default mix)
// Pure C++: tiny WAV reader/writer, no JUCE.
#include "audio/GuitarSynth.h"
#include "audio/PitchTrackedCarrier.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct Wav { int rate = 48000; std::vector<float> mono; };

bool readWav(const std::string& path, Wav& w) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<char> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return false;
    int fmt = 1, ch = 1, bits = 16; std::size_t pos = 12;
    const char* data = nullptr; std::uint32_t dataLen = 0;
    while (pos + 8 <= d.size()) {
        std::uint32_t len; std::memcpy(&len, d.data() + pos + 4, 4);
        const char* body = d.data() + pos + 8;
        if (!std::memcmp(d.data() + pos, "fmt ", 4)) {
            std::uint16_t f16; std::memcpy(&f16, body, 2); fmt = f16;
            std::memcpy(&f16, body + 2, 2); ch = f16;
            std::uint32_t r; std::memcpy(&r, body + 4, 4); w.rate = static_cast<int>(r);
            std::memcpy(&f16, body + 14, 2); bits = f16;
            if (fmt == 0xFFFE && len >= 26) { std::memcpy(&f16, body + 24, 2); fmt = f16; }
        } else if (!std::memcmp(d.data() + pos, "data", 4)) {
            data = body; dataLen = std::min<std::uint32_t>(len, static_cast<std::uint32_t>(d.size() - pos - 8));
        }
        pos += 8 + len + (len & 1);
    }
    if (!data) return false;
    const int bps = bits / 8;
    const std::size_t frames = dataLen / static_cast<std::size_t>(bps * ch);
    w.mono.assign(frames, 0.0f);
    for (std::size_t i = 0; i < frames; ++i) {
        float acc = 0.0f;
        for (int c = 0; c < ch; ++c) {
            const char* p = data + (i * static_cast<std::size_t>(ch) + static_cast<std::size_t>(c)) * static_cast<std::size_t>(bps);
            float v = 0.0f;
            if (fmt == 3 && bits == 32) { std::memcpy(&v, p, 4); }
            else if (bits == 16) { std::int16_t s; std::memcpy(&s, p, 2); v = s / 32768.0f; }
            else if (bits == 24) { std::int32_t s = (static_cast<unsigned char>(p[0])) | (static_cast<unsigned char>(p[1]) << 8) | (static_cast<signed char>(p[2]) << 16); v = s / 8388608.0f; }
            else if (bits == 32) { std::int32_t s; std::memcpy(&s, p, 4); v = s / 2147483648.0f; }
            acc += v;
        }
        w.mono[i] = acc / static_cast<float>(ch);
    }
    return true;
}

void writeWav(const std::string& path, int rate, const std::vector<float>& x) {
    std::ofstream f(path, std::ios::binary);
    const std::uint32_t dataLen = static_cast<std::uint32_t>(x.size() * 2);
    auto u32 = [&](std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    f.write("RIFF", 4); u32(36 + dataLen); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16); u16(1); u16(1); u32(static_cast<std::uint32_t>(rate));
    u32(static_cast<std::uint32_t>(rate * 2)); u16(2); u16(16);
    f.write("data", 4); u32(dataLen);
    for (float v : x) { const auto s = static_cast<std::int16_t>(std::clamp(v, -1.0f, 1.0f) * 32767.0f); u16(static_cast<std::uint16_t>(s)); }
}

std::string slug(std::string s) {
    for (auto& c : s) if (!std::isalnum(static_cast<unsigned char>(c))) c = '-';
    return s;
}

std::string stem(const std::string& path) {
    auto b = path.find_last_of('/'); std::string n = b == std::string::npos ? path : path.substr(b + 1);
    auto d = n.find_last_of('.'); return d == std::string::npos ? n : n.substr(0, d);
}

} // namespace

int main(int argc, char** argv) {
    using namespace guitar_dsp::audio;
    if (argc < 3) { std::cerr << "usage: synth_preview <out-dir> <in.wav>...\n"; return 2; }
    const std::string outDir = argv[1];
    for (int a = 2; a < argc; ++a) {
        Wav w;
        if (!readWav(argv[a], w)) { std::cerr << "can't read " << argv[a] << "\n"; continue; }
        // Bring quiet phone recordings up to a healthy level (peak -6 dBFS) first.
        float peak = 1e-6f; for (float v : w.mono) peak = std::max(peak, std::fabs(v));
        const float g = 0.5f / peak; for (auto& v : w.mono) v *= g;

        for (const auto& p : GuitarSynth::presets()) {
            PitchTrackedCarrier pitch; pitch.prepare(w.rate, 256);
            GuitarSynth synth; synth.prepare(w.rate, 256); synth.setSettings(p.settings);
            std::vector<float> scratch(256), wet(256), out(w.mono.size());
            for (std::size_t i = 0; i < w.mono.size(); i += 256) {
                const std::size_t n = std::min<std::size_t>(256, w.mono.size() - i);
                const auto st = pitch.process(w.mono.data() + i, scratch.data(), n);
                synth.process(w.mono.data() + i, st.freqHz, wet.data(), n);
                for (std::size_t j = 0; j < n; ++j) out[i + j] = 0.6f * wet[j] + 0.4f * w.mono[i + j];
            }
            const std::string name = outDir + "/" + slug(p.name) + "__" + slug(stem(argv[a])) + ".wav";
            writeWav(name, w.rate, out);
            float op = 0.0f; double rms = 0.0; for (float v : out) { op = std::max(op, std::fabs(v)); rms += v * v; }
            std::cout << name << "  peak " << 20 * std::log10(op + 1e-9) << " dBFS, rms "
                      << 10 * std::log10(rms / std::max<std::size_t>(1, out.size()) + 1e-12) << " dBFS\n";
        }
    }
}
