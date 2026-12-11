#pragma once

#include "OnsetDetector.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Carousel.h"
#include "ChannelVocoder.h"
#include "InputStage.h"
#include "Limiter.h"
#include "MicShaper.h"
#include "Mixer.h"
#include "ClipBankPlayer.h"
#include "NoteSteppedTTSPlayer.h"
#include "PhonemeSteppedTTSPlayer.h"
#include "PitchTrackedCarrier.h"
#include "RaveSynthesizer.h"
#include "SungDirectPath.h"
#include "GuitarSynth.h"
#include "KeyedPlayer.h"
#include "TTSClipPlayer.h"

namespace guitar_dsp::audio {

// The top-level audio processing graph.
//   InputStage -> dry path -> Mixer -> Output
//                          -> TTSClipPlayer -> ChannelVocoder -> wet path -> Mixer
// All buffers used internally are sized at prepare() time; processing is
// allocation-free.
class AudioGraph {
public:
    AudioGraph();

    void prepare(double sampleRate, int blockSize);
    void reset();

    void process(const float* in, float* out, std::size_t numSamples);

    InputStage& input() { return inputStage_; }

    // Onset-detector sensitivity (dBFS). Broadcasts to every player that
    // triggers off guitar onsets — ClipBankPlayer (scenes 2 & 11), the one
    // inside SungDirectPath (scene 12), NoteSteppedTTSPlayer (scenes 1 & 6),
    // PhonemeSteppedTTSPlayer, and FormantModulator. Lower (more negative)
    // = more sensitive; default -32 dBFS matches OnsetDetector's defaults.
    void  setOnsetSensitivityDb(float dB) noexcept;
    // Adaptive trigger (G26): every onset-driven player also triggers on
    // plucks within 20 dB of the player's recent loudest (floor -54 dBFS).
    void  setOnsetAdaptive(bool on) noexcept;
    bool  onsetAdaptive() const noexcept { return onsetAdaptive_.load(std::memory_order_relaxed); }
    float onsetSensitivityDb()      const noexcept {
        return onsetSensitivityDb_.load(std::memory_order_relaxed);
    }
    Mixer& mixer() { return mixer_; }
    Limiter&       limiter()       { return limiter_; }
    const Limiter& limiter() const { return limiter_; }
    TTSClipPlayer& ttsClipPlayer() { return ttsClipPlayer_; }
    NoteSteppedTTSPlayer& noteSteppedPlayer() { return noteSteppedPlayer_; }
    const NoteSteppedTTSPlayer& noteSteppedPlayer() const { return noteSteppedPlayer_; }
    PhonemeSteppedTTSPlayer& phonemeSteppedPlayer() { return phonemeSteppedPlayer_; }
    const PhonemeSteppedTTSPlayer& phonemeSteppedPlayer() const { return phonemeSteppedPlayer_; }
    ClipBankPlayer& clipBankPlayer() { return clipBankPlayer_; }
    const ClipBankPlayer& clipBankPlayer() const { return clipBankPlayer_; }
    ChannelVocoder& vocoder() { return vocoder_; }
    Carousel& carousel() { return carousel_; }
    SungDirectPath&       sungDirectPath()       { return sungDirectPath_; }
    const SungDirectPath& sungDirectPath() const { return sungDirectPath_; }
    GuitarSynth&          guitarSynth()          { return guitarSynth_; }
    KeyedPlayer&          keyedPlayer()          { return keyedPlayer_; }
    const KeyedPlayer&    keyedPlayer()    const { return keyedPlayer_; }
    const GuitarSynth&    guitarSynth()    const { return guitarSynth_; }

    enum class WetSource { Vocoder, Carousel, SungDirect, Rave, Synth, Keyed };
    // Message-thread: choose which branch feeds the Mixer's wet input.
    void setWetSource(WetSource s) noexcept {
        wetSource_.store(static_cast<int>(s), std::memory_order_relaxed);
    }
    WetSource wetSource() const noexcept {
        return static_cast<WetSource>(wetSource_.load(std::memory_order_relaxed));
    }

    // UI-facing mirror of RaveBranchStatus (insulates callers from RaveSynthesizer.h).
    enum class RaveStatusForUI { Loading, Loaded, Unavailable, Stalled };

    // Load the RAVE ONNX model. Non-blocking: triggers background load;
    // reports Unavailable gracefully if the file doesn't exist (T14).
    void loadRaveModel(const std::string& onnxPath);
    // Runtime swap from the RavePanel model picker. Joins+respawns the
    // inference worker with the new model. Unlike loadRaveModel, this is
    // intended for explicit UI-triggered swaps, not host lifecycle.
    void swapRaveModel(const std::string& onnxPath);

    // RAVE parameter setters — message thread, atomic writes.
    void setRaveGateDb(float db)  noexcept { rave_.setGateDb(db); }
    void setRavePresence(float a) noexcept { rave_.setPresence(a); }
    void setRaveDriveDb(float db) noexcept { rave_.setDriveDb(db); }
    void setRaveDryWet(float w)   noexcept { raveDryWet_.store(w, std::memory_order_relaxed); }

    // RAVE diagnostic readouts.
    RaveStatusForUI raveStatusForUI() const noexcept;
    float raveInputRms()     const noexcept { return rave_.inputRms(); }
    float raveOutputRms()    const noexcept { return rave_.outputRms(); }
    float raveInferenceMs()  const noexcept { return rave_.inferenceMs(); }

    // reserved — not currently wired
    // 4-arg process overload: sidechain parameter is reserved for future use (pass nullptr).
    // Provided so the RAVE integration test can match the brief's call pattern
    // without breaking existing 3-arg callers.
    void process(const float* in, const float* unusedSidechain,
                 float* out, std::size_t numSamples) {
        (void)unusedSidechain;
        process(in, out, numSamples);
    }

    enum class ModulatorSource { Linear, NoteStepped, ClipBank, Mic };
    // Message-thread: choose which TTS player feeds the vocoder modulator.
    void setModulatorSource(ModulatorSource s) noexcept {
        modulatorSource_.store(static_cast<int>(s), std::memory_order_relaxed);
    }

    // Which speech player is active when ModulatorSource is NoteStepped.
    // Default = NoteStepped (v1 back-compat). PhonemeStepped activates v2.
    enum class ActiveSpeechPlayer { NoteStepped, PhonemeStepped };
    void setActiveSpeechPlayer(ActiveSpeechPlayer p) noexcept {
        activeSpeechPlayer_.store(static_cast<int>(p), std::memory_order_relaxed);
    }
    ActiveSpeechPlayer activeSpeechPlayer() const noexcept {
        return static_cast<ActiveSpeechPlayer>(
            activeSpeechPlayer_.load(std::memory_order_relaxed));
    }

    // Audio thread (called once per block from PluginProcessor::processBlock
    // BEFORE AudioGraph::process). Stores the mic samples for use by the Mic
    // modulator branch in process(). Truncates if numSamples > prepared block.
    // Pass nullptr to clear (and zero the level meter). RT-safe.
    void setMicBlock(const float* mono, std::size_t numSamples) noexcept;

    // --- Diagnostic isolation toggles -----------------------------------
    // For troubleshooting vocoder intelligibility by ear. Message-thread
    // setters, audio-thread reads; all allocation/lock-free.
    //   BypassVocoder: route the raw modulator (TTS) straight to the wet
    //                  bus, skipping the vocoder — confirms the source.
    //   NoiseCarrier:  replace the guitar carrier with broadband white
    //                  noise — confirms whether the sparse guitar carrier
    //                  is what's starving the formants.
    //   SibilanceOff:  force the vocoder's sibilance/noise path to zero —
    //                  confirms whether that path is the "maraca" sound.
    void setDiagBypassVocoder(bool on) noexcept { diagBypassVocoder_.store(on, std::memory_order_relaxed); }
    void setDiagNoiseCarrier(bool on)  noexcept { diagNoiseCarrier_.store(on,  std::memory_order_relaxed); }
    void setDiagSibilanceOff(bool on)  noexcept { diagSibilanceOff_.store(on,  std::memory_order_relaxed); }
    bool diagBypassVocoder() const noexcept { return diagBypassVocoder_.load(std::memory_order_relaxed); }
    bool diagNoiseCarrier()  const noexcept { return diagNoiseCarrier_.load(std::memory_order_relaxed); }
    bool diagSibilanceOff()  const noexcept { return diagSibilanceOff_.load(std::memory_order_relaxed); }

    // --- Live vocoder controls (message thread) -------------------------
    // Makeup gain (linear) + broadband carrier floor live on the vocoder;
    // sibilance base lives here because the SibilanceOff diagnostic overrides
    // it per block. These drive the VocoderPanel sliders.
    void setVocoderMakeup(float linear) noexcept { vocoder_.setOutputGain(linear); }
    void setVocoderCarrierNoise(float mix) noexcept { vocoder_.setCarrierNoise(mix); }
    void setVocoderSibilance(float v) noexcept {
        vocoderSibilance_.store(v, std::memory_order_relaxed);
    }
    float vocoderMakeup() const noexcept { return vocoder_.outputGain(); }
    float vocoderCarrierNoise() const noexcept { return vocoder_.carrierNoise(); }
    float vocoderSibilance() const noexcept { return vocoderSibilance_.load(std::memory_order_relaxed); }

    // "Speak clearly" mode — per-scene crossfade 0..1 between the vocoded wet
    // signal (0, current behavior) and the raw TTS modulator (1, the unvocoded
    // speech). At 1 the guitar still mixes in via the Mixer's dryWet — so you
    // hear "dry TTS over the wet guitar." Foundation for the conversational-AI
    // direction, where the AI voice needs to be intelligible.
    void setClarity(float c) noexcept {
        clarity_.store(std::clamp(c, 0.0f, 1.0f), std::memory_order_relaxed);
    }
    float clarity() const noexcept { return clarity_.load(std::memory_order_relaxed); }

    // Pitch-tracked singing carrier. When ON, AudioGraph composes the carrier
    // as `guitar + carrierNoise * pitched_saw` (with ChannelVocoder's internal
    // noise floor disabled), so the spoken voice sings the guitar's note.
    // Default OFF — preserves today's behavior exactly.
    void setPitchSinging(bool on) noexcept {
        pitchSinging_.store(on, std::memory_order_relaxed);
    }
    bool pitchSinging() const noexcept {
        return pitchSinging_.load(std::memory_order_relaxed);
    }

    // Forwarders to PitchTrackedCarrier's Sing-mode toggle.
    void setSinging(bool on)  noexcept { pitchCarrier_.setSinging(on); }
    bool singing()      const noexcept { return pitchCarrier_.singing(); }

    // Word-sync mode for note-triggered TTS scenes.
    void setWordSyncMode(WordSyncMode m) noexcept {
        noteSteppedPlayer_.setMode(m);
    }
    WordSyncMode wordSyncMode() const noexcept {
        return noteSteppedPlayer_.mode();
    }

    // Rewind the note-triggered TTS sequence to the start (next onset
    // plays segment/syllable 0). Routes to whichever speech player is
    // currently active so v2 (phoneme-stepped) scenes rewind too.
    // Message thread; RT-safe via pending flag.
    void rewindSpoken() noexcept {
        if (activeSpeechPlayer() == ActiveSpeechPlayer::PhonemeStepped)
            phonemeSteppedPlayer_.rewind();
        else
            noteSteppedPlayer_.rewind();
    }
    void cueSpoken(int n) noexcept {   // next pluck plays slice n (G26)
        if (activeSpeechPlayer() == ActiveSpeechPlayer::PhonemeStepped)
            phonemeSteppedPlayer_.cue(n);
        else
            noteSteppedPlayer_.cue(n);
    }

    // Rewind the clip-bank cursor (Scene 2 / Phase A). Independent of the
    // note-stepped rewind. Message thread; RT-safe via the player's pending flag.
    void rewindClipBank() noexcept { clipBankPlayer_.rewind(); }

    // Latest detected pitch published from the audio thread for the UI. -1
    // midiNote / 0 Hz when unvoiced AND hold-decay has expired.
    int   detectedNoteMidi() const noexcept { return detectedNoteMidi_.load(std::memory_order_relaxed); }

    // Trigger monitor (G26): the signal every onset-driven player listens to,
    // for the UI. takeTriggerPeak() returns the loudest sample since the last
    // call (and resets it); triggerCount() goes up by one per detected
    // onset, using the same thresholds as the players.
    float    takeTriggerPeak() noexcept { return triggerPeak_.exchange(0.0f, std::memory_order_relaxed); }
    unsigned triggerCount() const noexcept { return triggerCount_.load(std::memory_order_relaxed); }
    float detectedCents()    const noexcept { return detectedCents_.load(std::memory_order_relaxed); }
    float detectedHz()       const noexcept { return detectedHz_.load(std::memory_order_relaxed); }

    // Latest mic input peak (linear 0..1) from the most recent setMicBlock()
    // call. Updated whether or not ModulatorSource::Mic is active — drives
    // the always-visible mic meter on VocoderPanel.
    float micPeak() const noexcept { return micPeak_.load(std::memory_order_relaxed); }

private:
    InputStage inputStage_;
    Mixer mixer_;
    Limiter limiter_;
    TTSClipPlayer ttsClipPlayer_;
    NoteSteppedTTSPlayer noteSteppedPlayer_;
    PhonemeSteppedTTSPlayer phonemeSteppedPlayer_;
    ClipBankPlayer clipBankPlayer_;
    ChannelVocoder vocoder_;
    Carousel carousel_;
    SungDirectPath sungDirectPath_;
    GuitarSynth    guitarSynth_;
    KeyedPlayer    keyedPlayer_;
    RaveSynthesizer rave_;
    MicShaper micShaper_;

    std::atomic<int>   wetSource_ {static_cast<int>(WetSource::Vocoder)};
    std::atomic<int>   modulatorSource_ {static_cast<int>(ModulatorSource::Linear)};
    std::atomic<int>   activeSpeechPlayer_ {static_cast<int>(ActiveSpeechPlayer::NoteStepped)};
    std::atomic<float> raveDryWet_ {0.95f};

    // Cached UI-visible value. The broadcast in setOnsetSensitivityDb pushes
    // the threshold into every player's OnsetDetector; this atomic is just
    // for the read-back getter.
    std::atomic<float> onsetSensitivityDb_ {-32.0f};
    std::atomic<bool>  onsetAdaptive_ {false};

    std::atomic<bool> diagBypassVocoder_ {false};
    std::atomic<bool> diagNoiseCarrier_  {false};
    std::atomic<bool> diagSibilanceOff_  {false};
    std::uint32_t     diagNoiseState_ {0x9E3779B9u};  // carrier-noise xorshift state

    std::atomic<float> vocoderSibilance_ {0.3f};  // base sibilance (diag can override to 0)
    std::atomic<float> clarity_ {0.80f};           // "speak clearly" crossfade 0..1
    std::atomic<float> micPeak_ {0.0f};

    std::vector<float> postInputBuffer_;
    std::vector<float> wetBuffer_;
    std::vector<float> carrierBuffer_;   // scratch for the noise-carrier diagnostic
    std::vector<float> drySpeechBuffer_; // raw modulator snapshot for clarity blend
    std::vector<float> micScratchBuffer_;
    std::size_t        micScratchValidSamples_ = 0;

    PitchTrackedCarrier pitchCarrier_;
    std::atomic<bool>   pitchSinging_      {false};
    std::atomic<int>    detectedNoteMidi_  {-1};
    OnsetDetector         triggerMonitor_;
    std::atomic<float>    triggerPeak_  {0.0f};
    std::atomic<unsigned> triggerCount_ {0};
    std::atomic<float>  detectedCents_     {0.0f};
    std::atomic<float>  detectedHz_        {0.0f};
    std::vector<float>  pitchCarrierBuffer_;

    // Wet-path 1-pole LPF on the vocoder output. Catches high-band scratch
    // from any source (saw harmonics that survived the pre-vocoder LPF,
    // sibilance noise, vocoder's own high bands). Applied to wetBuffer_
    // BEFORE the clarity blend so the dry-TTS path stays unfiltered.
    float wetLpfState_ = 0.0f;
    float wetLpfAlpha_ = 0.0f;  // recomputed in prepare() from kWetLpfHz / sampleRate
    static constexpr float kWetLpfHz = 5000.0f;
};

} // namespace guitar_dsp::audio
