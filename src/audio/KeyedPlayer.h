#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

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
    };
    struct Map {
        std::vector<Sound> sounds;
        Unmapped unmapped = Unmapped::Guitar;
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

    // Audio thread. detectedMidi < 0 = no pitch yet.
    void process(const float* guitarIn, int detectedMidi, float* out, std::size_t n) noexcept;

    // UI: last triggered sound index (-1 none) and note.
    int lastSoundIndex() const noexcept { return lastSound_.load(std::memory_order_relaxed); }
    int lastNoteMidi() const noexcept   { return lastNote_.load(std::memory_order_relaxed); }

    // Pure helper (unit-testable): which sound plays for `midi`, and the playback
    // rate. Returns -1 when the note plays the guitar or nothing.
    static int pick(const Map& m, int midi, double& rateOut);

private:
    struct Voice {
        const Sound* sound = nullptr;
        double pos = 0.0, rate = 1.0;
        float  gain = 0.0f, fade = 1.0f, fadeStep = 0.0f;   // fadeStep < 0: fading out
        bool   active() const { return sound != nullptr; }
    };
    void start_(int midi) noexcept;

    double sampleRate_ = 48000.0;
    OnsetDetector onset_;

    // Map handoff.
    mutable std::mutex mapMutex_;                       // message thread only
    std::vector<std::shared_ptr<const Map>> owned_;     // keeps maps alive
    std::shared_ptr<const Map> latest_;
    std::atomic<const Map*> want_ {nullptr};
    std::atomic<const Map*> inUse_ {nullptr};
    const Map* active_ = nullptr;                       // audio thread

    std::array<Voice, 2> voices_ {};
    int   pendingOnsetSamples_ = -1;   // counting down while waiting for a pitch
    int   maxWaitSamples_ = 0;
    int   currentMidi_ = -1;
    bool  guitarThrough_ = true;
    float guitarGain_ = 1.0f, guitarTarget_ = 1.0f, guitarStep_ = 0.0f;

    std::atomic<int> lastSound_ {-1}, lastNote_ {-1};
};

} // namespace guitar_dsp::audio
