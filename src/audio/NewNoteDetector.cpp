#include "NewNoteDetector.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

namespace {
constexpr int kLo = 40, kHi = 88;   // E2..E6
constexpr double kPi = 3.14159265358979323846;
#ifndef NND_DIP
#define NND_DIP 0.25
#endif
constexpr double kDip = NND_DIP;   // YIN dip threshold
double hzOf(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }
}

void NewNoteDetector::prepare(double sampleRate) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    W_ = 1;
    while (static_cast<double>(W_) < sampleRate_ * 0.040) W_ <<= 1;   // 2048 at 44.1/48 kHz (43 ms)
    N_ = W_ * 4;                                                       // zero-pad for finer bins
    history_.assign(W_, 0.0f);
    after_.assign(W_, 0.0f);
    window_.resize(W_);
    for (std::size_t i = 0; i < W_; ++i)
        window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(W_ - 1)));
    frame_.assign(W_, 0.0f);
    re_.assign(N_, 0.0f); im_.assign(N_, 0.0f);
    twRe_.resize(N_ / 2); twIm_.resize(N_ / 2);
    for (std::size_t k = 0; k < N_ / 2; ++k) {
        twRe_[k] = static_cast<float>(std::cos(-2.0 * kPi * static_cast<double>(k) / static_cast<double>(N_)));
        twIm_[k] = static_cast<float>(std::sin(-2.0 * kPi * static_cast<double>(k) / static_cast<double>(N_)));
    }
    bitrev_.resize(N_);
    std::size_t bits = 0; while ((std::size_t{1} << bits) < N_) ++bits;
    for (std::size_t i = 0; i < N_; ++i) {
        std::size_t r = 0;
        for (std::size_t b = 0; b < bits; ++b) if (i & (std::size_t{1} << b)) r |= std::size_t{1} << (bits - 1 - b);
        bitrev_[i] = r;
    }
    magBefore_.assign(N_ / 2, 0.0f);
    magAfter_.assign(N_ / 2, 0.0f);
    scores_.assign(kHi + 1, 0.0f);
    reset();
}

void NewNoteDetector::reset() noexcept {
    std::fill(history_.begin(), history_.end(), 0.0f);
    histPos_ = 0; afterCount_ = 0;
    state_ = State::Idle; result_ = -1; confidence_ = 0.0f;
}

void NewNoteDetector::push(float x) noexcept {
    history_[histPos_] = x;
    histPos_ = (histPos_ + 1) % W_;
    if (state_ == State::After) {
        after_[afterCount_++] = x;
        if (afterCount_ >= W_) {
            magnitudes_(after_.data(), magAfter_.data());
            result_ = residualPitch_();
            state_ = State::Done;
        }
    }
}

void NewNoteDetector::markOnset() noexcept {
    // "Before" = the W samples that ended just now (oldest first).
    for (std::size_t i = 0; i < W_; ++i) frame_[i] = history_[(histPos_ + i) % W_];
    magnitudes_(frame_.data(), magBefore_.data());
    afterCount_ = 0;
    state_ = State::After;
    result_ = -1;
}

void NewNoteDetector::magnitudes_(const float* frame, float* out) noexcept {
    std::fill(re_.begin(), re_.end(), 0.0f);
    std::fill(im_.begin(), im_.end(), 0.0f);
    for (std::size_t i = 0; i < W_; ++i) re_[bitrev_[i]] = frame[i] * window_[i];   // place, bit-reversed
    // Entries past W are zero; bit-reversed zeros are already zero.
    fft_(re_.data(), im_.data());
    for (std::size_t k = 0; k < N_ / 2; ++k) out[k] = std::sqrt(re_[k] * re_[k] + im_[k] * im_[k]);
}

void NewNoteDetector::fft_(float* re, float* im) noexcept {
    // Iterative radix-2, input already in bit-reversed order.
    for (std::size_t len = 2; len <= N_; len <<= 1) {
        const std::size_t half = len / 2, step = N_ / len;
        for (std::size_t i = 0; i < N_; i += len) {
            for (std::size_t j = 0; j < half; ++j) {
                const float wr = twRe_[j * step], wi = twIm_[j * step];
                const std::size_t a = i + j, b = a + half;
                const float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr; im[b] = im[a] - xi;
                re[a] += xr; im[a] += xi;
            }
        }
    }
}

int NewNoteDetector::residualPitch_() noexcept {
    // New energy only: power of the positive magnitude difference, 60 Hz..5 kHz.
    // Its inverse FFT is the autocorrelation of "what the pluck added", which
    // YIN-style period picking handles like a normal single note.
    const double binHz = sampleRate_ / static_cast<double>(N_);
    std::fill(re_.begin(), re_.end(), 0.0f);
    std::fill(im_.begin(), im_.end(), 0.0f);
    double total = 0.0;
    for (std::size_t k = 1; k < N_ / 2; ++k) {
        const double f = static_cast<double>(k) * binHz;
        float d = magAfter_[k] - magBefore_[k];
        if (f < 60.0 || f > 5000.0 || d < 0.0f) d = 0.0f;
        const float pw = d * d;
        re_[bitrev_[k]] = pw; re_[bitrev_[N_ - k]] = pw;   // symmetric spectrum
        total += pw;
    }
    double all = 0.0;
    for (std::size_t k = 1; k < N_ / 2; ++k) {
        const double f = static_cast<double>(k) * binHz;
        if (f >= 60.0 && f <= 5000.0) all += static_cast<double>(magAfter_[k]) * magAfter_[k];
    }
    newShare_ = all > 0.0 ? static_cast<float>(total / all) : 0.0f;
    if (total <= 1e-12) { confidence_ = 0.0f; return -1; }
    fft_(re_.data(), im_.data());           // re_ now holds the autocorrelation r(tau)
    const double r0 = re_[0];
    const auto tauMin = static_cast<std::size_t>(sampleRate_ / 1400.0);
    const auto tauMax = std::min(static_cast<std::size_t>(sampleRate_ / 75.0), W_ - 2);
    // Cumulative-mean-normalised difference, d(tau) ~ r(0) - r(tau).
    double running = 0.0; std::size_t found = 0; double bestVal = 1e9; std::size_t bestTau = 0;
    for (std::size_t tau = 1; tau <= tauMax; ++tau) {
        const double d = std::max(0.0, r0 - static_cast<double>(re_[tau]));
        running += d;
        const double cm = running > 0.0 ? d * static_cast<double>(tau) / running : 1.0;
        frame_[tau % W_] = static_cast<float>(cm);
        if (tau < tauMin) continue;
        if (cm < bestVal) { bestVal = cm; bestTau = tau; }
        if (cm < kDip) {
            // Walk to the bottom of this dip.
            std::size_t t = tau; double v = cm, run2 = running;
            while (t + 1 <= tauMax) {
                const double d2 = std::max(0.0, r0 - static_cast<double>(re_[t + 1]));
                run2 += d2;
                const double c2 = run2 > 0.0 ? d2 * static_cast<double>(t + 1) / run2 : 1.0;
                if (c2 >= v) break;
                v = c2; ++t;
            }
            found = t; bestVal = v; break;
        }
    }
    const std::size_t tau = found ? found : bestTau;
    if (tau == 0) { confidence_ = 0.0f; return -1; }
    // Parabolic refinement on r (peak of the autocorrelation near tau).
    double t = static_cast<double>(tau);
    if (tau > 1 && tau + 1 < N_) {
        const double a = re_[tau - 1], b = re_[tau], c = re_[tau + 1], den = a - 2.0 * b + c;
        if (std::abs(den) > 1e-12) t += 0.5 * (a - c) / den;
    }
    confidence_ = static_cast<float>(std::clamp(1.0 - bestVal, 0.0, 1.0));
    const double midi = 69.0 + 12.0 * std::log2(sampleRate_ / t / 440.0);
    const int n = static_cast<int>(std::lround(midi));
    return (n >= kLo && n <= kHi) ? n : -1;
}

int NewNoteDetector::scoreNotes(const float* before, const float* after, std::size_t bins, double binHz,
                                int lo, int hi, float* score, float& confidence) {
    // Positive difference (new energy), compressed so one loud partial can't dominate.
    auto gain = [&](double hz) -> float {
        const double b = hz / binHz;
        const auto k = static_cast<std::size_t>(b);
        if (k + 1 >= bins) return 0.0f;
        // Peak-pick within +/- 1.5 % (the string may be a little out of tune).
        const auto k0 = static_cast<std::size_t>(std::max(1.0, b * 0.985)), k1 = std::min(bins - 1, static_cast<std::size_t>(b * 1.015) + 1);
        float best = 0.0f;
        for (std::size_t j = k0; j <= k1; ++j) best = std::max(best, after[j] - before[j]);
        return best > 0.0f ? std::sqrt(best) : 0.0f;
    };
    float bestScore = 0.0f; int best = -1;
    for (int n = lo; n <= hi; ++n) {
        const double f0 = hzOf(n);
        float s = 0.0f, w = 1.0f;
        for (int h = 1; h <= 10 && f0 * h < 5000.0; ++h, w *= 0.84f) s += w * gain(f0 * h);
        score[n] = s;
        if (s > bestScore) { bestScore = s; best = n; }
    }
    if (best < 0 || bestScore <= 0.0f) { confidence = 0.0f; return -1; }
    // Octave check: the true note one octave down shares every even harmonic.
    // Prefer it when its odd harmonics (which the higher note lacks) also grew.
    if (best - 12 >= lo) {
        const double f0 = hzOf(best - 12);
        float odd = 0.0f, even = 0.0f;
        for (int h = 1; h <= 8 && f0 * h < 5000.0; ++h) (h % 2 ? odd : even) += gain(f0 * h);
        if (odd > 0.35f * even && score[best - 12] > 0.6f * bestScore) { best -= 12; bestScore = score[best]; }
    }
    float second = 0.0f;
    for (int n = lo; n <= hi; ++n)
        if (std::abs(n - best) != 0 && std::abs(n - best) % 12 != 0) second = std::max(second, score[n]);
    confidence = std::clamp(1.0f - second / bestScore, 0.0f, 1.0f);
    return best;
}

} // namespace guitar_dsp::audio
