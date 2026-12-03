#pragma once

#include <juce_core/juce_core.h>

#include <optional>
#include <string>
#include <vector>

#include "PackStore.h"

namespace guitar_dsp::app {

// SFZ -> Speak Kit (design doc §22, D22.6).
//
// Reads <control>/<global>/<master>/<group>/<region> with the usual
// inheritance; uses sample, key / lokey / hikey / pitch_keycenter, lovel /
// hivel, seq_position, default_path, note_offset, octave_offset. Keeps one
// layer per key range (the one that covers velocity 100, first round robin),
// so a big multi-layer instrument becomes a light kit. Every sound follows
// pitch from its keycenter; unmapped notes use the nearest sound, pitched.
//
// Licence: looks for a licence/readme file next to the .sfz (or one folder
// up) and records "CC0" when it says CC0 / public domain, else "unknown".
// Unknown means import-only: never bundled, never shared (D22.5).
class SfzImport {
public:
    struct Region {
        std::string sample;      // path as written (resolved later)
        int lo = 0, hi = 127, root = 60;
        int lovel = 1, hivel = 127;
        int seq = 1;
    };

    // Pure parse (testable): regions with inheritance applied.
    static std::vector<Region> parse(const juce::String& text, std::string& defaultPathOut);

    // Pick one region per key range (velocity ~100, first round robin).
    static std::vector<Region> pickLayer(std::vector<Region> regions);

    // "c4" -> 60, "f#3" -> 54, "eb2" -> 39, "60" -> 60. -1 if not a note.
    static int noteNumber(const juce::String& s);

    // Full load: parse, read audio (mono, capped at maxSeconds each), and
    // resample to `sampleRate` (0 keeps each file's own rate).
    static std::optional<Pack> load(const juce::File& sfz, double sampleRate, juce::String& error,
                                    double maxSeconds = 6.0, int maxSounds = 64);

    static std::string detectLicence(const juce::File& sfz);
};

} // namespace guitar_dsp::app
