#pragma once
#include <string>
#include <vector>

#include "TTSClip.h"

namespace guitar_dsp::audio {

// "One word at a time" Talk clips: each word was synthesized on its own, so
// the slices are the words exactly, with no alignment at all.
//
// Trims each word's leading/trailing silence (below -40 dB of that word's
// peak, keeping a 10 ms pad), resamples to `sampleRate` if needed, joins
// them with `gapMs` of silence after each word but the last, and fills
// `words` with one slice per word labelled with `labels[i]`. A slice runs
// from its word's start to the next word's start (the gap belongs to the
// word before it). `syllables` stays empty.
//
// Returns nullptr if any clip is missing/empty or the counts differ.
TTSClipPtr joinWordClips(const std::vector<TTSClipPtr>& clips,
                         const std::vector<std::string>& labels,
                         double sampleRate,
                         double gapMs);

} // namespace guitar_dsp::audio
