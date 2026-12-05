// Talk slicing on REAL Apple TTS output (tests/fixtures/engine_marks/).
//
// The fixtures were recorded with tools/tts_marker_probe: each sN_<voice>.wav
// is what AVSpeechSynthesizer produced, and the .json holds every marker it
// reported (byteSampleOffset is in bytes; bytesPerFrame converts). For each of
// Todd's three test sentences and three voices, every slice must be exactly
// one typed word, in order, labelled by the mark that made the cut.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "audio/EngineAligner.h"
#include "audio/TTSClip.h"
#include "audio/WordClips.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

using guitar_dsp::audio::EngineAligner;
using guitar_dsp::audio::EngineMark;
using guitar_dsp::audio::WordSegment;

namespace {

struct Recorded {
    std::vector<float> samples;
    double sampleRate = 0.0;
    std::vector<EngineMark> marks;
};

Recorded loadFixture(const std::string& name) {
    Recorded r;
    const juce::File dir(juce::String(GUITAR_DSP_TEST_FIXTURES) + "/engine_marks");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(dir.getChildFile(name + ".wav")));
    REQUIRE(reader != nullptr);
    juce::AudioBuffer<float> buf(1, static_cast<int>(reader->lengthInSamples));
    reader->read(&buf, 0, buf.getNumSamples(), 0, true, false);
    r.samples.assign(buf.getReadPointer(0), buf.getReadPointer(0) + buf.getNumSamples());
    r.sampleRate = reader->sampleRate;

    const auto json = juce::JSON::parse(dir.getChildFile(name + ".json"));
    const int bpf = static_cast<int>(json["bytesPerFrame"]);
    REQUIRE(bpf > 0);
    if (auto* arr = json["markers"].getArray())
        for (const auto& m : *arr) {
            if (m["type"].toString() != "word") continue;
            const auto offset = static_cast<juce::int64>(m["byteSampleOffset"]);
            r.marks.push_back({EngineMark::Kind::Word, m["text"].toString().toStdString(),
                               static_cast<std::size_t>(offset / bpf)});
        }
    return r;
}

std::vector<std::string> wordsOf(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream iss(text);
    for (std::string w; iss >> w;) out.push_back(w);
    return out;
}

double rmsDb(const std::vector<float>& x, std::size_t a, std::size_t b) {
    b = std::min(b, x.size());
    if (a >= b) return -120.0;
    double e = 0.0;
    for (std::size_t i = a; i < b; ++i) e += static_cast<double>(x[i]) * x[i];
    return 10.0 * std::log10(e / static_cast<double>(b - a) + 1e-12);
}

const char* kSentences[] = {
    "hey man are you ok?",
    "this is a sentence with interesting words",
    "do the words start cleanly when you pluck through a typed sentence?",
};

} // namespace

TEST_CASE("Talk slicing: recorded Apple output gives one slice per typed word, in order",
          "[audio][aligner][talk]") {
    const int sentence = GENERATE(1, 2, 3);
    const std::string voice = GENERATE(std::string("default"), std::string("samantha"), std::string("daniel"));
    const std::string text = kSentences[sentence - 1];
    const auto words = wordsOf(text);
    INFO("s" << sentence << "_" << voice << ": " << text);

    const auto rec = loadFixture("s" + std::to_string(sentence) + "_" + voice);
    const auto slices = EngineAligner::slicesFromMarks(rec.samples, rec.sampleRate, rec.marks);

    std::string why;
    CHECK(EngineAligner::marksMatchWords(slices, words, &why));
    INFO(why);
    REQUIRE(slices.size() == words.size());
    for (std::size_t i = 0; i < words.size(); ++i) {
        INFO("slice " << i << " '" << slices[i].word << "'");
        // Label comes from the engine mark and is the typed word.
        CHECK(EngineAligner::normalise(slices[i].word) == EngineAligner::normalise(words[i]));
        // Contiguous, non-empty, no slivers (>= 40 ms; Samantha says "a" in 60 ms).
        CHECK(slices[i].endSample > slices[i].startSample);
        CHECK(static_cast<double>(slices[i].endSample - slices[i].startSample) >= 0.040 * rec.sampleRate);
        if (i > 0) CHECK(slices[i].startSample == slices[i - 1].endSample);
        // The slice has sound in it (not just a pause).
        CHECK(rmsDb(rec.samples, slices[i].startSample, slices[i].endSample) > -40.0);
    }
    CHECK(slices.front().startSample == 0);
    CHECK(slices.back().endSample == rec.samples.size());
}

TEST_CASE("Talk slicing: counts that differ are reported, never relabelled", "[audio][aligner][talk]") {
    const auto rec = loadFixture("s1_default");
    const auto slices = EngineAligner::slicesFromMarks(rec.samples, rec.sampleRate, rec.marks);
    std::string why;
    // One typed word too many ("o k" vs the engine's "ok?").
    CHECK_FALSE(EngineAligner::marksMatchWords(slices, wordsOf("hey man are you o k"), &why));
    CHECK(why.find("engine words") != std::string::npos);
    // Same count, different word.
    CHECK_FALSE(EngineAligner::marksMatchWords(slices, wordsOf("hey man are we ok?"), &why));
    CHECK(why.find("word 4") != std::string::npos);
    // No marks at all -> no slices.
    CHECK(EngineAligner::slicesFromMarks(rec.samples, rec.sampleRate, {}).empty());
}

TEST_CASE("Talk slicing: syllable labels split only at vowel groups", "[audio][aligner][talk]") {
    using V = std::vector<std::string>;
    CHECK(EngineAligner::splitLabel("sentence", 2) == V{"sen", "tence"});
    CHECK(EngineAligner::splitLabel("sentence?", 2) == V{"sen", "tence?"});
    CHECK(EngineAligner::splitLabel("gently", 2) == V{"gen", "tly"});
    CHECK(EngineAligner::splitLabel("interesting", 3).size() == 3);
    // Phoneme weights steer the cuts: espeak "In|t@rEs|tIN"-ish -> in|teres|ting.
    CHECK(EngineAligner::splitLabel("interesting", 3, {2.0, 4.0, 3.0}) == V{"in", "teres", "ting"});
    CHECK(EngineAligner::splitLabel("cleanly", 2, {4.0, 2.0}) == V{"clean", "ly"});
    CHECK(EngineAligner::splitLabel("words", 1) == V{"words"});
    // Not enough vowel groups in the spelling: the word stays whole.
    CHECK(EngineAligner::splitLabel("ok?", 2).empty());
    CHECK(EngineAligner::splitLabel("sentence", 4).empty());
    // Parts always join back into the word.
    for (const char* w : {"interesting", "cleanly", "through", "typed", "sentence"})
        for (int n = 2; n <= 3; ++n) {
            const auto parts = EngineAligner::splitLabel(w, n);
            if (parts.empty()) continue;
            std::string joined;
            for (const auto& p : parts) joined += p;
            CHECK(joined == w);
        }
}

TEST_CASE("Talk slicing: splitWord keeps every cut inside the word", "[audio][aligner][talk]") {
    const auto rec = loadFixture("s2_samantha");
    const auto slices = EngineAligner::slicesFromMarks(rec.samples, rec.sampleRate, rec.marks);
    REQUIRE(slices.size() == 7);
    const auto& sentence = slices[3];
    const auto parts = EngineAligner::splitWord(rec.samples, rec.sampleRate, sentence,
                                                {"sen", "tence"}, {3.0, 4.0});
    REQUIRE(parts.size() == 2);
    CHECK(parts[0].startSample == sentence.startSample);
    CHECK(parts[1].endSample == sentence.endSample);
    CHECK(parts[0].endSample == parts[1].startSample);
    CHECK(parts[0].endSample > sentence.startSample);
    CHECK(parts[0].endSample < sentence.endSample);
    // Every part keeps at least 40 ms, else the word stays whole.
    for (const auto& part : parts)
        CHECK(static_cast<double>(part.endSample - part.startSample) >= 0.040 * rec.sampleRate);
    const auto cleanly = EngineAligner::splitWord(rec.samples, rec.sampleRate, sentence,
                                                  {"sen", "tence"}, {50.0, 1.0});
    for (const auto& part : cleanly)
        CHECK(static_cast<double>(part.endSample - part.startSample) >= 0.040 * rec.sampleRate);
    // Unusable input leaves the word whole.
    CHECK(EngineAligner::splitWord(rec.samples, rec.sampleRate, sentence, {"x"}, {1.0}).size() == 1);
    CHECK(EngineAligner::splitWord(rec.samples, rec.sampleRate, sentence, {"a", "b"}, {1.0}).size() == 1);
}

TEST_CASE("Talk slicing: one word at a time joins clips with exact word slices", "[audio][talk]") {
    using namespace guitar_dsp::audio;
    auto word = [](std::size_t silenceBefore, std::size_t sound, std::size_t silenceAfter) {
        auto c = std::make_shared<TTSClip>();
        c->sampleRate = 48000.0;
        c->samples.assign(silenceBefore, 0.0f);
        for (std::size_t i = 0; i < sound; ++i)
            c->samples.push_back(0.5f * std::sin(2.0f * 3.14159265f * 200.0f * static_cast<float>(i) / 48000.0f));
        c->samples.insert(c->samples.end(), silenceAfter, 0.0f);
        return TTSClipPtr(c);
    };
    const std::vector<TTSClipPtr> clips{word(4800, 9600, 7200), word(2400, 4800, 9600), word(0, 12000, 0)};
    const std::vector<std::string> labels{"hey", "man", "ok?"};
    auto joined = joinWordClips(clips, labels, 48000.0, 40.0);
    REQUIRE(joined != nullptr);
    REQUIRE(joined->words.size() == 3);
    CHECK(joined->syllables.empty());
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(joined->words[i].word == labels[i]);
        if (i > 0) CHECK(joined->words[i].startSample == joined->words[i - 1].endSample);
    }
    CHECK(joined->words.back().endSample == joined->samples.size());
    // Leading silence trimmed (only a short pad left), so the pluck speaks at once.
    CHECK(joined->words[0].endSample - joined->words[0].startSample < 9600 + 3 * 480 + 1920 + 1);
    // A missing word clip fails the whole join.
    CHECK(joinWordClips({clips[0], nullptr}, {"a", "b"}, 48000.0, 40.0) == nullptr);
    CHECK(joinWordClips(clips, {"a"}, 48000.0, 40.0) == nullptr);
}

TEST_CASE("Talk slicing: a cut marked in a fricative never moves past it", "[audio][aligner][talk]") {
    // vowel (200 Hz) | "s" noise from 12000 | stop closure (silence) at 12720 | vowel.
    // The engine marks the word at the noise start. The quietest spot nearby
    // is the closure AFTER the "s"; snapping there would cut the "s" off.
    std::vector<float> x;
    unsigned seed = 1;
    auto noise = [&] { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f; };
    for (int i = 0; i < 12000; ++i) x.push_back(0.5f * std::sin(2.0f * 3.14159265f * 200.0f * static_cast<float>(i) / 48000.0f));
    for (int i = 0; i < 720; ++i) x.push_back(0.05f * noise());
    for (int i = 0; i < 480; ++i) x.push_back(0.0f);
    for (int i = 0; i < 12000; ++i) x.push_back(0.5f * std::sin(2.0f * 3.14159265f * 200.0f * static_cast<float>(i) / 48000.0f));
    const std::vector<EngineMark> marks{{EngineMark::Kind::Word, "words", 0}, {EngineMark::Kind::Word, "start", 12000}};
    const auto slices = EngineAligner::slicesFromMarks(x, 48000.0, marks);
    REQUIRE(slices.size() == 2);
    CHECK(slices[1].startSample <= 12000);
    CHECK(slices[1].startSample >= 12000 - 1200);
}

TEST_CASE("Talk slicing: recorded fricative word starts keep their fricative", "[audio][aligner][talk]") {
    // Samantha marks "start" inside its /s/; the cut must not land after it.
    const auto rec = loadFixture("s3_samantha");
    const auto slices = EngineAligner::slicesFromMarks(rec.samples, rec.sampleRate, rec.marks);
    REQUIRE(slices.size() == 12);
    std::size_t startMark = 0;
    for (const auto& m : rec.marks) if (EngineAligner::normalise(m.text) == "start") startMark = m.sample;
    REQUIRE(startMark > 0);
    CHECK(slices[3].startSample <= startMark);
}
