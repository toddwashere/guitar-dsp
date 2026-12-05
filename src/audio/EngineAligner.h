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

    // Talk slicing: one slice per engine Word mark, labelled with that mark's
    // own text, so the label and the cut always come from the same mark (no
    // way for labels to drift by one). Cuts are snapped like alignWords.
    // Returns empty if the engine gave no word marks.
    static std::vector<WordSegment> slicesFromMarks(const std::vector<float>& samples,
                                                    double sampleRate,
                                                    const std::vector<EngineMark>& marks);

    // True when `slices` (from slicesFromMarks) are exactly the typed `words`:
    // same count, and the same text (normalise) in the same order. Any
    // difference means the caller should fall back rather than relabel.
    // `why` (optional) says what differed, for the log.
    static bool marksMatchWords(const std::vector<WordSegment>& slices,
                                const std::vector<std::string>& words,
                                std::string* why = nullptr);

    // Splits one word segment into labelled parts. `weights` (one per label)
    // set where each cut starts (in proportion); each cut then moves to the
    // quietest point within +-35 % of the smaller part beside it. Cuts never
    // leave the word. Returns {seg} unchanged (word stays whole) if the
    // labels/weights are unusable or any part would be shorter than 40 ms.
    static std::vector<WordSegment> splitWord(const std::vector<float>& samples,
                                              double sampleRate,
                                              const WordSegment& seg,
                                              const std::vector<std::string>& labels,
                                              const std::vector<double>& weights);

    // Splits a written word into n syllable labels at vowel-group boundaries
    // ("sentence", 2 -> "sen", "tence"); the parts join back to the word,
    // punctuation included. With `weights` (one per syllable, e.g. phoneme
    // counts) the cuts aim for those proportions ("interesting", {2,4,3} ->
    // "in", "teres", "ting"); without, an even split. Empty when the spelling
    // has fewer than n vowel groups (the word then stays whole).
    static std::vector<std::string> splitLabel(const std::string& word, int n,
                                               const std::vector<double>& weights = {});

    // Lowercase letters, digits and apostrophes only ("Here." -> "here").
    static std::string normalise(const std::string& word);

    // Index of the quietest 5 ms window centred in [lo, hi). Exposed for tests.
    static std::size_t quietestPoint(const std::vector<float>& samples, double sampleRate,
                                     std::size_t lo, std::size_t hi);

private:
    // Moves each start after the first to the quietest point within the snap
    // window (keeping 10 ms between cuts); the first start becomes 0.
    static void snapStarts(const std::vector<float>& samples, double sampleRate,
                           std::vector<std::size_t>& starts);
};

} // namespace guitar_dsp::audio
