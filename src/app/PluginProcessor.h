#pragma once

#include <array>
#include "util/ProductName.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "audio/AudioGraph.h"
#include "audio/AppleTTSSource.h"
#include "audio/MicCapture.h"
#include "audio/MicScopeBuffer.h"
#include "audio/PhonemeAlignedClipBuilder.h"
#include "audio/PhonemeExtractor.h"
#include "audio/PerWordSynth.h"
#include "audio/PiperTTSSource.h"
#include "audio/PrebakedTTSSource.h"
#include "audio/TTSPrewarmer.h"
#include "audio/WordAligner.h"
#include "midi/FCB1010Mapping.h"
#include "midi/HostMidiSceneRouter.h"
#include "midi/MidiRouter.h"
#include "scenes/SceneEngine.h"

#include "ai/AppPreferences.h"
#include "ai/KnowledgeDoc.h"
#include "ai/PersonaRegistry.h"
#include "ai/ConversationBuffer.h"
#include "ai/ConversationEngine.h"
#include "app/AssetLocator.h"
#include "app/SongStore.h"

#include <functional>
#include "ai/JuceHttpTransport.h"
#include "ai/WhisperTranscriber.h"
#include "ai/AnthropicClient.h"
#include "ai/OllamaClient.h"
#include "ai/AppleLlmClient.h"
#include "ai/FallbackLlmClient.h"

#include "PluginState.h"

namespace guitar_dsp {

namespace app { class FeedbackSafety; }
class TtsStatusBar;
class SayPanel;

class PluginProcessor : public juce::AudioProcessor {
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // Output mute (the "Sound" button). Silences what the plugin sends out but
    // keeps listening, so meters and note detection still work.
    bool isOutputMuted() const noexcept { return outputMuted_.load(std::memory_order_relaxed); }
    void setOutputMuted(bool muted) noexcept { outputMuted_.store(muted, std::memory_order_relaxed); }

    // Feedback safety (plan G25a): the standalone app's route rule mutes here,
    // apart from the player's own mute, which it never touches. The standalone
    // starts safety-muted until the first route is read; plugin hosts never
    // set it (D46). isOutputSilenced() is what actually reaches the output.
    bool isSafetyMuted() const noexcept { return safetyMuted_.load(std::memory_order_relaxed); }
    void setSafetyMuted(bool muted) noexcept { safetyMuted_.store(muted, std::memory_order_relaxed); }
    bool isOutputSilenced() const noexcept { return isOutputMuted() || isSafetyMuted(); }
    // Owned by the standalone app; null in a plugin host. Message thread only.
    app::FeedbackSafety* feedbackSafety() const noexcept { return feedbackSafety_; }
    void setFeedbackSafety(app::FeedbackSafety* f) noexcept { feedbackSafety_ = f; }

    // Override only to log — Logic may renegotiate channels or layouts under
    // the plugin (e.g. after a project load, sample-rate change, or sidechain
    // hookup). These transitions can silently break audio if state isn't
    // re-prepared, so we want a log line whenever they fire.
    void numChannelsChanged() override;
    void processorLayoutsChanged() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Guitar DSP"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Diagnostics — read from the message thread (UI), written from the
    // audio thread. Peak values are linear (0..1+); convert to dBFS at the
    // display layer. Each block overwrites the snapshot, so values are at
    // most one block stale.
    float getInputPeak()  const noexcept { return inputPeak_.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept { return outputPeak_.load(std::memory_order_relaxed); }
    float getGateGain()   const noexcept { return gateGain_.load(std::memory_order_relaxed); }
    // Loudest sample since the last call (linear), so a UI polling at 10-30 Hz
    // never misses a short peak between blocks. One reader: the editor's timer.
    float takeInputPeakMax()  noexcept { return inputPeakMax_.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeakMax() noexcept { return outputPeakMax_.exchange(0.0f, std::memory_order_relaxed); }
    int   getLastInputChannelCount()  const noexcept { return lastInputChannels_.load(std::memory_order_relaxed); }
    int   getLastOutputChannelCount() const noexcept { return lastOutputChannels_.load(std::memory_order_relaxed); }

    // Snapshot the most recent `count` post-DSP mono samples into `dest`.
    // Safe to call from any thread; uses a power-of-two ring buffer
    // updated atomically from the audio thread. Reads near the write
    // boundary may tear by a sample, which is invisible in visualization.
    static constexpr int kAudioRingSize = 4096;  // ~93 ms at 44.1 kHz
    void snapshotRecentSamples(float* dest, int count) const noexcept;

    // Speak Kit recorder: records the raw (mono) input. Message thread starts,
    // stops and takes; the audio thread only copies into a buffer allocated
    // in prepareToPlay (12 s).
    void   startInputRecording(double seconds);
    void   stopInputRecording() noexcept { recOn_.store(false, std::memory_order_release); }
    bool   isInputRecording() const noexcept { return recOn_.load(std::memory_order_acquire); }
    double inputRecordingSeconds() const noexcept {
        return recSampleRate_ > 0.0 ? recPos_.load(std::memory_order_acquire) / recSampleRate_ : 0.0;
    }
    std::vector<float> takeInputRecording();     // stops, returns what was recorded
    double recordingSampleRate() const noexcept { return recSampleRate_; }

    // Capture (design doc D23.3): every take keeps two versions, the dry
    // guitar and the sound as you heard it (output before the volume). Play
    // it back three ways (message thread controls, audio thread copies; 60 s
    // buffers allocated in prepareToPlay):
    //  - AsRecorded: the heard version plays on top of the output and you keep
    //    playing live through whatever is on now (jam over a Synth riff in Talk)
    //  - ThroughCurrent: the dry take replaces the live input, so it is played
    //    again through the current mode/kit (audition kits without the guitar)
    //  - RawGuitar: the dry take plays on top of the output, untouched
    enum class CapturePlayback { AsRecorded = 0, ThroughCurrent = 1, RawGuitar = 2 };
    static constexpr double kCaptureSeconds = 60.0;
    void   captureRecord();                       // record from now (stops playback)
    void   capturePlay(double fromSeconds = 0.0);  // play the take (from a point)
    void   captureSeek(double seconds) noexcept;   // move the playhead (keeps playing)
    void   captureSetPlayback(CapturePlayback m) noexcept { capMode_.store(static_cast<int>(m), std::memory_order_release); }
    CapturePlayback capturePlayback() const noexcept { return static_cast<CapturePlayback>(capMode_.load(std::memory_order_acquire)); }
    bool   captureHasHeardVersion() const noexcept { return wetLen_.load(std::memory_order_acquire) > 0; }
    // Starting a take: with the metronome off, Record waits for your first
    // note (keeping ~0.1 s before it); with it on, one bar is counted in and
    // the take starts on the downbeat. 0 = not armed, 1 = waiting for a note,
    // 2 = counting in.
    int    captureArmState() const noexcept { return armState_.load(std::memory_order_acquire); }
    int    captureCountInBeatsLeft() const noexcept;
    // After a take stops: trims the silence at the end, or with the metronome
    // on, rounds the length to whole bars so it loops in time. Message thread.
    void   captureFinishTake();
    // The part that plays and loops (non-destructive trim; the whole take is
    // kept). Samples; end <= start means the whole take.
    void   captureSetRegion(int start, int end) noexcept;
    int    captureRegionStart() const noexcept { return regionStart_.load(std::memory_order_acquire); }
    int    captureRegionEnd() const noexcept;
    int    metronomeBeatSamples() const noexcept { return beatSamples_(); }
    int    metronomeClickCount() const noexcept { return clickCount_.load(std::memory_order_acquire); }   // +1 per click
    // Metronome (clicks go to your ears only, never into the take).
    void   setMetronome(bool on) noexcept { metroOn_.store(on, std::memory_order_release); }
    bool   metronomeOn() const noexcept { return metroOn_.load(std::memory_order_acquire); }
    void   setMetronomeBpm(double bpm) noexcept { metroBpm_.store(juce::jlimit(30.0, 300.0, bpm), std::memory_order_release); }
    double metronomeBpm() const noexcept { return metroBpm_.load(std::memory_order_acquire); }
    void   setClickOnPlayback(bool on) noexcept { clickOnPlayback_.store(on, std::memory_order_release); }
    bool   clickOnPlayback() const noexcept { return clickOnPlayback_.load(std::memory_order_acquire); }
    // For drawing the take: its length in samples, the biggest |sample| in a
    // range of the dry (or heard) version, and a counter that changes whenever
    // the take is replaced (record / open / clear).
    int    captureLengthSamples() const noexcept { return takeLen_.load(std::memory_order_acquire); }
    float  capturePeak(int start, int end, bool heard = false) const noexcept;
    int    captureVersion() const noexcept { return takeVersion_.load(std::memory_order_acquire); }
    void   captureStop() noexcept;                // stop recording or playing
    void   captureClear();                        // forget the take
    void   captureSetLoop(bool on) noexcept { capLoop_.store(on, std::memory_order_release); }
    bool   captureLooping() const noexcept { return capLoop_.load(std::memory_order_acquire); }
    bool   captureIsRecording() const noexcept { return takeRec_.load(std::memory_order_acquire); }
    bool   captureIsPlaying() const noexcept { return takePlay_.load(std::memory_order_acquire); }
    double captureSeconds() const noexcept;       // length of the take
    double capturePositionSeconds() const noexcept;
    std::vector<float> captureTake(bool heard = false);   // copy (stops recording first)
    // Replaces the take. heard may be empty (a plain recording): AsRecorded
    // then plays the dry version.
    bool   captureLoad(std::vector<float> dry, std::vector<float> heard, double sampleRate);
    float  detectedPitchHz() const noexcept { return graph_.detectedHz(); }

    // True when the user has routed a sidechain source for the mic input bus.
    bool micBusIsActive() const noexcept;

    scenes::SceneEngine& sceneEngine() { return sceneEngine_; }

    audio::MicCapture& micCapture() noexcept { return micCapture_; }

    // AI feature accessors used by the editor/UI panels.
    ai::ConversationEngine& conversationEngine() noexcept { return *engine_; }
    ai::ConversationBuffer& conversationBuffer() noexcept { return convBuf_; }
    ai::PersonaRegistry&    personaRegistry()    noexcept { return personas_; }
    ai::AppPreferences&     appPreferences()     noexcept { return *prefs_; }
    ai::IHttpTransport&     httpTransport()      noexcept { return http_; }

    // Called from AiSettingsPanel when user picks a model in the dropdown.
    void        selectModelId(std::string id);
    void        chooseModelFromClassicPicker(const std::string& id);
    void        applyAiSettings() { rebuildLlmClient(); }   // after Settings > Ask the AI changes
    std::string aiChainDescription() const { return llm_ ? llm_->displayName() : std::string("No AI"); }
    std::string selectedModelId() const { return selectedModelId_; }

    // Called from AiSettingsPanel when user picks a persona.
    void          setCurrentPersona(ai::PersonaId p, std::string customPrompt = "");
    ai::PersonaId currentPersonaId() const noexcept { return currentPersonaId_; }

    // One-shot song generation. Spawns a background thread, calls the
    // current LLM client with [system: persona prompt, user: "Write the
    // song now."] (no conversation buffer), and posts the result back
    // to onDone on the message thread. On error, onDone fires with an
    // empty text and a non-empty error string.
    void generateSong(ai::PersonaId p,
                      std::function<void(std::string text, std::string error)> onDone);

    // Persistent named-lyric store under ~/Library/Application Support/
    // Guitar Speech/songs. Used by the Save/Load UI in SayPanel.
    app::SongStore& songStore() noexcept { return songStore_; }

    int getLastMidiSummary() const noexcept { return lastMidiSummary_.load(std::memory_order_relaxed); }

    // TTS engine status for the visibility readout (message thread).
    bool piperReady() const noexcept;                 // binary + voice + dylibs present
    std::string piperStatusDetail() const;            // empty when ready, else reason
    juce::String activeTtsSourceName() const;         // declared source of the active scene ("" if none)
    juce::String lastResolvedSource() const noexcept; // source that actually produced the last clip

    // Current spoken word index for the active note-triggered scene (-1 idle).
    int currentSpokenWordIndex() const noexcept {
        return graph_.noteSteppedPlayer().currentWordIndex();
    }
    // Current syllable index for the v2 phoneme-stepped player (-1 idle).
    int currentSyllableIndex() const noexcept {
        return graph_.phonemeSteppedPlayer().currentSyllableIndex();
    }
    // Number of syllables in the active v2 clip (0 if no clip loaded).
    int currentSyllableCount() const noexcept {
        return static_cast<int>(graph_.phonemeSteppedPlayer().syllableCount());
    }
    // Latest sample position into the active v2 clip (-1 idle).
    // Drives WaveformView's playhead.
    int currentPhonemePlaySample() const noexcept {
        return graph_.phonemeSteppedPlayer().currentPlaySample();
    }
    // Most recent clip handed to the phoneme-stepped player. Used by
    // WaveformView to draw the waveform + syllable boundary lines.
    // Message-thread only (single-thread write/read of shared_ptr).
    audio::TTSClipPtr lastPhonemeClip() const noexcept { return lastPhonemeClip_; }
    // Most recent clip handed to the v1 note-stepped player. Used by
    // WaveformView for scenes 1, 2, 6, 9. Message-thread only.
    audio::TTSClipPtr lastV1Clip() const noexcept { return lastV1Clip_; }
    // True when the active scene uses the v2 phoneme-stepped player.
    bool activeSceneIsPhoneme() const noexcept {
        return graph_.activeSpeechPlayer() ==
               audio::AudioGraph::ActiveSpeechPlayer::PhonemeStepped;
    }
    // The active scene's words (split on whitespace). Message thread.
    std::vector<std::string> activeSceneWords() const;
    // Active scene color (0xRRGGBB). Returns a neutral mid-gray (0x9090A0) if
    // no scene is active. Message-thread only.
    std::uint32_t activeSceneColorRgb() const noexcept {
        const auto& s = sceneEngine_.getActiveScene();
        return (s.id >= 0) ? s.colorRgb : 0x9090A0u;
    }
    // Active scene id (matches scene JSON "id" field). Returns -1 if no scene
    // is active. Message-thread only.
    int activeSceneId() const noexcept {
        return sceneEngine_.getActiveSceneId();
    }

    // --- Vocoder diagnostic toggles (message thread) --------------------
    // Forward to the AudioGraph. Used by the DiagToggleBar UI + V/N/S keys
    // to isolate, by ear, why vocoded speech is unintelligible.
    void toggleDiagBypassVocoder() noexcept { graph_.setDiagBypassVocoder(!graph_.diagBypassVocoder()); }
    void toggleDiagNoiseCarrier()  noexcept { graph_.setDiagNoiseCarrier(!graph_.diagNoiseCarrier()); }
    void toggleDiagSibilanceOff()  noexcept { graph_.setDiagSibilanceOff(!graph_.diagSibilanceOff()); }
    bool diagBypassVocoder() const noexcept { return graph_.diagBypassVocoder(); }
    bool diagNoiseCarrier()  const noexcept { return graph_.diagNoiseCarrier(); }
    bool diagSibilanceOff()  const noexcept { return graph_.diagSibilanceOff(); }

    // --- Editor view toggles (message thread; no audio impact) ----------
    // The diagnostic-header line is always visible (was previously gated
    // behind a "D Diag" toggle, removed because the audio config info
    // turned out to be useful enough to keep on-screen always).
    //
    // Knobs (vocoder panel): global toggle, overrides per-scene defaults.
    // Default ON since the 1-row knob layout is compact enough to live on
    // every scene. Operator can hide for an even cleaner stage view.
    //
    // Scope (oscilloscope + spectrum): default OFF.
    //
    // Toggles aren't persisted across sessions.
    bool showKnobs()  const noexcept { return showKnobs_; }
    bool showScope()  const noexcept { return showScope_; }
    bool showSlices() const noexcept { return showSlices_; }
    void toggleShowKnobs()  noexcept { showKnobs_  = !showKnobs_;  }
    void toggleShowScope()  noexcept { showScope_  = !showScope_;  }
    void toggleShowSlices() noexcept { showSlices_ = !showSlices_; }

    // --- Live vocoder controls (message thread) -------------------------
    // Drive the VocoderPanel sliders. Forward to the AudioGraph.
    void setVocoderMakeup(float linear) noexcept { graph_.setVocoderMakeup(linear); }
    void setVocoderCarrierNoise(float mix) noexcept { graph_.setVocoderCarrierNoise(mix); }
    void setVocoderSibilance(float v) noexcept { graph_.setVocoderSibilance(v); }
    void setVocoderClarity(float c) noexcept { graph_.setClarity(c); }
    float vocoderMakeup() const noexcept { return graph_.vocoderMakeup(); }
    float vocoderCarrierNoise() const noexcept { return graph_.vocoderCarrierNoise(); }
    float vocoderSibilance() const noexcept { return graph_.vocoderSibilance(); }
    float vocoderClarity() const noexcept { return graph_.clarity(); }

    // Pitch-singing toggle (message thread).
    void setPitchSinging(bool on) noexcept  { graph_.setPitchSinging(on); }
    void togglePitchSinging() noexcept      { graph_.setPitchSinging(!graph_.pitchSinging()); }
    bool pitchSinging() const noexcept      { return graph_.pitchSinging(); }

    // Sing-mode toggle (vibrato + pitch quantize when on).
    void setSinging(bool on)    noexcept { graph_.setSinging(on); }
    void toggleSinging()        noexcept { graph_.setSinging(!graph_.singing()); }
    bool singing()        const noexcept { return graph_.singing(); }

    // Word-sync mode (Latch / Advance / Syllable) for note-triggered TTS.
    void setWordSyncMode(audio::WordSyncMode m) noexcept { graph_.setWordSyncMode(m); }
    audio::WordSyncMode wordSyncMode() const noexcept    { return graph_.wordSyncMode(); }

    // Rewind the note-triggered TTS sequence to the start.
    void rewindSpoken() noexcept { graph_.rewindSpoken(); }
    // The next pluck plays slice n of the spoken phrase (tap on the Talk waveform).
    void cueSpoken(int n) noexcept { graph_.cueSpoken(n); }

    // Pluck-to-sound delay (G26), in ms: the audio device's input + output
    // latency and two buffers, when the standalone knows its device; in a
    // host, two of the host's buffers plus what the plugin reports.
    void  setDeviceLatencyMs(float ms) noexcept { deviceLatencyMs_.store(ms, std::memory_order_relaxed); }
    float roundTripLatencyMs() const noexcept {
        const float dev = deviceLatencyMs_.load(std::memory_order_relaxed);
        const double sr = getSampleRate();
        if (sr <= 0.0) return dev;
        const float own = static_cast<float>(1000.0 * getLatencySamples() / sr);
        if (dev > 0.0f) return dev + own;
        return static_cast<float>(1000.0 * 2.0 * getBlockSize() / sr) + own;
    }

    // Live pitch readout published by AudioGraph (audio thread -> UI).
    int   detectedNoteMidi() const noexcept { return graph_.detectedNoteMidi(); }
    float detectedCents()    const noexcept { return graph_.detectedCents(); }
    float detectedHz()       const noexcept { return graph_.detectedHz(); }

    // Onset detector sensitivity (dBFS attack threshold). Lower = more
    // sensitive — softer plucks trigger note-driven scenes. Re-arm sits
    // 8 dB below for hysteresis. Broadcasts to every onset-driven player.
    void  setOnsetSensitivityDb(float dB) noexcept { graph_.setOnsetSensitivityDb(dB); }
    float onsetSensitivityDb() const noexcept      { return graph_.onsetSensitivityDb(); }

    // --- SungDirect live controls (message thread) -------------------------
    // Forwarded to AudioGraph::sungDirectPath() for scene-12 UI sliders.
    void setSungDirectFormantTintSemitones(float n) noexcept {
        graph_.sungDirectPath().setFormantTintSemitones(n);
    }
    void setSungDirectPortamentoMs(float ms) noexcept {
        graph_.sungDirectPath().setPortamentoMs(ms);
    }
    // Background pre-render status for the SungDirect UI.
    enum class SungDirectLoadState { Idle, Loading, Ready };
    SungDirectLoadState sungDirectLoadState() const noexcept {
        return static_cast<SungDirectLoadState>(
            static_cast<int>(graph_.sungDirectPath().loadState()));
    }
    int sungDirectLoadProgressPercent() const noexcept {
        return graph_.sungDirectPath().loadProgressPercent();
    }

    // Per-vowel enabled mask for sung-vowel scenes (11 + 12). Bit i
    // corresponds to the i-th unique bankKey in first-appearance order
    // (sung_ah / sung_eh / sung_ee / sung_oh / sung_oo for our bundles).
    // 0 = mute all vowels; default 0x1F = all 5 enabled.
    void setSungVowelMask(std::uint32_t mask) noexcept {
        sungVowelMask_.store(mask, std::memory_order_relaxed);
        graph_.clipBankPlayer().setEnabledKeysMask(mask);
        graph_.sungDirectPath().setEnabledKeysMask(mask);
    }
    std::uint32_t sungVowelMask() const noexcept {
        return sungVowelMask_.load(std::memory_order_relaxed);
    }

    // Direct AudioGraph access — used by RavePanel which takes AudioGraph& directly
    // so its unit tests can construct a bare AudioGraph without PluginProcessor.
    audio::AudioGraph& graph() noexcept { return graph_; }

    // RAVE model picker: small bundled catalog. The RavePanel ComboBox is
    // populated from this list; selecting an entry calls swapRaveModelByName.
    struct RaveModelOption {
        const char* displayName;   // shown in the dropdown
        const char* filename;      // resolved under assets/models/
    };
    static const std::vector<RaveModelOption>& raveModelOptions() {
        static const std::vector<RaveModelOption> opts{
            { "Funk Drums",  "funk_drums.onnx" },
            { "Djembe",      "djembe.onnx" },
        };
        return opts;
    }
    // Resolve filename via AssetLocator and call AudioGraph::swapRaveModel.
    // Safe to call from the message thread.
    void swapRaveModelByName(const juce::String& displayName) {
        for (const auto& opt : raveModelOptions()) {
            if (displayName == opt.displayName) {
                graph_.swapRaveModel(AssetLocator::resolveRelativePath(
                    std::string("assets/models/") + opt.filename));
                return;
            }
        }
    }

    // Master limiter controls (sits at the very end of the audio chain).
    void  setLimiterEnabled(bool on) noexcept       { graph_.limiter().setEnabled(on); }
    // Host parameters saved with the state (see PluginStateData::hostParams):
    // the synth sound and its knobs only. Mix and the sung vowels follow the
    // scene, volume and the talk-box mouth are live gestures (a show must not
    // reopen silent or with the mouth frozen where the pedal left it).
    static bool persistsHostParam_(const juce::String& id) {
        return id.startsWith("synth");
    }
    bool  limiterEnabled() const noexcept           { return graph_.limiter().enabled(); }
    void  setLimiterThresholdDb(float db) noexcept  { graph_.limiter().setThresholdDb(db); }
    float limiterThresholdDb() const noexcept       { return graph_.limiter().thresholdDb(); }
    float limiterGainReductionDb() const noexcept   { return graph_.limiter().currentGainReductionDb(); }

    // The currently active scene's declared clarity (0..1), for the visibility
    // readout — so the operator can see when the live slider has drifted from
    // the scene's authored default.
    float activeSceneClarity() const { return sceneEngine_.activeTtsConfig().clarity; }

    // Phase A — Vocal Guitar (Scene 2). True when the active scene uses
    // the clip-bank modulator source.
    bool activeSceneIsClipBank() const {
        return sceneEngine_.activeTtsConfig().source == "clipBank";
    }

    // Phase B — Mic Talkbox (Scene 3). True when the active scene uses
    // the mic modulator source.
    bool activeSceneIsMic() const {
        return sceneEngine_.activeTtsConfig().source == "mic";
    }
    // When true, PluginEditor shows the ConversationPanel (chat UI) on this
    // scene. Default false; only scenes with "showChat": true expose it.
    bool activeSceneShowsChat() const {
        return sceneEngine_.getActiveScene().showChat;
    }
    bool activeSceneShowsVocoder() const {
        return sceneEngine_.getActiveScene().showVocoder;
    }
    bool activeSceneShowsSay() const {
        return sceneEngine_.getActiveScene().showSay;
    }
    bool activeSceneShowsWordReadout() const {
        return sceneEngine_.getActiveScene().showWordReadout;
    }
    // Default text for the SayPanel input box — typically the scene's
    // tts.text, so e.g. Scene 1 ("Developers!") populates the input with
    // "Developers" so the operator can edit/re-trigger it directly.
    std::string activeSceneTtsText() const {
        return sceneEngine_.activeTtsConfig().text;
    }
    // Peak mic level in [0, 1] for the always-visible level meter in VocoderPanel.
    float micPeak() const noexcept { return graph_.micPeak(); }
    // 0=none, 1=sidechain (AU), 2=standalone ch 2, 3=self-modulation (mono input).
    // Used by VocoderPanel to label which physical input is being routed as the mic.
    int   micRoutingSource() const noexcept {
        return micRoutingSource_.load(std::memory_order_relaxed);
    }
    // Linear gain applied to the mic input before BOTH the meter (via
    // setMicBlock) and MicCapture (for whisper). Tunable on VocoderPanel.
    // 1.0 = unity, 4.0 = +12 dB, 16.0 = +24 dB. Persisted in PluginState.
    void setMicCaptureGain(float linear) noexcept {
        micCaptureGain_.store(juce::jlimit(0.25f, 32.0f, linear),
                              std::memory_order_relaxed);
    }
    float micCaptureGain() const noexcept {
        return micCaptureGain_.load(std::memory_order_relaxed);
    }
    // Live mic-input scope buffer (1 s ring, 48 kHz). Audio thread fills this
    // from boostedBuf every processBlock; MicScopeView reads it at 30 Hz.
    const audio::MicScopeBuffer& micScopeBuffer() const noexcept { return micScope_; }

    int  clipBankCursor() const { return graph_.clipBankPlayer().currentClipIndex(); }
    int  clipBankSize()   const { return graph_.clipBankPlayer().bankSize(); }
    // Returns the current clip's key (e.g. "03_new") or empty when idle.
    std::string clipBankCurrentKey() const {
        const auto cfg = sceneEngine_.activeTtsConfig();
        const int  idx = clipBankCursor();
        if (idx < 0 || idx >= static_cast<int>(cfg.bank.size())) return {};
        return cfg.bank[static_cast<std::size_t>(idx)];
    }
    // Issued by the Rewind pill on WordReadout. Picks the right player.
    void rewindActive() noexcept {
        if (activeSceneIsMic())          /* no-op: no clip to rewind */ return;
        if (activeSceneIsClipBank())     graph_.rewindClipBank();
        else                              graph_.rewindSpoken();
    }

    // Apple-TTS "type and say" plumbing for the message-thread UI.
    //
    // enqueueSayText() kicks off background synthesis via the existing
    // Apple TTS prewarmer (which has its own worker thread — calling
    // synthesize() directly from the message thread would deadlock
    // AVSpeechSynthesizer's main-queue callback against itself, then
    // crash when the late callback dereferences destroyed locals).
    //
    // tryInstallSayText() checks whether the prewarmer has finished and,
    // if so, swaps the resulting clip into the audio graph. Caller (the
    // SayPanel) polls this on a juce::Timer while the spinner is showing.
    // Returns: 1 = installed (stop polling), 0 = not ready yet, -1 = the
    // synthesis finished but failed (stop polling, show error).
    void enqueueSayText(const std::string& text, const std::string& voiceId = {});
    int  tryInstallSayText(const std::string& text);

    // How the last Talk phrase was sliced, for the UI/log, e.g.
    // "engine word marks", "one word at a time (marks didn't match: ...)".
    const std::string& lastTalkSlicing() const noexcept { return lastTalkSlicing_; }

    // Called by the ConversationEngine worker when the LLM produces an
    // Assistant reply. Forwards to enqueueSayText AND stores the text for
    // the SayPanel timer to pick up — the panel will populate the input
    // field and trigger the Say flow so the user can pluck through the
    // reply word-by-word.
    void onLlmResponse(const std::string& text);

    // Message-thread: SayPanel pulls the pending LLM text (if any) and
    // clears the slot. Empty string when nothing is pending.
    std::string takePendingAutoSay();

    // Pass-through to MidiRouter::setPreferredDeviceName. Empty = auto-pick.
    void setMidiPreferredDeviceName(const juce::String& name);

    // Replaces the active phoneme-aligned clip with `clip` (e.g. after user
    // edits a slice boundary in the WaveformView). Pushes the new clip into
    // the v2 player atomically and updates lastPhonemeClip_ so the waveform
    // re-renders. Message thread only.
    void installEditedPhonemeClip(audio::TTSClipPtr clip);

    // Mirrors installEditedPhonemeClip but installs into the v1
    // note-stepped player (used by scenes 0/1 — prebaked v1 clips).
    // Message thread only.
    void installEditedV1Clip(audio::TTSClipPtr clip);

    // Installs a freshly built v1 clip (from Import or Auto-slice) into the
    // wet path with the same player / modulator wiring tryAutoLoadGspeak_
    // uses for v1: modulator = NoteStepped, clip-bank cleared,
    // noteSteppedPlayer.setLoop(true), active speech player = NoteStepped.
    // Message thread only.
    void installImportedClip(audio::TTSClipPtr clip);

    // The editor registers itself here so the processor can flash status
    // messages and update the Say input field from non-UI code paths
    // (e.g., scene-activation auto-load of a .gspeak clip).
    void setStatusBar(TtsStatusBar* p) { ttsStatusBar_ = p; }
    void setSayPanel (SayPanel*     p) { sayPanel_     = p; }

    // WaveformView accessors for the Save/Load buttons.
    juce::String activeSceneGspeakPath() const;  // scene's gspeakPath, or "" if none
    juce::String currentSayText() const;          // SayPanel text, or "" if no panel
    void         setSayPanelText(juce::String t); // forwards to SayPanel::setText
    void         flashStatusMessage(juce::String msg, int durationMs);  // forwards to TtsStatusBar
    double       currentSampleRate() const noexcept;

    // Message thread. Switch the active voice for the current scene by index
    // into Scene::voicePacks. No-op if the scene has no voicePacks. Triggers
    // a bundle reload and a brief output fade across the handover.
    void setActiveVoiceIndex(int idx);
    int  activeVoiceIndex() const noexcept;

    // ---- Simple screen ------------------------------------------------------
    float outputVolumeDb() const noexcept { return volumeParam_ ? volumeParam_->get() : 0.0f; }
    void  setOutputVolumeDb(float dB) { if (volumeParam_) volumeParam_->setValueNotifyingHost(volumeParam_->convertTo0to1(dB)); }
    bool  isBypassed() const noexcept { return bypassParam_ != nullptr && bypassParam_->get(); }
    void  setBypassed(bool b) { if (bypassParam_) bypassParam_->setValueNotifyingHost(b ? 1.0f : 0.0f); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam_; }
    float mixWet() const noexcept { return mixParam_ ? mixParam_->get() : 0.6f; }
    void  setMixWet(float w) { if (mixParam_) mixParam_->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, w)); }
    void  setSensitivityDb(float dB) { if (sensitivityParam_) sensitivityParam_->setValueNotifyingHost(sensitivityParam_->convertTo0to1(dB)); }
    float sensitivityDbParam() const noexcept { return sensitivityParam_ ? sensitivityParam_->get() : -32.0f; }
    void  setSceneFromUi(int id) { if (sceneParam_) sceneParam_->setValueNotifyingHost(sceneParam_->convertTo0to1((float) id)); }
    audio::GuitarSynth::Settings synthSettingsFromParams() const;
    // Talk box mouth (G12a). Message thread; also host-automatable.
    void setTalkMouth(float vowel, float open, bool manual);
    void beginTalkMouthGesture();   // pad press .. release, so Logic's Touch/Latch record cleanly
    void endTalkMouthGesture();
    bool talkMouthManual() const noexcept { return talkManualParam_ != nullptr && talkManualParam_->get(); }
    float talkVowelNow() const noexcept { return graph_.guitarSynth().mouthVowelNow(); }
    float talkOpenNow() const noexcept { return graph_.guitarSynth().mouthOpenNow(); }

    // Replay the last note played (or a plucked E2 before any note) through the
    // current settings. Only sounds once the guitar has been quiet ~0.5 s and
    // never while muted; a new request restarts it.
    void requestReplay() noexcept { replayRequest_.store(true, std::memory_order_release); }

    // Message thread: play part of a clip straight to the output (the slice
    // editor's "Hear" buttons). A new call replaces the one playing.
    void previewSamples(audio::TTSClipPtr clip, std::size_t start, std::size_t end);
    // Message thread: a kit's listening demo (mono, at the engine rate) from the
    // Sounds list. Replaces one playing; mixed after the effects and bypass,
    // before the output volume. Stops by itself at the end, when the output is
    // muted, or when the guitar is played (a pick attack on the input).
    void playKitPreview(std::shared_ptr<const std::vector<float>> samples);
    void stopKitPreview() noexcept { kitPrevStopSeq_.fetch_add(1, std::memory_order_release); }
    bool kitPreviewPlaying() const noexcept { return kitPrevPlaying_.load(std::memory_order_acquire); }
    int  kitPreviewStarts() const noexcept { return kitPrevSeq_.load(std::memory_order_acquire); }
    bool hasCapturedNote() const noexcept { return lastCapture_.load(std::memory_order_acquire) >= 0; }
    // Message thread: the sung-vowel grains of the active voice (one per vowel),
    // and which one is sounding (-1 = none yet).
    const std::vector<audio::TTSClipPtr>& sungBankForUi() const noexcept { return sungBankForUi_; }
    int currentSungGrainIndex() const noexcept { return graph_.sungDirectPath().currentGrainIndex(); }
    void  setSynthSettings(const audio::GuitarSynth::Settings& s);   // writes the host parameters

private:
    // Persisted plugin state (scene id, vocoder params, per-scene voice index, etc.).
    app::PluginStateData stateData_;

    audio::AudioGraph graph_;
    audio::MicCapture micCapture_;
    std::vector<float> monoScratch_;

    std::atomic<bool>  outputMuted_ {false};
    std::atomic<bool>  safetyMuted_ {false};
    app::FeedbackSafety* feedbackSafety_ = nullptr;

    // Kit preview (Sounds list ▶︎). Buffers stay alive in a small ring; the
    // audio thread only reads the pointer it was handed.
    std::array<std::shared_ptr<const std::vector<float>>, 4> kitPrevHold_ {};
    int kitPrevHoldIdx_ = 0;
    std::atomic<const float*> kitPrevPtr_ {nullptr};
    std::atomic<int>  kitPrevLen_ {0}, kitPrevSeq_ {0}, kitPrevStopSeq_ {0};
    std::atomic<bool> kitPrevPlaying_ {false};
    const float* kitPrevCur_ = nullptr;                  // audio thread
    int   kitPrevPos_ = 0, kitPrevCurLen_ = 0, kitPrevSeqSeen_ = 0, kitPrevStopSeen_ = 0, kitPrevAge_ = 0;
    float kitPrevFade_ = 1.0f, kitPrevFadeStep_ = 0.0f, kitPrevInEnv_ = 0.0f;
    std::atomic<float> inputPeak_   {0.0f};
    std::atomic<float> deviceLatencyMs_ {-1.0f};
    std::atomic<float> outputPeak_  {0.0f};
    std::atomic<float> inputPeakMax_  {0.0f};   // raised by the audio thread, cleared by takeInputPeakMax
    std::atomic<float> outputPeakMax_ {0.0f};
    std::atomic<float> gateGain_    {1.0f};

    // View-only toggles for the editor (message thread). Don't persist.
    bool showKnobs_  {true};
    bool showScope_  {false};
    bool showSlices_ {true};

    // Most recent clip loaded into phonemeSteppedPlayer_. Cached here so
    // WaveformView can read it from the message thread without racing the
    // audio thread on the player's internal activeClip_/pendingClip_.
    audio::TTSClipPtr lastPhonemeClip_;
    // Most recent clip loaded into noteSteppedPlayer_ (v1 word-per-pluck).
    // Mirrored here for WaveformView on v1 speaking scenes.
    audio::TTSClipPtr lastV1Clip_;
    std::string       lastTalkSlicing_;
    // Talk: true when the active scene plays typed text one slice per pluck
    // with the Apple engine (Talk scene unless Piper is chosen in Settings).
    bool talkUsesApple_() const;
    // Talk detection from the active scene's CONFIG (not the player in use,
    // which a Talk phrase switches to NoteStepped): a phoneme-stepped scene
    // (Talk) or any note-triggered scene.
    bool sceneIsPhoneme_() const;
    bool talkScene_() const;
    // Talk: slice an Apple clip/phrase and install it (see tryInstallSayText).
    int  installTalkSay_(const std::string& text);
    void installTalkClip_(audio::TTSClipPtr clip, const std::string& text);
    // Syllable mode: split each word slice using espeak's syllable count.
    void splitTalkSyllables_(audio::TTSClip& clip);
    std::atomic<int>   lastInputChannels_  {0};
    std::atomic<int>   lastOutputChannels_ {0};

    std::array<float, kAudioRingSize> audioRing_{};
    std::atomic<int>                  audioRingWriteIdx_{0};

    // 1-second mic-input ring buffer for the live scope on scene 7.
    // Audio thread writes via push(); MicScopeView reads via copyMostRecent().
    audio::MicScopeBuffer micScope_{};

    scenes::SceneEngine sceneEngine_;

    // Liveness flag for queued MIDI callbacks. The MidiRouter callback
    // hops to the message thread via callAsync, so a callback can still
    // be in flight after PluginProcessor is destroyed. The callback
    // captures a weak_ptr to this atomic and bails out if the strong
    // ref has been dropped (i.e. we're gone).
    std::shared_ptr<std::atomic<bool>> alive_
        {std::make_shared<std::atomic<bool>>(true)};

    midi::FCB1010Mapping              midiMapping_ {midi::FCB1010Mapping::stockDefaults()};
    std::unique_ptr<midi::MidiRouter> midiRouter_;
    std::atomic<int>                  lastMidiSummary_ {0};

    class AssetsPoller;
    std::unique_ptr<AssetsPoller> assetsPoller_;

    std::unique_ptr<audio::PrebakedTTSSource> prebakedTtsSource_;
    std::unique_ptr<audio::PrebakedTTSSource> vocalGuitarSource_;
    std::unique_ptr<audio::AppleTTSSource>    appleTtsSource_;
    std::unique_ptr<audio::TTSPrewarmer>      applePrewarmer_;
    std::unique_ptr<audio::PiperTTSSource>    piperTtsSource_;
    std::unique_ptr<audio::TTSPrewarmer>      piperPrewarmer_;
    std::unique_ptr<audio::PhonemeExtractor>  phonemeExtractor_;
    // Talk "one word at a time" (and the fallback when word marks don't
    // match the typed words). Created with the Apple source.
    std::unique_ptr<audio::PerWordSynth>      perWordSynth_;
    std::string                                currentTtsClipKey_;  // audio thread perspective (only mutated via message-thread callAsync)
    std::atomic<int> lastResolvedSource_ {0};  // 0 none,1 prebaked,2 apple,3 piper
    std::atomic<int> micRoutingSource_   {0};  // 0 none,1 sidechain,2 ch2,3 self-mod
    std::atomic<float> micCaptureGain_   {4.0f};  // +12 dB default (helps quiet mics)

    // When the ConversationEngine produces an LLM reply, the worker thread
    // pushes the text here and the SayPanel timer picks it up on the message
    // thread — populates the textbox AND fires the Say flow so the response
    // is synthesized + installed into the note-stepped player. Result: the
    // user plucks notes to speak the LLM reply word-by-word.
    mutable std::mutex pendingAutoSayMutex_;
    std::string        pendingAutoSay_;

    // When the user types into the Say textbox and the typed clip is
    // installed via tryInstallSayText, the WordReadout should show the
    // typed text — NOT the scene's default text. Stored on the message
    // thread; read via activeSceneWords(). Cleared on scene change.
    std::string      currentSayText_;
    int                                        lastSeenSceneId_ = -1;  // audio thread

    // Host-MIDI scene control (plugin only). processBlock stores a pending
    // scene id (audio thread, lock-free); HostMidiPoller applies it on the
    // message thread (activateScene is message-thread API). Standalone uses
    // MidiRouter instead, so this stays inert there.
    std::atomic<int> pendingHostScene_ {-1};
    std::atomic<bool> pendingPitchSingingToggle_ {false};
    class HostMidiPoller;
    std::unique_ptr<HostMidiPoller> hostMidiPoller_;

    // Silence watchdog. The audio thread bumps audioBlockCounter_ each block
    // and tracks how many consecutive blocks have had input present but
    // output silent. A message-thread timer reads both, logs once on rising
    // edge ("audio silent with input present" / "audio thread stopped"), and
    // re-arms only after a cooldown. Zero overhead on the audio path: two
    // relaxed atomic ops per block, no allocations.
    std::atomic<std::uint64_t> audioBlockCounter_ {0};
    std::atomic<int>           silenceBlockStreak_ {0};
    class SilenceWatchdog;
    std::unique_ptr<SilenceWatchdog> silenceWatchdog_;

    // ---- Host-visible parameters (AU / AUv3 parameter tree, Logic automation) ----
    // The iPhone app's Speak screen drives the plugin through these. Kept in step
    // both ways by ParameterSync (message thread, 15 Hz): a host change is applied
    // to the scene engine; a change made in the plugin UI or by MIDI is written
    // back to the parameter.
public:
    static constexpr int kMaxSceneId = 16;
    // Scenes behind the simple screen's three modes.
    static constexpr int kSceneSing = 12, kSceneTalk = 10, kSceneSynth = 15, kSceneKit = 16;
    static constexpr int kMaxVoiceIndex = 3;
    static constexpr int kNumVowels = 5;   // ah eh ee oh oo (sung scenes 11/12)
private:
    juce::AudioParameterInt*   sceneParam_       = nullptr;
    juce::AudioParameterInt*   voiceParam_       = nullptr;
    juce::AudioParameterBool*  vowelParams_[kNumVowels] {};
    juce::AudioParameterFloat* sensitivityParam_ = nullptr;
    juce::AudioParameterFloat* volumeParam_      = nullptr;   // dB, output volume (not saved in packs)
    juce::AudioParameterBool*  bypassParam_      = nullptr;   // raw input straight to the output (not saved)
    juce::AudioParameterFloat* mixParam_         = nullptr;   // 0..1 wet, per pack; reset to the scene's on scene change
    juce::AudioParameterChoice* synthSoundParam_ = nullptr;
    std::array<juce::AudioParameterFloat*, 7> synthParams_ {};  // tone, drive, glide, space, wah, talk, sub
    juce::AudioParameterFloat* talkVowelParam_  = nullptr;   // talk box (G12a): 0 EE .. 1 OO
    juce::AudioParameterFloat* talkMouthParam_  = nullptr;   // 0 closed .. 1 open
    juce::AudioParameterBool*  talkManualParam_ = nullptr;   // pad / pedal drive the mouth (else picking)
    bool talkGesture_ = false;                               // message thread
    float lastVolumeGain_ = 1.0f;
    std::vector<float> rawScratch_;   // input before the graph, for bypass
    float bypassMix_ = 0.0f;          // 0 processed .. 1 raw input (audio thread)
    std::vector<audio::TTSClipPtr> sungBankForUi_;

    // ---- Replay last note (audio thread state) ---------------------------
    void captureAndReplay_(float* mono, int numSamples) noexcept;
    void recordInput_(const float* mono, int numSamples) noexcept;
    void captureProcess_(float* mono, int numSamples) noexcept;      // before the sound engine
    void captureAfterGraph_(float* out, int numSamples) noexcept;    // after it, before volume
    std::vector<float> takeBuf_, wetBuf_, overlay_;
    std::atomic<int>  takeLen_ {0}, takePos_ {0}, takeVersion_ {0}, wetLen_ {0};
    std::atomic<int>  capMode_ {0};
    int recBlockStart_ = 0, recBlockN_ = 0, overlayN_ = 0;           // audio thread only
    int recSrcOffset_ = 0;                                           // take starts mid-block (after a count-in)
    std::atomic<int>    armState_ {0}, countInLeft_ {0}, regionStart_ {0}, regionEnd_ {0}, clickCount_ {0};
    std::atomic<bool>   metroOn_ {false}, clickOnPlayback_ {true};
    std::atomic<double> metroBpm_ {100.0};
    int   beatSamples_() const noexcept;
    // Pre-roll: the last ~120 ms before the first note, dry and heard (audio thread).
    std::vector<float> dryRing_, wetRing_;
    int   ringPos_ = 0, ringFill_ = 0;
    bool  ringPushWet_ = false;
    std::atomic<bool> ringReset_ {false};
    float noiseFloor_ = 0.002f;
    // Clicks: precomputed (accent / other beats); clock = samples from the take's start.
    std::vector<float> clickAccent_, clickBeat_;
    bool  clickOn_ = false;
    long long clickClock_ = 0;
    std::atomic<bool> takeRec_ {false}, takePlay_ {false}, capLoop_ {false};
    std::vector<float> recBuf_;
    std::atomic<int>  recPos_ {0}, recLimit_ {0};
    std::atomic<bool> recOn_ {false};
    double recSampleRate_ = 48000.0;
    std::array<std::vector<float>, 2> capBuf_;     // double buffer: one being written, one = last note
    std::array<int, 2> capLen_ {0, 0};
    int   capWriting_ = -1;                        // buffer index being written, -1 = idle
    int   capPos_ = 0;
    std::atomic<int> lastCapture_ {-1};
    std::vector<float> fallbackE2_;                // plucked E2 (Karplus-Strong), made in prepareToPlay
    float capEnvFast_ = 0.0f, capEnvSlow_ = 0.0f, capEnvAtk_ = 0.0f, capEnvRelFast_ = 0.0f, capEnvRelSlow_ = 0.0f;
    int   quietSamples_ = 0, capRefractory_ = 0;
    std::atomic<bool> replayRequest_ {false};
    const float* replaySrc_ = nullptr;
    // Slice preview: clips are kept alive in a small ring so the audio thread
    // never reads freed memory; pointer + length handed over through atomics.
    std::array<audio::TTSClipPtr, 4> previewHold_ {};
    int previewHoldIdx_ = 0;
    std::atomic<const float*> previewPtr_ {nullptr};
    std::atomic<int> previewLen_ {0}, previewSeq_ {0};
    int previewSeqSeen_ = 0, previewPos_ = 0, previewCurLen_ = 0;
    const float* previewCur_ = nullptr;
    int   replayLen_ = 0, replayPos_ = -1;
    int           appliedScene_       = -1;
    int           appliedVoice_       = -1;
    std::uint32_t appliedVowelMask_   = 0x1F;
    float         appliedSensitivity_ = 0.0f;
    void createHostParameters_();
    // True once a synth sound was restored or picked (message thread only):
    // from then on entering the Synth scene keeps it instead of loading the
    // scene's default preset.
    bool synthChosen_ = false;
    void syncHostParameters_();
    class ParameterSync;
    std::unique_ptr<ParameterSync> parameterSync_;

    // Conversational AI subsystem.
    std::unique_ptr<ai::AppPreferences>     prefs_;
    // MUST stay declared above personas_: PersonaRegistry holds a raw
    // KnowledgeDoc* and members destruct in reverse declaration order, so
    // personas_ tears down (dropping the pointer) before sessionQaDoc_ is
    // destroyed.
    // Lives next to personas_; KnowledgeDoc is mtime-cached so the
    // running app picks up edits to the source .md without a rebuild.
    ai::KnowledgeDoc sessionQaDoc_ {
        juce::File(juce::String(AssetLocator::resolveForRead(
            "personas/session_qa.md")))
    };
    ai::PersonaRegistry                     personas_;
    ai::ConversationBuffer                  convBuf_;
    ai::JuceHttpTransport                   http_;
    std::unique_ptr<ai::WhisperTranscriber> whisper_;
    // shared_ptr (not unique_ptr) so rebuildLlmClient() can swap to a new
    // client while the ConversationEngine worker thread may still be inside
    // llm_->generate(). The engine takes its own shared_ptr; the old client
    // stays alive until that worker call returns.
    std::shared_ptr<ai::ILlmClient>         llm_;
    // Default LLM = local Ollama llama3.2 (zero-dep, no API key required, runs
    // entirely off-machine state). Scene 4 is the only LLM-using scene today,
    // and the user wants it usable out of the box without first opening the
    // AI Settings panel to pick a model.
    std::string                             selectedModelId_ {"ollama:llama3.2"};
    ai::PersonaId                           currentPersonaId_ {ai::PersonaId::Interviewer};
    std::unique_ptr<ai::ConversationEngine> engine_;

    // Persistent named-lyric store. Lives under
    // ~/Library/Application Support/Guitar Speech/songs/<name>.txt.
    app::SongStore                          songStore_ {
        juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile(guitar_dsp::kProductName).getChildFile("songs")
    };

    void rebuildLlmClient();   // re-create llm_ based on selectedModelId_

    TtsStatusBar* ttsStatusBar_ = nullptr;
    SayPanel*     sayPanel_     = nullptr;

    // 50 ms output fade armed by voice-pack swaps.
    std::atomic<int>  voicePackSwapFadeSamples_ {0};
    std::atomic<bool> voicePackSwapFadeArmed_   {false};
    // AUDIO THREAD ONLY: written only inside processBlock after the
    // armed-flag is consumed. Not atomic.
    int               voicePackSwapFadeCounter_ = 0;
    // AUDIO THREAD ONLY: written only inside processBlock after the
    // armed-flag is consumed. Not atomic.
    int               voicePackSwapFadeTotal_   = 0;  // captured once at arm-time

    // Per-vowel enabled mask for sung-vowel scenes (11 + 12). Mirrors into
    // both ClipBankPlayers (the modulator path used by scene 11 and the one
    // owned by SungDirectPath for scene 12). Persisted via PluginState.
    std::atomic<std::uint32_t> sungVowelMask_ {0x1Fu};

    // Attempts to load scene.gspeakPath via GspeakBundle and install the
    // resulting clip. Returns true if the bundle loaded successfully and
    // the scene-activation path should skip the normal TTS dispatch.
    // Used only when scene.gspeakAutoLoad is true; the manual Load
    // button (WaveformView) calls into the bundle reader directly.
    bool tryAutoLoadGspeak_(const scenes::Scene& scene);

    // Splits a master TTSClip (containing multiple phoneme entries) into a
    // vector of per-grain TTSClipPtrs, one per phoneme. Each sub-clip carries
    // the phoneme's bankKey + anchorPitchHz (populated by GspeakBundle::read
    // per-phoneme). Empty bankKey falls back to a vowel-label heuristic.
    // Used by tryAutoLoadGspeak_ when scene.directShift.enabled == true.
    std::vector<audio::TTSClipPtr>
    splitMasterClipIntoBank_(audio::TTSClipPtr master);
};

} // namespace guitar_dsp
