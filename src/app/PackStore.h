#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/GuitarSynth.h"

namespace guitar_dsp::app {

// The licence on every bundled Speak Kit (use in your music, don't pass the
// kit on). One name for the share gate, the kit info text and kit_builder.
inline constexpr const char* kGuitarSpeechContentLicence = "guitar-speech-content-1";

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
        // Kit format v2 (design doc §24). -1 = not set.
        juce::int64 loopStart = -1, loopEnd = -1;   // sustain loop, frames at this sound's sampleRate
        int   gm = -1;                       // GM Level 1 percussion key (35-81), drum kits
        int   recordedRoot = -1;             // true pitch of the recording (root has transpose/folding baked in)
        int   bitsPerSample = 0;             // as read from the file; save keeps it (0 = new sound: 24-bit)
        juce::var extra;                     // unknown fields from the manifest, written back as they were
        const void* loadedSamples = nullptr; // samples as read: replaced samples drop the loop on save
        bool hasLoop() const noexcept { return loopStart >= 0 && loopEnd > loopStart; }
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

    // Kit format v2 (design doc §24). Every manifest field this app doesn't
    // edit (formatVersion, kitType, category, description, credits, tags,
    // transpose, play, gmProgram, gsDrumKit, drumMap, layout, and anything a
    // later version adds) lives in `extra` and is written back unchanged.
    // The accessors below read the ones the code uses.
    juce::var extra;
    std::string kitType() const;            // "drums", "melodic" or "" (older kits)
    std::string category() const;
    std::string description() const;
    bool  sustainHold() const;              // play.sustain == "hold": loop sustained sounds
    float releaseMs() const;                // play.releaseMs (default 150)
    std::vector<std::vector<int>> chokeGroups() const;   // play.chokeGroups: GM keys that cut each other
    int   soundForGm(int gmKey) const;      // index of the sound with that GM key, -1 none

    // Listening demo (preview.mp3 inside the .gspeak). The manifest says
    // whether there is one; the bytes are read with the audio (or on demand
    // with PackStore::readPreview). A kit whose sounds or note mapping were
    // edited no longer sounds like its preview, so save() drops it then.
    std::shared_ptr<const juce::MemoryBlock> preview;   // mp3 bytes, null when not loaded / none
    double previewSeconds = 0.0;
    juce::int64 previewBytes = 0;           // size in the file (known without reading it)
    std::string previewFile;                // entry name inside the zip, "" = none
    juce::int64 previewFor = 0;             // soundsFingerprint() when the preview was read
    bool hasPreview() const noexcept { return !previewFile.empty() && previewBytes > 0; }
    juce::int64 soundsFingerprint() const;  // changes when sounds, samples or mapping change

    static std::string newId();                               // random gs_ + 16
    static std::string idFromSeed(const std::string& seed);   // stable, for built-ins
    static bool        isValidId(const std::string& id);
    static const char* modeName(Mode m);
    static std::optional<Mode> modeFromName(const juce::String& s);

    // A copy keeps the terms its audio came with: the licence and the
    // sourceLicence extra, so a restricted kit saved as your own stays restricted.
    void carryLicenceFrom(const Pack& o);
    // Shipped kits: licence is always the Guitar Speech content licence; the
    // upstream terms go to sourceLicence (an older spec's licence counts as one).
    void setShippedLicence(const std::string& specLicence, const std::string& sourceLicence);
    // False for terms that don't allow passing the kit on (D22.5).
    static bool licenceAllowsSharing(const std::string& licence);

    juce::var toVar() const;
    static std::optional<Pack> fromVar(const juce::var& v);

    // True when the playable settings match (names/ids ignored): used for the
    // "unsaved changes" dot.
    bool sameSettings(const Pack& o) const;
};

class PackStore {
public:
    explicit PackStore(juce::File folder = defaultFolder());

    static juce::File defaultFolder();   // Mac: ~/Library/Application Support/Guitar Speech/Sounds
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
    // Just the preview.mp3 bytes (for the ▶︎ button). Null when there is none
    // or it breaks the caps (2 MB, 30 s).
    static std::shared_ptr<const juce::MemoryBlock> readPreview(const juce::File& f);
    // Decodes preview bytes (mp3; the system decoder: Core Audio on Mac and
    // iPhone) to mono at `sampleRate`, at most 30 s. Background thread: takes
    // tens of milliseconds. Null when it can't be decoded.
    static std::shared_ptr<const std::vector<float>> decodePreview(const juce::MemoryBlock& bytes, double sampleRate);
    static constexpr juce::int64 kMaxPreviewBytes = 2LL * 1024 * 1024;
    static constexpr double      kMaxPreviewSeconds = 30.0;
    std::string uniqueName(const std::string& wanted, const std::string& exceptId = {}) const;

private:
    juce::File fileFor(const std::string& name) const;
    juce::File folder_;
};

} // namespace guitar_dsp::app
