#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/GuitarSynth.h"

namespace guitar_dsp::app {

// A saved sound ("pack"): design doc §21 (D21.6, D21.12–15, D21.27).
// One .gspeak file per pack. Today packs hold settings only:
//   Sing  = which built-in voice + vowels on/off + mix + sensitivity
//   Talk  = the words + mix + sensitivity (the phrase is re-made on load)
//   Synth = synth settings + mix + sensitivity
// Packs with their own audio (recorded voice, edited slices) come next and use
// the same file, adding audio.wav beside manifest.json.
struct Pack {
    enum class Mode { Sing, Talk, Synth, Kit };   // Kit = sounds on notes

    std::string id;                 // "gs_" + 16 letters/digits, kept through renames
    std::string name;
    Mode        mode = Mode::Sing;
    bool        builtIn = false;    // built-ins are never written to disk

    float         mix = 0.6f;       // 0..1 wet
    float         sensitivityDb = -32.0f;
    int           voiceIndex = 0;   // Sing: index into the scene's voice packs
    std::string   voiceLabel;       // Sing: label, so a reordered list still finds it
    std::uint32_t vowelMask = 0x1f; // Sing
    std::string   text;             // Talk
    audio::GuitarSynth::Settings synth;  // Synth

    // Kit: sounds on notes, with their audio inside the .gspeak file.
    struct KitSound {
        std::string name;
        int   lo = 40, hi = 40, root = 40;   // MIDI
        bool  followPitch = true;
        float gain = 1.0f;
        double sampleRate = 48000.0;
        std::shared_ptr<const std::vector<float>> samples;   // mono
        std::string source;                  // e.g. original file name
    };
    std::vector<KitSound> sounds;
    float tone = 1.0f;                       // Kit: 1 open .. 0 dark (tames harsh sounds)
    float wah  = 0.0f;                       // Kit: plunger-mute "wah" per note (0 off .. 1 full)
    bool  glide = false;                     // Kit: slides & bends (follow exact pitch)
    float glideMs = 12.0f;                   // Kit: glide speed (theremin ~70 ms)
    bool  legato = false;                    // Kit: a new pluck carries on the playing sound
    bool  followLevel = false;               // Kit: volume follows the strings
    bool  letRing = false;                   // Kit: notes overlap; newest pluck found by what changed
    int  unmapped = 0;                       // KeyedPlayer::Unmapped: 0 guitar, 1 nearest pitched, 2 nearest as is, 3 silent
    std::string sourceUrl;                   // where imported content came from

    std::string author;
    std::string licence;                // empty = not stated (your own sounds)
    int         version = 1;
    juce::File  file;               // where it lives (user packs only)

    static std::string newId();                               // random gs_ + 16
    static std::string idFromSeed(const std::string& seed);   // stable, for built-ins
    static bool        isValidId(const std::string& id);
    static const char* modeName(Mode m);
    static std::optional<Mode> modeFromName(const juce::String& s);

    juce::var toVar() const;
    static std::optional<Pack> fromVar(const juce::var& v);

    // True when the playable settings match (names/ids ignored): used for the
    // "unsaved changes" dot.
    bool sameSettings(const Pack& o) const;
};

class PackStore {
public:
    explicit PackStore(juce::File folder = defaultFolder());

    static juce::File defaultFolder();   // Mac: ~/Library/Application Support/Guitar Speak/Sounds
                                         // iPhone: Documents/Sounds (visible in the Files app)
    const juce::File& folder() const noexcept { return folder_; }

    std::vector<Pack> list(Pack::Mode mode) const;   // sorted by name; manifests only (no kit audio)
    std::vector<Pack> listAll() const;

    // Writes the pack; gives it an id and a file name if it has none.
    // A name already used by another pack gets " 2", " 3"… added.
    bool save(Pack& p);
    bool remove(const Pack& p);
    bool rename(Pack& p, const std::string& newName);
    // Copies a .gspeak from anywhere into the store. Returns the imported pack.
    std::optional<Pack> import(const juce::File& src);

    // withAudio = false reads the manifest only (fast; for menus). Kit sounds
    // then have no samples: read again with audio before playing one.
    static std::optional<Pack> read(const juce::File& f, bool withAudio = true);
    std::string uniqueName(const std::string& wanted, const std::string& exceptId = {}) const;

private:
    juce::File fileFor(const std::string& name) const;
    juce::File folder_;
};

} // namespace guitar_dsp::app
