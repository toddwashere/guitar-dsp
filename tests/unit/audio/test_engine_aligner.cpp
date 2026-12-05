#include <catch2/catch_test_macros.hpp>
#include "audio/EngineAligner.h"
#include "audio/TTSClip.h"

#include <cmath>
#include <string>
#include <vector>

using guitar_dsp::audio::EngineAligner;
using guitar_dsp::audio::EngineMark;

namespace {
constexpr double kSr = 48000.0;

// Three "words" of tone with NO silence between them (connected speech),
// but a short dip in level exactly at each true word start.
std::vector<float> joinedWords(const std::vector<int>& lens, int dipLen) {
    std::vector<float> b;
    for (std::size_t w = 0; w < lens.size(); ++w)
        for (int i = 0; i < lens[w]; ++i) {
            const float amp = (w > 0 && i < dipLen) ? 0.02f : 0.6f;
            b.push_back(amp * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(b.size()) / 48000.0f));
        }
    return b;
}

EngineMark word(const char* t, std::size_t s) { return { EngineMark::Kind::Word, t, s }; }
}

TEST_CASE("EngineAligner: uses engine word marks and snaps to the dip", "[audio][aligner]") {
    // Words start at 0, 12000, 24000; engine reports 12600 and 23400 (12 ms off).
    auto samples = joinedWords({12000, 12000, 12000}, 480);
    std::vector<EngineMark> marks{ word("Hello", 0), word("there,", 12600), word("friend.", 23400) };
    auto segs = EngineAligner::alignWords(samples, kSr, marks, {"hello", "there", "friend"});
    REQUIRE(segs.size() == 3);
    CHECK(segs[0].startSample == 0);
    // Snapped into the 10 ms dip that starts at the true boundary.
    CHECK(segs[1].startSample >= 12000);
    CHECK(segs[1].startSample < 12480);
    CHECK(segs[2].startSample >= 24000);
    CHECK(segs[2].startSample < 24480);
    CHECK(segs[2].endSample == samples.size());
}

TEST_CASE("EngineAligner: returns empty when the engine gave no word timing", "[audio][aligner]") {
    auto samples = joinedWords({12000, 12000}, 480);
    CHECK(EngineAligner::alignWords(samples, kSr, {}, {"a", "b"}).empty());
    std::vector<EngineMark> wrong{ word("cat", 0), word("dog", 12000) };
    CHECK(EngineAligner::alignWords(samples, kSr, wrong, {"bird", "fish"}).empty());
}

TEST_CASE("EngineAligner: skips an extra engine token", "[audio][aligner]") {
    auto samples = joinedWords({12000, 12000, 12000}, 480);
    std::vector<EngineMark> marks{ word("I", 0), word("uh", 6000), word("can", 12000), word("talk", 24000) };
    auto segs = EngineAligner::alignWords(samples, kSr, marks, {"I", "can", "talk"});
    REQUIRE(segs.size() == 3);
    CHECK(segs[1].startSample >= 11000);
}

TEST_CASE("EngineAligner: splits hyphenated words at the quiet point", "[audio][aligner]") {
    // "let-ting": dip at 9000 of a 20000-sample word.
    std::vector<float> s(20000);
    for (std::size_t i = 0; i < s.size(); ++i)
        s[i] = ((i >= 9000 && i < 9500) ? 0.01f : 0.6f) * std::sin(2.0f * 3.14159265f * 200.0f * i / 48000.0f);
    std::vector<guitar_dsp::audio::WordSegment> words{ {"letting", 0, 20000} };
    auto syl = EngineAligner::splitSyllables(s, kSr, words, {"let-ting"});
    REQUIRE(syl.size() == 2);
    CHECK(syl[0].word == "let");
    CHECK(syl[1].startSample >= 9000);
    CHECK(syl[1].startSample < 9500);
    CHECK(syl[1].endSample == 20000);
}

TEST_CASE("EngineAligner: normalise ignores case and punctuation", "[audio][aligner]") {
    CHECK(EngineAligner::normalise("Here.") == "here");
    CHECK(EngineAligner::normalise("I\xE2\x80\x99m") == "i'm");
}
