#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace guitar_dsp::audio {

// Guitar-as-synth (design doc §21, D21.7: "A + a little B").
//
//   A  shapes the guitar signal itself: squared/fuzzed copy of the string plus
//      a flip-flop sub-octave. No pitch-tracking delay; bends and vibrato come
//      through exactly.
//   B  a pitch-tracked oscillator (saw / square / soft) whose loudness follows
//      the guitar, blended under A for the "pure synth" part.
//
// Both go through one resonant low-pass whose cutoff opens with picking
// strength ("Wah", an envelope filter), an optional vowel/formant filter
// ("Talk", sweeps oo → oh → ah as the note blooms), drive, and a small room
// ("Space"). Pure C++, no allocation or locks in process().
class GuitarSynth {
public:
    // TalkBox (G12a): the guitar itself (no oscillator) through a five-vowel
    // mouth (EE EH AH OH OO) that the player moves: XY pad / pedal (manual), or
    // picking opens it (auto).
    enum class Sound : int { Saw = 0, Square = 1, Soft = 2, Vocal = 3, TalkBox = 4 };
    static constexpr int kSoundCount = 5;

    // All controls are 0..1 unless noted. Settable from any thread.
    struct Settings {
        Sound sound = Sound::Saw;
        float tone  = 0.55f;  // filter base cutoff (dark .. bright)
        float drive = 0.35f;
        float glide = 0.2f;   // 0 .. 1  →  0 .. 250 ms portamento on the B oscillator
        float space = 0.2f;
        float wah   = 0.55f;  // how far picking opens the filter
        float talk  = 0.0f;   // vowel-filter amount
        float sub   = 0.35f;  // sub-octave level
    };

    GuitarSynth();

    void prepare(double sampleRate, int blockSize);
    void reset();

    void setSettings(const Settings& s) noexcept;
    Settings settings() const noexcept;

    // Audio thread. guitarIn: post-input mono guitar. detectedHz: latest pitch
    // (0 = none). Writes numSamples to wetOut (may not alias guitarIn).
    void process(const float* guitarIn, float detectedHz, float* wetOut,
                 std::size_t numSamples) noexcept;

    // Talk-box mouth (TalkBox sound). vowel 0..1 = EE, EH, AH, OH, OO;
    // open 0..1 = closed ("mm") .. wide open. Manual: these drive the mouth,
    // smoothed (~25 ms) so pad and pedal moves never zipper. Auto: picking
    // opens the mouth and sweeps OO -> OH -> AH. Any thread.
    void setMouth(float vowel, float open) noexcept {
        mouthVowel_.store(vowel < 0.0f ? 0.0f : vowel > 1.0f ? 1.0f : vowel, std::memory_order_relaxed);
        mouthOpen_.store(open < 0.0f ? 0.0f : open > 1.0f ? 1.0f : open, std::memory_order_relaxed);
    }
    void setMouthManual(bool manual) noexcept { mouthManual_.store(manual, std::memory_order_relaxed); }
    bool mouthManual() const noexcept { return mouthManual_.load(std::memory_order_relaxed); }
    // Where the mouth is now (after smoothing / auto), for the pad's dot.
    float mouthVowelNow() const noexcept { return vowelNow_.load(std::memory_order_relaxed); }
    float mouthOpenNow() const noexcept { return openNow_.load(std::memory_order_relaxed); }

    // Formant peaks (Hz) for a vowel position 0..1 (EE EH AH OH OO), for tests.
    struct Vowel3 { float f1, f2, f3; };
    static Vowel3 vowelAt(float pos) noexcept;

    // Last envelope value (0..~1), for meters.
    float envelope() const noexcept { return envOut_.load(std::memory_order_relaxed); }

    // Built-in presets (name + settings). Order is stable.
    struct Preset { const char* name; Settings settings; };
    static const std::vector<Preset>& presets();

private:
    struct Svf {  // Simper / Cytomic TPT state-variable filter
        float ic1 = 0.0f, ic2 = 0.0f;
        void reset() { ic1 = ic2 = 0.0f; }
        // Returns low-pass; band-pass in *bp if non-null.
        inline float process(float v0, float g, float k, float* bp = nullptr) {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;
            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            if (bp) *bp = v1;
            return v2;
        }
    };

    struct Comb {
        std::vector<float> buf; std::size_t idx = 0; float store = 0.0f;
        inline float process(float x, float feedback, float damp) {
            const float y = buf[idx];
            store = y * (1.0f - damp) + store * damp;
            buf[idx] = x + store * feedback;
            if (++idx >= buf.size()) idx = 0;
            return y;
        }
    };
    struct Allpass {
        std::vector<float> buf; std::size_t idx = 0;
        inline float process(float x) {
            const float b = buf[idx];
            buf[idx] = x + b * 0.5f;
            if (++idx >= buf.size()) idx = 0;
            return b - x;
        }
    };

    float gFor(float hz) const noexcept;

    double sampleRate_ = 48000.0;

    // Settings (packed into atomics so the UI can change them while playing).
    std::atomic<int>   sound_ {0};
    std::atomic<float> tone_ {0.55f}, drive_ {0.35f}, glide_ {0.2f}, space_ {0.2f},
                       wah_ {0.55f}, talk_ {0.0f}, sub_ {0.35f};

    // Envelope follower.
    float env_ = 0.0f, envAtk_ = 0.0f, envRel_ = 0.0f, envPeak_ = 1e-3f, envPeakRel_ = 0.0f;
    std::atomic<float> envOut_ {0.0f};

    // A path.
    float dcX1_ = 0.0f, dcY1_ = 0.0f;           // DC blocker on input
    float preLp_ = 0.0f, preLpA_ = 0.0f;        // smooth before squaring/zero-crossing
    float subLp1_ = 0.0f, subLp2_ = 0.0f, subPeak_ = 1e-4f;  // tracks the fundamental for the flip-flop
    bool  subState_ = false, lastPositive_ = false;
    float subSmooth_ = 0.0f;

    // B path.
    double phase_ = 0.0;
    float  freq_ = 0.0f;        // smoothed (glided) frequency
    float  heldHz_ = 0.0f;
    float  softLp_ = 0.0f;

    // Talk-box mouth.
    std::atomic<float> mouthVowel_ {0.5f}, mouthOpen_ {1.0f};
    std::atomic<bool>  mouthManual_ {false};
    std::atomic<float> vowelNow_ {0.5f}, openNow_ {1.0f};
    float vowelSmooth_ = 0.5f, openSmooth_ = 1.0f, mouthLp_ = 0.0f;
    float mouthCoefVowel_ = -1.0f, mouthCoefOpen_ = -1.0f;   // where mouthG_/mouthLpA_ were computed
    float mouthG_[3] {0.0f, 0.0f, 0.0f}, mouthLpA_ = 1.0f;

    // Filters.
    Svf main_;
    std::array<Svf, 3> formants_;
    float cutoffSmooth_ = 800.0f;

    // Space.
    std::array<Comb, 4> combs_;
    std::array<Allpass, 2> allpasses_;

    // Output DC blocker.
    float outX1_ = 0.0f, outY1_ = 0.0f;
};

} // namespace guitar_dsp::audio
