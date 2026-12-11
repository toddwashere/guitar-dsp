#pragma once

namespace guitar_dsp::audio {

// Note-attack detector for a clean (pre-effect) guitar signal. A peak
// envelope follower (instant attack, exponential release) plus hysteresis
// (arm / re-arm) and a debounce window. processSample returns true on the
// single sample where an onset fires. Allocation-free.
class OnsetDetector {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void setAttackThreshold(float linear) noexcept { attackThresh_ = linear; }
    void setRearmThreshold(float linear) noexcept  { rearmThresh_ = linear; }
    void setDebounceMs(float ms) noexcept;

    // Adaptive (G26): the attack threshold also drops to `belowPeakDb` under
    // the loudest recent pluck (remembered for a few seconds), never below
    // `floorDb`. Soft players then trigger like loud ones. Off by default.
    void setAdaptive(bool on, float belowPeakDb = 20.0f, float floorDb = -54.0f) noexcept;

    bool processSample(float x) noexcept;

private:
    double sampleRate_   = 48000.0;
    float  env_          = 0.0f;
    float  releaseCoef_  = 0.0f;
    // Default thresholds correspond to -32 dBFS attack, -40 dBFS re-arm
    // (8 dB hysteresis). Tuned for soft fingerstyle plucks on a clean
    // pickup — the previous defaults (-26 / -34 dB) required hard strums
    // to trigger. Overridable per-player via setAttackThreshold/
    // setRearmThreshold.
    float  attackThresh_ = 0.025f;
    float  rearmThresh_  = 0.010f;
    bool   armed_        = true;
    // Re-pluck on a ringing string (G26): re-arm once the level has fallen to
    // half the pluck's peak, then fire only on a real rise (>= 2x the lowest
    // level since re-arming). The plain hysteresis above still works as before.
    float  peakSinceOnset_ = 0.0f;
    float  trough_         = 0.0f;
    bool   ringArmed_      = false;   // armed by the ring path: also needs a sharp attack
    float  slowEnv_        = 0.0f;    // ~15 ms smoothed envelope (attack sharpness)
    float  slowCoef_       = 0.0f;
    // Adaptive threshold state.
    bool   adaptive_       = false;
    float  adaptRatio_     = 0.1f;
    float  adaptFloor_     = 0.002f;
    float  recentPeak_     = 0.0f;
    float  recentCoef_     = 0.0f;
    int    debounceSamples_ = 0;
    int    sinceOnset_      = 0;
};

} // namespace guitar_dsp::audio
