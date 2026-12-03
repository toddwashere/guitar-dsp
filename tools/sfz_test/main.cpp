// SFZ import: parsing, layer picking, and a real load of generated samples.
#include "app/SfzImport.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)
using namespace guitar_dsp::app;

static void writeSine(const juce::File& f, double hz, double sr, double secs) {
    f.getParentDirectory().createDirectory();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream>(f);
    auto w = wav.createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(sr).withNumChannels(2).withBitsPerSample(16));
    CHECK(w != nullptr);
    juce::AudioBuffer<float> b(2, static_cast<int>(sr * secs));
    for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.5f * std::sin(6.2831853f * static_cast<float>(hz * i / sr)); b.setSample(0, i, v); b.setSample(1, i, v); }
    w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

int main() {
    CHECK(SfzImport::noteNumber("c4") == 60);
    CHECK(SfzImport::noteNumber("C#4") == 61);
    CHECK(SfzImport::noteNumber("eb2") == 39);
    CHECK(SfzImport::noteNumber("b3") == 59);
    CHECK(SfzImport::noteNumber("bb3") == 58);
    CHECK(SfzImport::noteNumber("a-1") == 9);
    CHECK(SfzImport::noteNumber("64") == 64);
    CHECK(SfzImport::noteNumber("x4") == -1);

    const char* text = R"(
// A comment
<control> default_path=samples/ note_offset=0
<global> amp_veltrack=100
<group> lovel=1 hivel=64
<region> sample=soft A2.wav lokey=43 hikey=46 pitch_keycenter=a2
<region> sample=soft C3.wav lokey=47 hikey=50 pitch_keycenter=c3
<group> lovel=65 hivel=127 seq_length=2
<region> sample=loud A2.wav lokey=43 hikey=46 pitch_keycenter=a2 seq_position=1
<region> sample=loud A2 rr2.wav lokey=43 hikey=46 pitch_keycenter=a2 seq_position=2
<region> sample=loud C3.wav lokey=47 hikey=50 pitch_keycenter=c3
<region> sample=hit.wav key=d4
)";
    std::string dp;
    auto regs = SfzImport::parse(text, dp);
    CHECK(dp == "samples/");
    CHECK(regs.size() == 6);
    CHECK(regs[0].sample == "soft A2.wav" && regs[0].lo == 43 && regs[0].hi == 46 && regs[0].root == 45 && regs[0].hivel == 64);
    CHECK(regs[3].seq == 2 && regs[3].lovel == 65);
    CHECK(regs[5].lo == 62 && regs[5].hi == 62 && regs[5].root == 62);
    auto pick = SfzImport::pickLayer(regs);
    CHECK(pick.size() == 3);
    CHECK(pick[0].sample == "loud A2.wav");
    CHECK(pick[1].sample == "loud C3.wav");
    CHECK(pick[2].sample == "hit.wav");

    auto dir = juce::File::createTempFile("sfz"); dir.createDirectory();
    auto sfz = dir.getChildFile("Test Inst.sfz");
    sfz.replaceWithText(text);
    writeSine(dir.getChildFile("samples/loud A2.wav"), 110.0, 44100.0, 1.0);
    writeSine(dir.getChildFile("samples/loud C3.wav"), 130.81, 44100.0, 1.0);
    writeSine(dir.getChildFile("samples/hit.wav"), 293.66, 44100.0, 8.0);
    dir.getChildFile("LICENSE.txt").replaceWithText("This work is dedicated to the public domain under CC0 1.0.");
    juce::String err;
    auto kit = SfzImport::load(sfz, 48000.0, err);
    CHECK(kit.has_value());
    CHECK(kit->mode == Pack::Mode::Kit && kit->sounds.size() == 3 && kit->licence == "CC0" && kit->unmapped == 1);
    CHECK(kit->name == "Test Inst");
    CHECK(kit->sounds[0].root == 45 && kit->sounds[0].followPitch && kit->sounds[0].sampleRate == 48000.0);
    CHECK(std::abs(static_cast<double>(kit->sounds[0].samples->size()) - 48000.0) < 5.0);   // 1 s resampled
    CHECK(std::abs(static_cast<double>(kit->sounds[2].samples->size()) - 6.0 * 48000.0) < 10.0);   // capped at 6 s
    // Missing sample: skipped with a note.
    dir.getChildFile("samples/hit.wav").deleteFile();
    kit = SfzImport::load(sfz, 0.0, err);
    CHECK(kit.has_value() && kit->sounds.size() == 2 && err.contains("1 samples"));
    // Saves as a kit with note-named files.
    PackStore store(dir.getChildFile("kits"));
    CHECK(store.save(*kit));
    juce::ZipFile zip(kit->file);
    CHECK(zip.getEntry("sounds/A2.wav") != nullptr && zip.getEntry("sounds/C3.wav") != nullptr);
    dir.deleteRecursively();
    std::printf("sfz tests OK\n");
}
