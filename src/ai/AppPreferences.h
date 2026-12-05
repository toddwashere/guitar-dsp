#pragma once
#include <juce_core/juce_core.h>
#include <string>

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

    static juce::File defaultPath();    // ~/Library/.../settings.xml

private:
    void load();
    void save() const;

    juce::File                path_;
    mutable juce::XmlElement  xml_ {"GuitarSpeakPrefs"};
};

} // namespace guitar_dsp::ai
