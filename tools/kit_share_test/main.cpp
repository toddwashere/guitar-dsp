// Stage 0 kit sharing checks (design doc D23.2): opening untrusted .gspeak
// files and the "open document" command line.
//   tools/kit_share_test/main.cpp, built like tools/pack_test.
#include "app/PackStore.h"
#include "app/KitInbox.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdio>

using namespace guitar_dsp::app;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static juce::File writeZip(const juce::File& dest, const std::vector<std::pair<juce::String, juce::MemoryBlock>>& entries) {
    dest.deleteFile();
    juce::ZipFile::Builder b;
    for (const auto& [name, data] : entries)
        b.addEntry(new juce::MemoryInputStream(data, true), 9, name, juce::Time::getCurrentTime());
    juce::FileOutputStream out(dest);
    b.writeToStream(out, nullptr);
    return dest;
}

static juce::MemoryBlock text(const juce::String& s) { return juce::MemoryBlock(s.toRawUTF8(), s.getNumBytesAsUTF8()); }

static juce::MemoryBlock wav(int samples, double sr = 48000.0) {
    juce::MemoryBlock mb;
    {
        auto* mos = new juce::MemoryOutputStream(mb, false);
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w(fmt.createWriterFor(mos, sr, 1, 16, {}, 0));
        juce::AudioBuffer<float> buf(1, samples);
        for (int i = 0; i < samples; ++i) buf.setSample(0, i, 0.3f * std::sin(0.05f * static_cast<float>(i)));
        w->writeFromAudioSampleBuffer(buf, 0, samples);
    }
    return mb;
}

static juce::String manifest(const juce::String& soundsJson, const juce::String& extra = {}) {
    return "{\"pack\":{\"kind\":\"pack\",\"version\":1,\"id\":\"gs_abcdefghijklmnop\",\"name\":\"Test Kit\",\"mode\":\"kit\","
           "\"licence\":\"CC0\"" + extra + ",\"sounds\":[" + soundsJson + "]}}";
}

int main() {
    const auto dir = juce::File::createTempFile("kitshare");
    dir.createDirectory();

    // 1. A normal kit reads, with audio.
    {
        auto f = writeZip(dir.getChildFile("ok.gspeak"), {
            { "manifest.json", text(manifest("{\"name\":\"A\",\"lo\":45,\"hi\":45,\"root\":45,\"file\":\"sounds/A2.wav\"}")) },
            { "sounds/A2.wav", wav(4800) } });
        auto p = PackStore::read(f);
        CHECK(p.has_value());
        if (p) { CHECK(p->sounds.size() == 1); CHECK(p->sounds[0].samples && p->sounds[0].samples->size() == 4800); }
    }
    // 2. Not a zip / no manifest -> rejected.
    {
        auto f = dir.getChildFile("junk.gspeak"); f.replaceWithText("hello");
        CHECK(!PackStore::read(f).has_value());
        auto g = writeZip(dir.getChildFile("nomanifest.gspeak"), { { "readme.txt", text("hi") } });
        CHECK(!PackStore::read(g).has_value());
    }
    // 3. Oversized manifest (zip bomb style: tiny compressed, huge unpacked) -> rejected.
    {
        juce::String big = manifest("", ",\"author\":\"" + juce::String::repeatedString("x", 3 * 1024 * 1024) + "\"");
        auto f = writeZip(dir.getChildFile("bigmanifest.gspeak"), { { "manifest.json", text(big) } });
        CHECK(f.getSize() < 100000);
        CHECK(!PackStore::read(f).has_value());
    }
    // 4. Crazy values are clamped; a missing sound file is skipped, not fatal;
    //    a path outside the zip is just a missing entry.
    {
        auto f = writeZip(dir.getChildFile("values.gspeak"), {
            { "manifest.json", text(manifest(
                "{\"name\":\"B\",\"lo\":-50,\"hi\":900,\"root\":400,\"gain\":1e9,\"file\":\"../../etc/passwd\"}",
                ",\"tone\":7,\"wah\":-3,\"glideMs\":99999")) } });
        auto p = PackStore::read(f);
        CHECK(p.has_value());
        if (p && p->sounds.size() == 1) {
            const auto& s = p->sounds[0];
            CHECK(s.lo >= 0 && s.hi <= 127 && s.root <= 127 && s.lo <= s.hi);
            CHECK(s.gain <= 8.0f);
            CHECK(!s.samples);
            CHECK(p->tone <= 1.0f && p->wah >= 0.0f && p->glideMs <= 2000.0f);
        }
    }
    // 5. Too many sounds -> capped at 256.
    {
        juce::String s;
        for (int i = 0; i < 400; ++i) s << (i ? "," : "") << "{\"name\":\"s" << i << "\",\"lo\":40,\"hi\":40,\"root\":40}";
        auto f = writeZip(dir.getChildFile("many.gspeak"), { { "manifest.json", text(manifest(s)) } });
        auto p = PackStore::read(f, false);
        CHECK(p.has_value());
        if (p) CHECK(p->sounds.size() <= 256);
    }
    // 6. Import into a store gives it a place in My kits.
    {
        PackStore store(dir.getChildFile("store"));
        auto p = store.import(dir.getChildFile("ok.gspeak"));
        CHECK(p.has_value());
        CHECK(store.list(Pack::Mode::Kit).size() == 1);
    }
    // 7. Finder's open-document command line.
    {
        auto a = dir.getChildFile("My Kit.gspeak"); a.replaceWithText("x");
        auto b = dir.getChildFile("other.gspeak"); b.replaceWithText("x");
        auto c = dir.getChildFile("notes.txt"); c.replaceWithText("x");
        KitInbox::takeAll();
        KitInbox::postFromCommandLine("\"" + a.getFullPathName() + "\"");
        auto got = KitInbox::takeAll();
        CHECK(got.size() == 1 && got[0] == a);
        KitInbox::postFromCommandLine(a.getFullPathName());   // unquoted with a space
        got = KitInbox::takeAll();
        CHECK(got.size() == 1 && got[0] == a);
        KitInbox::postFromCommandLine("\"" + a.getFullPathName() + "\" " + b.getFullPathName() + " " + c.getFullPathName());
        got = KitInbox::takeAll();
        CHECK(got.size() == 2);
        KitInbox::post(a); KitInbox::post(a);
        CHECK(KitInbox::takeAll().size() == 1);
        KitInbox::doneWith(a);   // not an Inbox copy: must not be deleted
        CHECK(a.existsAsFile());
    }

    dir.deleteRecursively();
    std::printf(failures ? "%d FAILED\n" : "all kit sharing checks passed\n", failures);
    return failures ? 1 : 0;
}
