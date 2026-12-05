#pragma once
#include <string>
#include <vector>

#include "TTSClip.h"

namespace guitar_dsp::audio {

// Word and syllable cuts from the speech engine's own timing (design doc §24).
//
// Apple's AVSpeechSynthesizer (macOS 14 / iOS 17+) reports where each word
// starts in the audio it produced; Android's TTS and Piper (re-exported
// models) can do the same. That beats finding words from silences after the
// fact (WordAligner), which cuts on short silences inside words and misses
// word joins with no silence at all.
//
// The engine's positions are then nudged to the quietest nearby moment so a
// cut never lands mid-sound. If the engine gave no usable timing, both
// functions return an empty vector and the caller falls back to WordAligner,
// which stays unchanged.
//
// Pure functions, message thread only.
class EngineAligner {
public:
    // How far (ms) a cut may move from the engine's position to reach a quiet spot.
    static constexpr double kSnapWindowMs = 25.0;

    // One segment per entry of `words`, using the Word marks in `marks`.
    // Marks are matched to words by their text (case and punctuation ignored),
    // in order. Returns empty if any word can't be matched.
    static std::vector<WordSegment> alignWords(const std::vector<float>& samples,
                                               double sampleRate,
                                               const std::vector<EngineMark>& marks,
                                               const std::vector<std::string>& words);

    // Splits each word segment into its hyphenated parts ("let-ting" -> 2).
    // Each cut starts at the position in proportion to the parts' letter
    // counts and moves to the quietest point within +-35 % of a part. Words
    // without hyphens stay whole. Returns empty on a size mismatch.
    static std::vector<WordSegment> splitSyllables(const std::vector<float>& samples,
                                                   double sampleRate,
                                                   const std::vector<WordSegment>& words,
                                                   const std::vector<std::string>& hyphenatedWords);

    // Lowercase letters, digits and apostrophes only ("Here." -> "here").
    static std::string normalise(const std::string& word);

    // Index of the quietest 5 ms window centred in [lo, hi). Exposed for tests.
    static std::size_t quietestPoint(const std::vector<float>& samples, double sampleRate,
                                     std::size_t lo, std::size_t hi);
};

} // namespace guitar_dsp::audio
