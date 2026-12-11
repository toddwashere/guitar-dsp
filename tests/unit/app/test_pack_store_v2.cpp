// Speak Kits v2 (design doc §24): the new manifest fields, loops, GM keys and
// the preview survive save -> read, edits drop what no longer matches, and
// untrusted values are capped.
#include <catch2/catch_test_macros.hpp>

#include "app/PackStore.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>

using guitar_dsp::app::Pack;
using guitar_dsp::app::PackStore;

namespace {
juce::File freshTempDir() {
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                   .getChildFile("guitar_dsp_pack_v2_test").getChildFile(juce::Uuid().toString());
    dir.createDirectory();
    return dir;
}

std::shared_ptr<const std::vector<float>> sine(float hz, double sr, int n) {
    auto v = std::make_shared<std::vector<float>>(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) (*v)[static_cast<std::size_t>(i)] = 0.5f * std::sin(6.2831853f * hz * static_cast<float>(i / sr));
    return v;
}

juce::var parse(const char* json) { return juce::JSON::parse(juce::String(json)); }

// A v2 kit the way the kit builder writes one: 16-bit sounds, a loop, a GM
// key, recordedRoot, kit fields the app doesn't edit, and a preview.
Pack makeV2Kit() {
    Pack k;
    k.name = "V2 Kit";
    k.mode = Pack::Mode::Kit;
    k.unmapped = 3;
    k.extra = parse(R"({"formatVersion":2,"kitType":"drums","category":"Drums / Electronic",
                        "description":"Test kit","credits":"us","tags":["a","b"],"transpose":12,
                        "play":{"sustain":"hold","releaseMs":200,"attackMs":25,
                                "chokeGroups":[[42,44,46],[78,79]]},
                        "gsDrumKit":26,"drumMap":"gm1","layout":"guitar-drums-v1","futureThing":{"x":1}})");
    Pack::KitSound a;
    a.name = "Flute E4"; a.lo = 40; a.hi = 42; a.root = 40; a.recordedRoot = 64;
    a.sampleRate = 44100.0; a.samples = sine(330.0f, 44100.0, 44100); a.bitsPerSample = 16;
    a.loopStart = 11025; a.loopEnd = 33075;
    a.extra = parse(R"({"velocityLayer":1})");
    Pack::KitSound b;
    b.name = "Closed Hi-Hat"; b.lo = 50; b.hi = 50; b.root = 50; b.followPitch = false; b.gm = 42;
    b.sampleRate = 44100.0; b.samples = sine(5000.0f, 44100.0, 4410); b.bitsPerSample = 16;
    Pack::KitSound c = a;   // octave-folded zone: same recording, another range
    c.name = "Flute E4 folded"; c.lo = 43; c.hi = 44; c.root = 52;
    k.sounds = { a, b, c };
    auto mp3 = std::make_shared<juce::MemoryBlock>();
    for (int i = 0; i < 5000; ++i) { const char byte = static_cast<char>(i * 7); mp3->append(&byte, 1); }
    k.preview = mp3; k.previewFile = "preview.mp3"; k.previewSeconds = 12.4;
    return k;
}

int wavBits(const juce::File& kit, const juce::String& entry) {
    juce::ZipFile zip(kit);
    const auto* e = zip.getEntry(entry);
    if (e == nullptr) return -1;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r(wav.createReaderFor(zip.createStreamForEntry(*e), true));
    return r ? static_cast<int>(r->bitsPerSample) : -1;
}

void requireSameV2(const Pack& a, const Pack& b) {
    REQUIRE(b.kitType() == "drums");
    REQUIRE(b.category() == "Drums / Electronic");
    REQUIRE(b.description() == "Test kit");
    REQUIRE(b.sustainHold());
    REQUIRE(b.releaseMs() == 200.0f);
    REQUIRE(b.chokeGroups() == std::vector<std::vector<int>>{ {42, 44, 46}, {78, 79} });
    REQUIRE(b.extra.getProperty("gsDrumKit", 0).operator int() == 26);
    REQUIRE(b.extra.getProperty("layout", "").toString() == "guitar-drums-v1");
    REQUIRE(b.extra.getProperty("tags", {}).size() == 2);
    REQUIRE(b.extra.getProperty("futureThing", {}).getProperty("x", 0).operator int() == 1);
    REQUIRE(b.sounds.size() == a.sounds.size());
    for (std::size_t i = 0; i < a.sounds.size(); ++i) {
        const auto& x = a.sounds[i]; const auto& y = b.sounds[i];
        REQUIRE(y.lo == x.lo); REQUIRE(y.hi == x.hi); REQUIRE(y.root == x.root);
        REQUIRE(y.loopStart == x.loopStart); REQUIRE(y.loopEnd == x.loopEnd);
        REQUIRE(y.gm == x.gm); REQUIRE(y.recordedRoot == x.recordedRoot);
        REQUIRE(y.bitsPerSample == 16);
        REQUIRE(y.samples); REQUIRE(y.samples->size() == x.samples->size());
    }
    REQUIRE(b.sounds[0].extra.getProperty("velocityLayer", 0).operator int() == 1);
    REQUIRE(b.soundForGm(42) == 1);
    REQUIRE(b.soundForGm(36) == -1);
    REQUIRE(b.sounds[0].samples == b.sounds[2].samples);   // folded zones share the recording
    REQUIRE(b.hasPreview());
    REQUIRE(b.preview != nullptr);
    REQUIRE(*b.preview == *a.preview);
    REQUIRE(std::abs(b.previewSeconds - 12.4) < 1e-9);
}
} // namespace

TEST_CASE("Every synth sound, the talk box too, survives save -> read", "[packstore][synth][talkbox]") {
    for (int i = 0; i < guitar_dsp::audio::GuitarSynth::kSoundCount; ++i) {
        Pack p;
        p.mode = Pack::Mode::Synth;
        p.name = "Synth " + std::to_string(i);
        p.synth.sound = static_cast<guitar_dsp::audio::GuitarSynth::Sound>(i);
        p.synth.talk = 0.4f;
        auto back = Pack::fromVar(p.toVar());
        REQUIRE(back);
        CHECK(static_cast<int>(back->synth.sound) == i);
        CHECK(std::abs(back->synth.talk - 0.4f) < 1e-4f);
    }
}

TEST_CASE("Gspeak manifest licence field round-trips and remains optional", "[packstore][manifest][licence]") {
    Pack original;
    original.mode = Pack::Mode::Kit;
    original.name = "Licence test";
    original.licence = "guitar-speech-content-1";
    original.extra = parse(R"({"sourceLicence":"CC BY 4.0"})");
    auto roundTrip = Pack::fromVar(original.toVar());
    REQUIRE(roundTrip);
    REQUIRE(roundTrip->licence == original.licence);
    REQUIRE(roundTrip->extra.getProperty("sourceLicence", "").toString() == "CC BY 4.0");

    Pack without;
    without.mode = Pack::Mode::Kit;
    without.name = "Older kit";
    auto optional = Pack::fromVar(without.toVar());
    REQUIRE(optional);
    REQUIRE(optional->licence.empty());
}

TEST_CASE("kit_builder licence: shipped kits get the canonical licence and keep the source's", "[packstore][licence]") {
    Pack fromNewSpec;   // prep.py today: licence canonical, sourceLicence CC0
    fromNewSpec.setShippedLicence("guitar-speech-content-1", "CC0");
    REQUIRE(fromNewSpec.licence == guitar_dsp::app::kGuitarSpeechContentLicence);
    auto back = Pack::fromVar(fromNewSpec.toVar());
    REQUIRE(back);
    REQUIRE(back->extra.getProperty("sourceLicence", "").toString() == "CC0");

    Pack fromOldSpec;   // older spec: licence CC0, no sourceLicence
    fromOldSpec.setShippedLicence("CC0", "");
    REQUIRE(fromOldSpec.licence == guitar_dsp::app::kGuitarSpeechContentLicence);
    REQUIRE(fromOldSpec.extra.getProperty("sourceLicence", "").toString() == "CC0");
}

TEST_CASE("Saving a built-in kit as your own keeps its licence, so it still can't be shared", "[packstore][licence]") {
    Pack builtIn;
    builtIn.mode = Pack::Mode::Kit;
    builtIn.licence = guitar_dsp::app::kGuitarSpeechContentLicence;
    builtIn.extra = parse(R"({"sourceLicence":"CC0","kitType":"melodic"})");
    Pack copy;   // what stateAsPack() gives: no licence
    copy.mode = Pack::Mode::Kit;
    REQUIRE(Pack::licenceAllowsSharing(copy.licence));
    copy.carryLicenceFrom(builtIn);
    REQUIRE_FALSE(Pack::licenceAllowsSharing(copy.licence));
    REQUIRE(copy.extra.getProperty("sourceLicence", "").toString() == "CC0");
    copy.extra.getDynamicObject()->setProperty("sourceLicence", "x");   // not shared with the original
    REQUIRE(builtIn.extra.getProperty("sourceLicence", "").toString() == "CC0");

    REQUIRE_FALSE(Pack::licenceAllowsSharing("unknown"));
    REQUIRE_FALSE(Pack::licenceAllowsSharing("CC BY-NC 4.0"));
    REQUIRE(Pack::licenceAllowsSharing("CC0"));
}

TEST_CASE("Pack v2: every field and the preview survive save -> read -> save a copy", "[packstore][v2]") {
    auto dir = freshTempDir();
    PackStore store(dir);
    Pack k = makeV2Kit();
    REQUIRE(store.save(k));
    auto back = PackStore::read(k.file);
    REQUIRE(back);
    requireSameV2(k, *back);

    // "Save a copy": a new id and file, same content.
    Pack copy = *back;
    copy.id.clear(); copy.file = juce::File();
    REQUIRE(store.save(copy));
    REQUIRE(copy.name == "V2 Kit 2");
    auto back2 = PackStore::read(copy.file);
    REQUIRE(back2);
    requireSameV2(k, *back2);

    {   // On disk: the shared recording is written once, sounds stay 16-bit, preview stored as is.
        juce::ZipFile zip(copy.file);
        int wavs = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
            if (zip.getEntry(i)->filename.endsWith(".wav")) ++wavs;
        REQUIRE(wavs == 2);
        const auto* pe = zip.getEntry("preview.mp3");
        REQUIRE(pe != nullptr);
        REQUIRE(pe->uncompressedSize == 5000);
        REQUIRE(wavBits(copy.file, "sounds/E2.wav") == 16);
    }
    // Manifest-only read (the Sounds list): knows about the preview without reading it.
    auto meta = PackStore::read(copy.file, false);
    REQUIRE(meta);
    REQUIRE(meta->hasPreview());
    REQUIRE(meta->previewBytes == 5000);
    REQUIRE(meta->preview == nullptr);
    auto bytes = PackStore::readPreview(copy.file);
    REQUIRE(bytes != nullptr);
    REQUIRE(*bytes == *k.preview);
    dir.deleteRecursively();
}

TEST_CASE("Pack v2: rename and import keep the new data", "[packstore][v2]") {
    auto dir = freshTempDir();
    PackStore store(dir);
    Pack k = makeV2Kit();
    REQUIRE(store.save(k));
    auto meta = PackStore::read(k.file);   // with audio, like the editor
    REQUIRE(store.rename(*meta, "Renamed"));
    auto back = PackStore::read(meta->file);
    REQUIRE(back);
    requireSameV2(k, *back);

    auto other = freshTempDir();
    PackStore store2(other);
    auto imported = store2.import(meta->file);
    REQUIRE(imported);
    auto back2 = PackStore::read(imported->file);
    REQUIRE(back2);
    requireSameV2(k, *back2);
    dir.deleteRecursively(); other.deleteRecursively();
}

TEST_CASE("Pack v2: edited sounds drop the preview; replaced recordings drop their loop", "[packstore][v2]") {
    auto dir = freshTempDir();
    PackStore store(dir);
    Pack k = makeV2Kit();
    REQUIRE(store.save(k));

    auto mapped = PackStore::read(k.file);
    REQUIRE(mapped);
    mapped->sounds[1].lo = mapped->sounds[1].hi = 52;   // hi-hat moved to another note
    REQUIRE(store.save(*mapped));
    auto b1 = PackStore::read(mapped->file);
    REQUIRE(b1);
    REQUIRE_FALSE(b1->hasPreview());
    REQUIRE(b1->sounds[0].hasLoop());                    // loops untouched by a mapping edit
    REQUIRE(b1->extra.getProperty("kitType", "").toString() == "drums");

    Pack k2 = makeV2Kit();   // a fresh file (the edit above changed k's)
    REQUIRE(store.save(k2));
    auto replaced = PackStore::read(k2.file);
    REQUIRE(replaced);
    REQUIRE(store.save(*replaced));                      // untouched: preview kept
    REQUIRE(PackStore::read(replaced->file)->hasPreview());
    replaced->sounds[0].samples = sine(330.0f, 44100.0, 20000);   // re-recorded
    REQUIRE(store.save(*replaced));
    auto b2 = PackStore::read(replaced->file);
    REQUIRE(b2);
    REQUIRE_FALSE(b2->sounds[0].hasLoop());
    REQUIRE(b2->sounds[2].hasLoop());                    // the zone still on the old recording keeps it
    REQUIRE_FALSE(b2->hasPreview());
    dir.deleteRecursively();
}

TEST_CASE("Pack v2: older kits are written exactly as before", "[packstore][v2]") {
    Pack k;
    k.name = "Old"; k.mode = Pack::Mode::Kit;
    Pack::KitSound s; s.name = "hey"; s.samples = sine(200.0f, 48000.0, 4800);
    k.sounds.push_back(s);
    const auto json = juce::JSON::toString(k.toVar(), true);
    for (auto* key : { "loopStart", "loopEnd", "\"gm\"", "recordedRoot", "preview", "kitType", "play" })
        REQUIRE_FALSE(json.contains(key));
    REQUIRE_FALSE(k.sustainHold());
    REQUIRE(k.kitType().empty());
    REQUIRE(k.chokeGroups().empty());
    REQUIRE(k.releaseMs() == 150.0f);
}

TEST_CASE("Pack v2: untrusted loop points, GM keys and previews are capped", "[packstore][v2]") {
    auto dir = freshTempDir();
    // Hand-written kit: one loop past the end, one reversed, one fine; bad gm;
    // a preview claiming 45 s, then one with a path in its name.
    juce::WavAudioFormat wav;
    juce::MemoryBlock wavBytes;
    {
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream>(wavBytes, false);
        auto w = wav.createWriterFor(out, juce::AudioFormatWriterOptions{}.withSampleRate(44100.0).withNumChannels(1).withBitsPerSample(16));
        REQUIRE(w != nullptr);
        auto s = sine(440.0f, 44100.0, 1000);
        const float* ch[1] = { s->data() };
        w->writeFromFloatArrays(ch, 1, 1000);
    }
    auto writeKit = [&](const juce::File& f, const juce::String& previewJson) {
        const juce::String manifest = R"({"version":1,"kind":"pack","pack":{"id":"gs_AAAAAAAAAAAAAAAA","name":"Bad","mode":"kit",
            "sounds":[{"name":"a","lo":40,"hi":40,"root":40,"file":"sounds/a.wav","loopStart":100,"loopEnd":5000,"gm":300},
                      {"name":"b","lo":41,"hi":41,"root":41,"file":"sounds/a.wav","loopStart":800,"loopEnd":200,"gm":"x"},
                      {"name":"c","lo":42,"hi":42,"root":42,"file":"sounds/a.wav","loopStart":100,"loopEnd":900,"gm":42}],
            "preview":)" + previewJson + "}}";
        juce::ZipFile::Builder zb;
        zb.addEntry(new juce::MemoryInputStream(manifest.toRawUTF8(), manifest.getNumBytesAsUTF8(), true), 9, "manifest.json", {});
        zb.addEntry(new juce::MemoryInputStream(wavBytes, true), 0, "sounds/a.wav", {});
        zb.addEntry(new juce::MemoryInputStream("ID3fake", 7, true), 0, "preview.mp3", {});
        juce::FileOutputStream os(f);
        REQUIRE(zb.writeToStream(os, nullptr));
    };
    auto f1 = dir.getChildFile("long.gspeak");
    writeKit(f1, R"({"file":"preview.mp3","seconds":45,"format":"mp3"})");
    auto p = PackStore::read(f1);
    REQUIRE(p);
    REQUIRE_FALSE(p->sounds[0].hasLoop());   // past the end
    REQUIRE_FALSE(p->sounds[1].hasLoop());   // reversed
    REQUIRE(p->sounds[2].hasLoop());
    REQUIRE(p->sounds[0].gm == -1);
    REQUIRE(p->sounds[1].gm == -1);
    REQUIRE(p->sounds[2].gm == 42);
    REQUIRE_FALSE(p->hasPreview());          // over 30 s
    REQUIRE(PackStore::readPreview(f1) == nullptr);

    auto f2 = dir.getChildFile("path.gspeak");
    writeKit(f2, R"({"file":"../preview.mp3","seconds":5,"format":"mp3"})");
    REQUIRE_FALSE(PackStore::read(f2)->hasPreview());

    auto f3 = dir.getChildFile("ok.gspeak");
    writeKit(f3, R"({"file":"preview.mp3","seconds":5,"format":"mp3"})");
    auto ok = PackStore::read(f3);
    REQUIRE(ok->hasPreview());
    REQUIRE(ok->preview->getSize() == 7);
    dir.deleteRecursively();
}

TEST_CASE("Pack v2: a real kit from the builder saves as a copy without growing", "[packstore][v2][kits]") {
    const auto flute = juce::File(GUITAR_DSP_TEST_FIXTURES).getParentDirectory().getParentDirectory()
                           .getChildFile("assets/kits/Instruments/Flute.gspeak");
    if (!flute.existsAsFile()) SKIP("assets/kits/Instruments not unzipped (kits are bundled locally, not in git)");
    auto dir = freshTempDir();
    PackStore store(dir);
    auto k = PackStore::read(flute);
    REQUIRE(k);
    REQUIRE(k->sustainHold());
    REQUIRE(k->hasPreview());
    REQUIRE(k->sounds[0].hasLoop());
    Pack copy = *k; copy.id.clear(); copy.file = juce::File();
    REQUIRE(store.save(copy));
    auto back = PackStore::read(copy.file);
    REQUIRE(back);
    REQUIRE(back->sounds.size() == k->sounds.size());
    for (std::size_t i = 0; i < k->sounds.size(); ++i) {
        REQUIRE(back->sounds[i].loopStart == k->sounds[i].loopStart);
        REQUIRE(back->sounds[i].loopEnd == k->sounds[i].loopEnd);
        REQUIRE(back->sounds[i].recordedRoot == k->sounds[i].recordedRoot);
        REQUIRE(back->sounds[i].root == k->sounds[i].root);
    }
    REQUIRE(*back->preview == *k->preview);
    REQUIRE(back->extra.getProperty("gmProgram", 0).operator int() == 74);
    // Same 16-bit audio (the zip may compress a little differently).
    REQUIRE(copy.file.getSize() < flute.getSize() * 11 / 10);
    dir.deleteRecursively();
}

TEST_CASE("Pack v2: a kit's preview.mp3 decodes to the engine rate", "[packstore][v2][kits][preview]") {
    const auto kit = juce::File(GUITAR_DSP_TEST_FIXTURES).getParentDirectory().getParentDirectory()
                         .getChildFile("assets/kits/Drums/Acoustic Studio Kit.gspeak");
    if (!kit.existsAsFile()) SKIP("assets/kits/Drums not unzipped (kits are bundled locally, not in git)");
    auto meta = PackStore::read(kit, false);
    REQUIRE(meta);
    REQUIRE(meta->hasPreview());
    auto bytes = PackStore::readPreview(kit);
    REQUIRE(bytes != nullptr);
    for (double rate : { 48000.0, 44100.0 }) {
        auto pcm = PackStore::decodePreview(*bytes, rate);
        REQUIRE(pcm != nullptr);
        const double secs = static_cast<double>(pcm->size()) / rate;
        REQUIRE(std::abs(secs - meta->previewSeconds) < 0.3);
        float peak = 0.0f;
        for (float v : *pcm) peak = std::max(peak, std::abs(v));
        REQUIRE(peak > 0.1f);
        REQUIRE(peak <= 1.01f);
    }
    REQUIRE(PackStore::decodePreview(juce::MemoryBlock("not audio", 9), 48000.0) == nullptr);
}
