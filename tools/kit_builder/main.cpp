// Builds the bundled starter Speak Kits (design doc §22, D22.6).
//
//   kit_builder <spec.json> <out dir>
//
// spec.json (from scripts/starter_kits/prep.py): a list of kits, each with
// name, author, licence, sourceLicence, sourceUrl, unmapped and sounds [{file,
// name, lo, hi, root, follow, source}], file paths relative to the spec. Audio is read,
// kept mono and written through PackStore::save, so the result is exactly
// what the app writes (sounds/<note>.wav inside the .gspeak).
#include "app/PackStore.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstdio>

using namespace guitar_dsp::app;

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: kit_builder spec.json outdir\n"); return 2; }
    const juce::File specFile = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
    const auto spec = juce::JSON::parse(specFile.loadFileAsString());
    if (!spec.isArray()) { std::printf("bad spec\n"); return 1; }
    juce::WavAudioFormat wav;
    PackStore store(outDir);
    int built = 0;
    for (const auto& k : *spec.getArray()) {
        Pack p;
        p.mode = Pack::Mode::Kit;
        p.name = k["name"].toString().toStdString();
        p.id = Pack::idFromSeed("starter/" + p.name);
        p.author = k["author"].toString().toStdString();
        p.setShippedLicence(k["licence"].toString().toStdString(), k["sourceLicence"].toString().toStdString());
        p.sourceUrl = k["sourceUrl"].toString().toStdString();
        p.unmapped = static_cast<int>(k["unmapped"]);
        p.tone = k.hasProperty("tone") ? static_cast<float>(static_cast<double>(k["tone"])) : 1.0f;
        p.wah  = k.hasProperty("wah")  ? static_cast<float>(static_cast<double>(k["wah"]))  : 0.0f;
        p.glide = k.hasProperty("glide") && static_cast<bool>(k["glide"]);
        p.glideMs = k.hasProperty("glideMs") ? static_cast<float>(static_cast<double>(k["glideMs"])) : 12.0f;
        p.legato = k.hasProperty("legato") && static_cast<bool>(k["legato"]);
        p.followLevel = k.hasProperty("followLevel") && static_cast<bool>(k["followLevel"]);
        p.letRing = k.hasProperty("letRing") && static_cast<bool>(k["letRing"]);
        p.mix = 1.0f;
        p.sensitivityDb = -32.0f;
        // Not builtIn here: PackStore refuses to save those. The app marks
        // kits from assets/kits as built-in when it lists them.
        for (const auto& s : *k["sounds"].getArray()) {
            const auto f = specFile.getParentDirectory().getChildFile(s["file"].toString());
            std::unique_ptr<juce::AudioFormatReader> r(wav.createReaderFor(new juce::FileInputStream(f), true));
            if (r == nullptr) { std::printf("can't read %s\n", f.getFullPathName().toRawUTF8()); return 1; }
            const int len = static_cast<int>(r->lengthInSamples);
            juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len);
            r->read(&buf, 0, len, 0, true, true);
            auto mono = std::make_shared<std::vector<float>>(buf.getReadPointer(0), buf.getReadPointer(0) + len);
            Pack::KitSound ks;
            ks.name = s["name"].toString().toStdString();
            ks.lo = static_cast<int>(s["lo"]); ks.hi = static_cast<int>(s["hi"]); ks.root = static_cast<int>(s["root"]);
            ks.followPitch = static_cast<bool>(s["follow"]);
            ks.gain = s.hasProperty("gain") ? static_cast<float>(static_cast<double>(s["gain"])) : 1.0f;
            ks.sampleRate = r->sampleRate;
            ks.samples = mono;
            ks.source = s["source"].toString().toStdString();
            // Level by loudness (loudest 300 ms window), capped so the peak
            // stays under 0.95; the spec's gain then scales from there.
            {
                const auto& v = *ks.samples;
                const std::size_t w = std::min<std::size_t>(v.size(), static_cast<std::size_t>(0.3 * r->sampleRate));
                double acc = 0.0, best = 0.0; float peak = 0.0f;
                for (std::size_t i = 0; i < v.size(); ++i) {
                    acc += static_cast<double>(v[i]) * v[i];
                    if (i >= w) acc -= static_cast<double>(v[i - w]) * v[i - w];
                    if (i + 1 >= w) best = std::max(best, acc / static_cast<double>(w));
                    peak = std::max(peak, std::abs(v[i]));
                }
                const double loudDb = 10.0 * std::log10(best + 1e-12);
                const double target = k.hasProperty("loudnessDb") ? static_cast<double>(k["loudnessDb"]) : -14.0;
                double g = std::pow(10.0, (target - loudDb) / 20.0);
                g = std::min(g, 0.95 / std::max(1e-6, static_cast<double>(peak)));
                ks.gain = static_cast<float>(g * ks.gain / 0.8);   // spec gains were set around 0.8
            }
            p.sounds.push_back(std::move(ks));
        }
        if (!store.save(p)) { std::printf("save failed: %s\n", p.name.c_str()); return 1; }
        // Read it back as the app would.
        auto back = PackStore::read(p.file);
        if (!back || back->sounds.size() != p.sounds.size()) { std::printf("read-back failed: %s\n", p.name.c_str()); return 1; }
        for (const auto& s : back->sounds)
            if (!s.samples || s.samples->empty()) { std::printf("missing audio in %s\n", p.name.c_str()); return 1; }
        std::printf("%-16s %2d sounds  %6.1f KB  %s\n", p.name.c_str(), static_cast<int>(p.sounds.size()),
                    static_cast<double>(p.file.getSize()) / 1024.0, p.file.getFileName().toRawUTF8());
        ++built;
    }
    std::printf("built %d kits\n", built);
    return 0;
}
