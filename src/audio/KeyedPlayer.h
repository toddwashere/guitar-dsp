#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "NewNoteDetector.h"
#include "OnsetDetector.h"
#include "TTSClip.h"

namespace guitar_dsp::audio {

// Speak Kit playback (design doc §22): sounds mapped to notes.
//
// On each picked note (onset), waits briefly for a confident pitch, then plays
// the sound mapped to that note. A sound can "follow my pitch" (resampled so
// its root lands on the played note) or "play as recorded". Notes with no
// sound do what the kit says: let the guitar through (default), play the
// nearest sound pitched or as recorded, or stay silent.
//
// The guitar pass-through is mixed into this player's own output, so the
// kit's mix can stay fully wet. Real-time safe: maps are swapped by pointer.
class KeyedPlayer {
public:
    enum class Unmapped : int { Guitar = 0, NearestPitched = 1, NearestAsIs = 2, Silent = 3 };

    struct Sound {
        std::string name;
        TTSClipPtr  clip;          // mono at the engine rate
        int         lo = 40, hi = 40;   // MIDI range (inclusive)
        int         root = 40;     // pitch the recording was made at
        bool        followPitch = true;
        float       gain = 1.0f;
        // Kit format v2 (design doc §24).
        double      loopStart = -1.0, loopEnd = -1.0;   // sustain loop in clip samples (-1 none)
        int         gm = -1;           // GM percussion key (drum kits)
        int         chokeGroup = -1;   // sounds in the same group cut each other (hi-hats)
        bool hasLoop() const noexcept { return loopStart >= 0.0 && loopEnd > loopStart; }
    };
    struct Map {
        std::vector<Sound> sounds;
        Unmapped unmapped = Unmapped::Guitar;
        float tone = 1.0f;    // 1 = open; lower = darker (low-pass 20 kHz .. 1.2 kHz)
        float wah  = 0.0f;    // "plunger mute": each note opens then closes with your playing
        bool  glide = false;  // slides & bends: the playing sound follows your exact pitch
        float glideMs = 12.0f;      // how quickly it follows (theremin swoops: ~70 ms)
        bool  legato = false;       // a new pluck keeps the playing sound going (no restart)
        bool  followLevel = false;  // the sound's volume follows your strings (mute = silence)
        bool  letRing = false;      // notes overlap (let-ring riffs); the newest pluck is found
                                    // by what changed, not by the loudest string
        bool  sustainHold = false;  // sounds with a loop keep looping while the string rings
        float releaseMs = 150.0f;   // fade when a looping sound is released (strings muted / quiet)
        bool  oneShot = false;      // drum kits: every hit rings out to its end (a crash under the
                                    // next kick); only choke groups and the voice limit cut sounds
        std::vector<int> riff;      // G26 "riff" kits: each pluck plays the next of these notes
                                    // (MIDI), whatever was played; wraps at the end. Riff kits
                                    // ignore letRing, glide and note changes; notes play out.
    };

    KeyedPlayer() = default;
    ~KeyedPlayer();

    void prepare(double sampleRate, int blockSize);
    void reset();

    // Message thread. Installs a new map; the previous one is freed once the
    // audio thread has stopped using it.
    void setMap(Map m);
    std::shared_ptr<const Map> map() const;      // message thread copy for the UI

    void setOnsetSensitivityDb(float dB) noexcept;
    void setOnsetAdaptive(bool on) noexcept { onset_.setAdaptive(on); }   // G26

    // Audio thread. detectedMidi < 0 = no pitch yet.
    // detectedHz (optional) is the tracker's exact frequency, used for glide.
    void process(const float* guitarIn, int detectedMidi, float* out, std::size_t n,
                 float detectedHz = 0.0f) noexcept;

    // UI: last triggered sound index (-1 none) and note.
    int lastSoundIndex() const noexcept { return lastSound_.load(std::memory_order_relaxed); }
    int lastNoteMidi() const noexcept   { return lastNote_.load(std::memory_order_relaxed); }
    int startCount() const noexcept     { return starts_.load(std::memory_order_relaxed); }   // tests/UI
    int retuneCount() const noexcept    { return retunes_.load(std::memory_order_relaxed); }

    // Pure helper (unit-testable): which sound plays for `midi`, and the playback
    // rate. Returns -1 when the note plays the guitar or nothing.
    static int pick(const Map& m, int midi, double& rateOut);
    // Which sound has GM percussion key `gmKey` (35-81), -1 none. For MIDI drum
    // parts later; the guitar reaches the same sounds through lo/hi.
    static int findGm(const Map& m, int gmKey);

private:
    struct Voice {
        const Sound* sound = nullptr;
        double pos = 0.0, rate = 1.0;
        float  gain = 0.0f, fade = 1.0f, fadeStep = 0.0f;   // fadeStep < 0: fading out
        int    midi = -1;
        unsigned age = 0;                                   // start order (let ring: steal oldest)
        bool   loop = false;                                // looping its sustain (hold kits)
        bool   wrapped = false;                             // has gone round the loop at least once
        bool   active() const { return sound != nullptr; }
    };
    void start_(int midi) noexcept;
    void changeNote_(int midi) noexcept;     // pitch moved with no new pluck
    bool relativeOnset_(float x) noexcept;
    bool attackOnset_(float x) noexcept;     // pick-attack (high-frequency) onsets
    bool lowOnset_(float x) noexcept;        // low-band onsets (soft low-string plucks)
    bool startedWithin_(int midi, double samples) const noexcept;
    bool sounding_(int midi) const noexcept;

    double sampleRate_ = 48000.0;
    // Glide pitch guard (G26): tapped or muted strings give brief junk pitch
    // readings; a pitch-following kit (theremin) would squeal up to them.
    float steadyGlideHz_(float hz, std::size_t n) noexcept;
    double glideHz_ = 0.0, pendingHz_ = 0.0;
    // Output limiter (G26): several ringing notes add up past full scale and
    // clipped. Fast attack, ~150 ms release, ceiling -1 dBFS; one note is untouched.
    float limEnv_ = 0.0f, limAtk_ = 0.0f, limRel_ = 0.0f;
public:
    float limiterGain() const noexcept { return limGainOut_.load(std::memory_order_relaxed); }   // tests / UI
private:
    std::atomic<float> limGainOut_ {1.0f};
    std::size_t riffPos_ = 0;
    long long riffLastStart_ = -1;
    std::atomic<int> riffStep_ {0};   // UI: which riff note plays next
public:
    int  riffStep() const noexcept { return riffStep_.load(std::memory_order_relaxed); }
    void restartRiff() noexcept { riffRestart_.store(true, std::memory_order_relaxed); }
private:
    std::atomic<bool> riffRestart_ {false};
    std::size_t pendingSamples_ = 0;
    OnsetDetector onset_;

    // Map handoff.
    mutable std::mutex mapMutex_;                       // message thread only
    std::vector<std::shared_ptr<const Map>> owned_;     // keeps maps alive
    std::shared_ptr<const Map> latest_;
    std::atomic<const Map*> want_ {nullptr};
    std::atomic<const Map*> inUse_ {nullptr};
    const Map* active_ = nullptr;                       // audio thread

    std::array<Voice, 8> voices_ {};    // 2 in use normally; up to 8 when notes ring
    unsigned voiceSeq_ = 0;
#ifdef KP_DEBUG
    double dbgPos_ = 0.0;
#endif
    NewNoteDetector newNote_;
    int quietSamples_ = 0, muteHold_ = 0, sinceRingOnset_ = 1 << 20, ringLockout_ = 0;
    // Pick-attack detector: energy of the first difference (high frequencies)
    // in 5 ms frames vs the average of the previous 40 ms.
    float hfPrevX_ = 0.0f, hfAcc_ = 0.0f;
    int   hfCount_ = 0, hfFrame_ = 256, hfSince_ = 1 << 20, hfDebounce_ = 0;
    std::array<float, 8> hfHist_ {};
    int   hfHistPos_ = 0;
    float hfLastTrig_ = 0.0f;   // energy at the last attack (a much bigger one may follow a scrape)
    float lowLp_ = 0.0f, lowAcc_ = 0.0f, lowCoef_ = 0.0f;
    int   lowCount_ = 0, lowSince_ = 1 << 20, lowHistPos_ = 0;
    std::array<float, 8> lowHist_ {};
    struct Recent { int midi = -1; long long at = 0; };
    std::array<Recent, 16> recent_ {};
    int   recentPos_ = 0, legatoNeed_ = 0, legatoLast_ = -1;
    long long clock_ = 0;
    float muteFadeStep_ = 0.0f;
    int   pendingOnsetSamples_ = -1;   // counting down while waiting for a pitch
    int   maxWaitSamples_ = 0;
    int   currentMidi_ = -1;
    bool  guitarThrough_ = true;
    float guitarGain_ = 1.0f, guitarTarget_ = 1.0f, guitarStep_ = 0.0f;

    // Note timing (bug: half steps jumped between four sounds). After a pluck
    // the tracker still reports the previous note for a few tens of ms, so
    // we wait for a fresh, steady reading; a steady change with no pluck
    // bends the playing sound (or switches if another sound owns the note).
    int   stableNote_ = -1, stableSamples_ = 0, staleNote_ = -1, prevBlockMidi_ = -1;
    int   minWait_ = 0, stableNeed_ = 0, repeatWait_ = 0, changeNeed_ = 0;
    float fastEnv_ = 0.0f, slowEnv_ = 0.0f, fastRel_ = 0.0f, slowAtk_ = 0.0f, slowRel_ = 0.0f;
    bool  relArmed_ = true;
    int   sinceRelOnset_ = 1 << 20, relDebounce_ = 0;
    int   playingSound_ = -1;
    float noteEnvPeak_ = 0.0f, wahOpen_ = 0.0f, wahOpenStep_ = 0.0f;
    float wahFollow_ = 0.0f, wahSmooth_ = 0.0f;           // smoothed plunger position
    float followAtk_ = 0.0f, followRel_ = 0.0f, wahSm_ = 0.0f;
    float fadeOutStep_ = 0.0f, fadeInStep_ = 0.0f, chokeStep_ = 0.0f;
    int   quietAll_ = 0;              // samples the strings have been quiet (any kit)
    float glideCoef_ = 0.0f;
    float levelFollow_ = 0.0f, levelAtk_ = 0.0f, levelRel_ = 0.0f;
    struct Svf {   // TPT state-variable low-pass
        float ic1 = 0.0f, ic2 = 0.0f;
        float lp(float x, float g, float k) noexcept {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            return v2;
        }
    };
    Svf toneF_, toneF2_, wahF_;

    std::atomic<int> lastSound_ {-1}, lastNote_ {-1}, starts_ {0}, retunes_ {0};
};

} // namespace guitar_dsp::audio
