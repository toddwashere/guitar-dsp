#include "OnsetDetector.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

void OnsetDetector::prepare(double sampleRate) noexcept {
    sampleRate_ = sampleRate;
    const double releaseMs = 30.0;
    releaseCoef_ = static_cast<float>(std::exp(-1.0 / (sampleRate * releaseMs / 1000.0)));
    recentCoef_  = static_cast<float>(std::exp(-1.0 / (sampleRate * 3.0)));   // ~3 s memory
    slowCoef_    = static_cast<float>(std::exp(-1.0 / (sampleRate * 0.015)));  // 15 ms
    setDebounceMs(80.0f);
    reset();
}

void OnsetDetector::reset() noexcept {
    env_ = 0.0f;
    armed_ = true;
    peakSinceOnset_ = 0.0f;
    trough_ = 0.0f;
    recentPeak_ = 0.0f;
    ringArmed_ = false;
    slowEnv_ = 0.0f;
    sinceOnset_ = debounceSamples_;   // allow an onset immediately
}

void OnsetDetector::setDebounceMs(float ms) noexcept {
    debounceSamples_ = static_cast<int>(ms * 0.001 * sampleRate_);
    if (debounceSamples_ < 1) debounceSamples_ = 1;
}

void OnsetDetector::setAdaptive(bool on, float belowPeakDb, float floorDb) noexcept {
    adaptive_   = on;
    adaptRatio_ = std::pow(10.0f, -belowPeakDb * 0.05f);
    adaptFloor_ = std::pow(10.0f, floorDb * 0.05f);
}

bool OnsetDetector::processSample(float x) noexcept {
    const float a = std::isfinite(x) ? std::fabs(x) : 0.0f;
    env_ = (a > env_) ? a : (env_ * releaseCoef_);   // instant attack, exp release
    slowEnv_ = slowCoef_ * slowEnv_ + (1.0f - slowCoef_) * env_;

    if (sinceOnset_ < debounceSamples_) ++sinceOnset_;

    float attack = attackThresh_;
    if (adaptive_) {
        recentPeak_ = env_ > recentPeak_ ? env_ : recentPeak_ * recentCoef_;
        attack = std::min(attackThresh_, std::max(adaptFloor_, recentPeak_ * adaptRatio_));
    }

    bool onset = false;
    if (armed_) {
        trough_ = std::min(trough_, env_);
        // Armed from a ringing string: only a sharp attack counts (a pluck jumps
        // well above the 15 ms smoothed level; two strings beating or a tremolo
        // swell rise slowly and don't).
        const bool sharp = !ringArmed_ || env_ >= 1.6f * slowEnv_;
        if (env_ >= attack && env_ >= 2.0f * trough_ && sharp && sinceOnset_ >= debounceSamples_) {
            onset = true;
            armed_ = false;
            sinceOnset_ = 0;
            peakSinceOnset_ = env_;
        }
    } else {
        peakSinceOnset_ = std::max(peakSinceOnset_, env_);
        const float rearmAt = std::min(rearmThresh_, attack * 0.4f);   // hysteresis under the threshold in use
        if (env_ <= rearmAt) {
            armed_ = true;
            ringArmed_ = false;
            trough_ = env_;
        } else if (sinceOnset_ >= debounceSamples_ && env_ <= 0.5f * peakSinceOnset_) {
            armed_ = true;   // ringing string: a fresh pluck must rise 6 dB from here, sharply
            ringArmed_ = true;
            trough_ = env_;
        }
    }
    return onset;
}

} // namespace guitar_dsp::audio
