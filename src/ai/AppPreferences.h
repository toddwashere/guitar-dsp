#pragma once
#include <juce_core/juce_core.h>
#include <string>
#include <vector>

namespace guitar_dsp::ai {

class AppPreferences {
public:
    explicit AppPreferences(juce::File path);

    // File value wins; falls back to $ANTHROPIC_API_KEY env-var; else empty.
    std::string anthropicApiKey() const;
    void        setAnthropicApiKey(std::string);

    // Default: http://localhost:11434
    std::string ollamaEndpoint() const;
    void        setOllamaEndpoint(std::string);

    // Ask the AI (Settings): which AI answers first, then the others that are
    // switched on, in the order Apple Intelligence, Claude, Ollama.
    //   aiFirst: "apple" (default), "claude" or "ollama".
    //   aiUse*: switched on (all on by default; one not set up just fails over).
    //   claudeModel: default claude-opus-5-5. ollamaModel: "" = pick an installed one.
    std::string aiFirst() const;
    void        setAiFirst(std::string);
    bool        aiUse(const std::string& provider) const;
    void        setAiUse(const std::string& provider, bool);
    std::string claudeModel() const;
    void        setClaudeModel(std::string);
    std::string ollamaModel() const;
    void        setOllamaModel(std::string);
    std::vector<std::string> aiOrder() const;   // the chain: first choice, then the others switched on

    // Default: false
    bool        cannedFallbackOnLlmError() const;
    void        setCannedFallbackOnLlmError(bool);

    // MIDI foot-controller support (FCB1010 / any CoreMIDI input). When off, the
    // plugin doesn't scan or open MIDI devices at all. Default: on for Mac, off on
    // iPhone (no pedal there; the scan just costs CPU and log lines).
    bool        midiEnabled() const;
    void        setMidiEnabled(bool);

    // Simple one-screen UI (Sing / Talk / Synth) vs the original full screen.
    bool        simpleUi() const;
    void        setSimpleUi(bool);

    // Talk (typed Say + AI replies). Defaults: Apple voice with its own word
    // timing, whole-word slices, whole phrase spoken at once.
    //   talkUsePiper: the older Piper + espeak phoneme slicing (Mac only).
    //   talkSyllables: split words into syllables (count from espeak phonemes).
    //   talkOneWordAtATime: speak each word on its own; slices = words exactly.
    bool        talkUsePiper() const;
    void        setTalkUsePiper(bool);
    bool        talkSyllables() const;
    void        setTalkSyllables(bool);
    bool        talkOneWordAtATime() const;
    void        setTalkOneWordAtATime(bool);

    // Simple screen favourites (the tiles at the top) and recently used
    // sounds, by stable sound key (pack id, or "action/..."). Favourites are
    // "unset" until first saved, so a fresh install shows the defaults, and
    // removing them all stays removed.
    bool              hasFavouriteSounds() const;
    juce::StringArray favouriteSounds() const;
    void              setFavouriteSounds(const juce::StringArray&);
    // Ratings (G26 batch 5, phase 1): 1-5 stars and a private note per sound,
    // kept on this device and exported as one file. The name and kind are
    // stored with each rating so the export reads on its own.
    struct SoundRating {
        juce::String key, name, kind, note, at;   // at: ISO 8601 time of the last change
        int stars = 0;                            // 0 = not rated
    };
    std::vector<SoundRating> soundRatings() const;
    SoundRating       soundRating(const juce::String& key) const;    // stars 0 when none
    void              setSoundRating(SoundRating);                   // no stars and no note removes it
    // A random id for this install, made on first use (not a device id):
    // tells one tester's exports apart from another's.
    juce::String      installId();
    juce::StringArray recentSounds() const;        // newest first, at most 5
    void              noteRecentSound(const juce::String& key);

    // Feedback safety (G25a): auto-mute on a room speaker (developer setting,
    // default on), and the Bluetooth outputs whose latency note was dismissed.
    bool              feedbackAutoMute() const;
    void              setFeedbackAutoMute(bool);
    juce::StringArray bluetoothNoteSeen() const;
    // Adaptive trigger (G26): plucks count relative to how hard you've been
    // playing, not only above the Sensitivity level. Default off.
    bool              adaptiveTrigger() const;
    void              setAdaptiveTrigger(bool);
    // iPhone: keep the screen awake while the app is open (G26). Default on.
    bool              keepScreenOn() const;
    void              setKeepScreenOn(bool);
    // The three welcome cards (G25b) were seen or skipped. Default false.
    bool              welcomeSeen() const;
    void              setWelcomeSeen(bool);
    void              setBluetoothNoteSeen(const juce::StringArray&);

    static juce::File defaultPath();    // ~/Library/.../settings.xml

private:
    void load();
    void save(bool ownRatings = false) const;
    void reloadRatings() const;   // take the file's ratings (another instance may have rated)

    juce::File                path_;
    mutable juce::XmlElement  xml_ {"GuitarSpeakPrefs"};
};

} // namespace guitar_dsp::ai
