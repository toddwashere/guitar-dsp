#pragma once

#include "ai/PersonaRegistry.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <map>
#include <string>

namespace guitar_dsp::app {

struct PluginStateData {
    int   sceneId      = 0;
    float makeup       = 4.0f;
    float carrierNoise = 0.30f;
    float sibilance    = 0.3f;
    float onsetSensitivityDb = -32.0f;  // dBFS attack threshold for the
                                         // onset detector (lower = more
                                         // sensitive). Re-arm sits 8 dB
                                         // below in OnsetDetector. Persisted
                                         // because per-rig pickups vary a
                                         // lot in level.
    float micCaptureGain  = 4.0f;    // linear; +12 dB default. Boosts the
                                      // mic input fed to MicCapture (whisper)
                                      // and the VocoderPanel meter. Tunable
                                      // via the Mic gain slider for quiet
                                      // mic interfaces (e.g. low-gain Scarlett
                                      // settings) where -30 dB peaks are too
                                      // faint for reliable transcription.
    bool pitchSinging = false;
    bool singing = false;
    int wordSyncMode = 0;  // 0=Latch, 1=Advance, 2=Syllable
    // NOTE: vocoder `clarity` is intentionally NOT persisted — it is a per-
    // SCENE control (every scene change overwrites it from cfg.clarity), so
    // saving it would just race with the scene-change handler on reload. To
    // change a scene's clarity persistently, edit the scene JSON.

    // AI feature fields
    std::string                                       selectedModelId       {"ollama:llama3.2"};
    ai::PersonaId                                     personaId             {ai::PersonaId::Interviewer};
    std::map<ai::PersonaId, std::string>              customPromptByPersona {};
    int                                               maxSentences          {2};
    int                                               maxWords              {25};
    std::string                                       sttModelId            {"whisper-base.en"};
    int                                               pttPedalId            {9};
    int                                               clearChatPedalId      {10};
    // Per-scene runtime voice-pack index. Scene id → index into Scene::voicePacks.
    // Default-empty: each scene falls through to Scene::defaultVoiceIndex.
    std::map<int, int>                                activeVoiceIndexByScene{};
    // Per-vowel enabled mask for sung-vowel scenes (11, 12). Bits 0..4
    // correspond to Ah/Eh/Ee/Oh/Oo in first-appearance order. Default
    // 0x1F = all 5 enabled.
    std::uint32_t                                     sungVowelMask{0x1Fu};

    // Master limiter — applied at the very end of AudioGraph::process.
    // Default on since 2026-12-11 (saved as "limiterOn"; the old
    // "limiterEnabled" key, which was off for everyone, is ignored). Threshold −10 dBFS gives sensible loudness balancing
    // across scenes for live use (the original −3 dB was too lenient —
    // hot scenes still hit the master output much louder than quiet ones).
    bool                                              limiterEnabled{true};
    float                                             limiterThresholdDb{-10.0f};

    // Host parameters by ID, as plain values (synthSound = the sound's index,
    // the synth knobs 0..1). PluginProcessor::persistsHostParam_ picks which.
    // Empty in states saved before 2026-12-11.
    std::map<std::string, float>                      hostParams{};
};

// Minimal, forward-compatible JSON (de)serialization of the persisted plugin
// state. Unknown keys are ignored; missing keys fall back to defaults.
struct PluginState {
    static juce::String     toJson(const PluginStateData& d);
    static PluginStateData  fromJson(const juce::String& json);
};

} // namespace guitar_dsp::app
