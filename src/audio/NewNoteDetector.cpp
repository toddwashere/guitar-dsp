#include "NewNoteDetector.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

namespace {
constexpr int kLo = 40, kHi = 88;   // E2..E6
constexpr double kPi = 3.14159265358979323846;
constexpr double kDip = 0.25;       // YIN dip threshold
constexpr double kFMin = 60.0, kFMax = 5000.0;
// Rules for a second, third... note (a sweep or strum). Tuned on real takes.
#ifndef NND_SAL
#define NND_SAL 0.6    // salience vs the first note
#endif
#ifndef NND_SHARE
#define NND_SHARE 0.10 // share of the new energy it must explain
#endif
#ifndef NND_FUND
#define NND_FUND 0.35  // its fundamental (or 2nd harmonic) vs the strongest new partial
#endif
#ifndef NND_RES
#define NND_RES 0.99   // after the first note, at least this much new energy must be left
#endif
}

void NewNoteDetector::prepare(double sampleRate) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    W_ = 1;
    while (static_cast<double>(W_) < sampleRate_ * 0.040) W_ <<= 1;   // 2048 at 44.1/48 kHz (43 ms)
    N_ = W_ * 4;
    history_.assign(W_, 0.0f);
    for (auto& j : jobs_) { j.after.assign(W_, 0.0f); j.magBefore.assign(N_ / 2, 0.0f); }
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
    magAfter_.assign(N_ / 2, 0.0f);
    diff_.assign(N_ / 2, 0.0f);
    reset();
}

void NewNoteDetector::reset() noexcept {
    std::fill(history_.begin(), history_.end(), 0.0f);
    histPos_ = 0;
    for (auto& j : jobs_) { j.active = false; j.count = 0; }
    resultHead_ = resultCount_ = 0;
    sinceMark_ = 1u << 30;
    last_ = {};
}

bool NewNoteDetector::collecting() const noexcept {
    for (const auto& j : jobs_) if (j.active) return true;
    return false;
}

void NewNoteDetector::push(float x) noexcept {
    history_[histPos_] = x;
    histPos_ = (histPos_ + 1) % W_;
    if (sinceMark_ < (1u << 30)) ++sinceMark_;
    for (auto& j : jobs_) {
        if (!j.active) continue;
        j.after[j.count++] = x;
        if (j.count >= W_) { analyse_(j); j.active = false; }
    }
}

void NewNoteDetector::markOnset() noexcept {
    // Two triggers within 8 ms are the same attack.
    if (sinceMark_ < static_cast<std::size_t>(sampleRate_ * 0.008)) return;
    sinceMark_ = 0;
    Job* job = nullptr;
    for (auto& j : jobs_) if (!j.active) { job = &j; break; }
    if (job == nullptr) {   // all busy: replace the one that started last (least done)
        for (auto& j : jobs_) if (job == nullptr || j.count < job->count) job = &j;
    }
    for (std::size_t i = 0; i < W_; ++i) frame_[i] = history_[(histPos_ + i) % W_];
    magnitudes_(frame_.data(), job->magBefore.data());
    job->count = 0;
    job->active = true;
}

NewNoteDetector::Result NewNoteDetector::popResult() noexcept {
    if (resultCount_ == 0) return {};
    Result r = results_[static_cast<std::size_t>(resultHead_)];
    resultHead_ = (resultHead_ + 1) % static_cast<int>(results_.size());
    --resultCount_;
    last_ = r;
    return r;
}

void NewNoteDetector::magnitudes_(const float* frame, float* out) noexcept {
    std::fill(re_.begin(), re_.end(), 0.0f);
    std::fill(im_.begin(), im_.end(), 0.0f);
    for (std::size_t i = 0; i < W_; ++i) re_[bitrev_[i]] = frame[i] * window_[i];
    fft_(re_.data(), im_.data());
    for (std::size_t k = 0; k < N_ / 2; ++k) out[k] = std::sqrt(re_[k] * re_[k] + im_[k] * im_[k]);
}

void NewNoteDetector::fft_(float* re, float* im) noexcept {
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

int NewNoteDetector::strongestPitch_(const float* diff, double& confidence) noexcept {
    // Autocorrelation of the new energy (inverse FFT of its power spectrum),
    // then YIN's cumulative-mean-normalised difference.
    std::fill(re_.begin(), re_.end(), 0.0f);
    std::fill(im_.begin(), im_.end(), 0.0f);
    double total = 0.0;
    for (std::size_t k = 1; k < N_ / 2; ++k) {
        const float pw = diff[k] * diff[k];
        re_[bitrev_[k]] = pw; re_[bitrev_[N_ - k]] = pw;
        total += pw;
    }
    confidence = 0.0;
    if (total <= 1e-12) return -1;
    fft_(re_.data(), im_.data());
    const double r0 = re_[0];
    const auto tauMin = static_cast<std::size_t>(sampleRate_ / 1400.0);
    const auto tauMax = std::min(static_cast<std::size_t>(sampleRate_ / 75.0), W_ - 2);
    double running = 0.0, bestVal = 1e9; std::size_t bestTau = 0, found = 0;
    for (std::size_t tau = 1; tau <= tauMax; ++tau) {
        const double d = std::max(0.0, r0 - static_cast<double>(re_[tau]));
        running += d;
        const double cm = running > 0.0 ? d * static_cast<double>(tau) / running : 1.0;
        if (tau < tauMin) continue;
        if (cm < bestVal) { bestVal = cm; bestTau = tau; }
        if (cm < kDip) {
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
    if (tau == 0) return -1;
    double t = static_cast<double>(tau);
    if (tau > 1 && tau + 1 < N_) {
        const double a = re_[tau - 1], b = re_[tau], c = re_[tau + 1], den = a - 2.0 * b + c;
        if (std::abs(den) > 1e-12) t += 0.5 * (a - c) / den;
    }
    confidence = std::clamp(1.0 - bestVal, 0.0, 1.0);
    const int n = static_cast<int>(std::lround(69.0 + 12.0 * std::log2(sampleRate_ / t / 440.0)));
    return (n >= kLo && n <= kHi) ? n : -1;
}

void NewNoteDetector::analyse_(Job& job) noexcept {
    magnitudes_(job.after.data(), magAfter_.data());
    const double binHz = sampleRate_ / static_cast<double>(N_);
    double all = 0.0, newE = 0.0;
    for (std::size_t k = 0; k < N_ / 2; ++k) {
        const double f = static_cast<double>(k) * binHz;
        float d = magAfter_[k] - job.magBefore[k];
        if (f < kFMin || f > kFMax) { diff_[k] = 0.0f; continue; }
        all += static_cast<double>(magAfter_[k]) * magAfter_[k];
        if (d < 0.0f) d = 0.0f;
        diff_[k] = d;
        newE += static_cast<double>(d) * d;
    }
    Result r;
    r.newShare = all > 0.0 ? static_cast<float>(newE / all) : 0.0f;
    // Find a note, remove its harmonics, look again (strongest first).
    // A clear single note: YIN on the new energy. Several new notes (a sweep or
    // strum): harmonic-sum salience with Klapuri's weights, iteratively.
    auto partial = [&](double hz) -> float {
        const auto k0 = static_cast<std::size_t>(std::max(1.0, hz * 0.985 / binHz));
        const auto k1 = std::min(N_ / 2 - 1, static_cast<std::size_t>(hz * 1.015 / binHz) + 1);
        float m = 0.0f; for (std::size_t k = k0; k <= k1; ++k) m = std::max(m, diff_[k]); return m;
    };
    auto salience = [&](int n) -> double {
        const double f0 = 440.0 * std::pow(2.0, (n - 69) / 12.0);
        double sum = 0.0;
        for (int h = 1; h <= 12 && f0 * h < kFMax; ++h) sum += (f0 + 52.0) / (h * f0 + 320.0) * partial(f0 * h);
        return sum;
    };
    auto removeNote = [&](int n) -> double {
        const double f0 = 440.0 * std::pow(2.0, (n - 69) / 12.0);
        double e = 0.0;
        for (int h = 1; h <= 12 && f0 * h < kFMax; ++h) {
            const auto k0 = static_cast<std::size_t>(f0 * h * 0.982 / binHz), k1 = std::min(N_ / 2 - 1, static_cast<std::size_t>(f0 * h * 1.018 / binHz) + 1);
            for (std::size_t k = k0; k <= k1; ++k) { e += static_cast<double>(diff_[k]) * diff_[k]; diff_[k] = 0.0f; }
        }
        return e;
    };
    double firstSal = 0.0;
    for (int i = 0; i < kMaxNotes; ++i) {
        int n = -1; double sal = 0.0;
        if (i == 0) {
            double conf = 0.0;
            const int y = strongestPitch_(diff_.data(), conf);
            if (y >= 0 && conf >= 0.55) { n = y; sal = salience(y); }
        }
        if (n < 0) {
            float peak = 0.0f; for (std::size_t k = 0; k < N_ / 2; ++k) peak = std::max(peak, diff_[k]);
            for (int c = kLo; c <= kHi; ++c) {
                // A real note has its own fundamental (or at least 2nd harmonic) clearly present.
                const double f0 = 440.0 * std::pow(2.0, (c - 69) / 12.0);
                if (std::max(partial(f0), partial(2 * f0)) < static_cast<float>(NND_FUND) * peak) continue;
                const double sc = salience(c); if (sc > sal) { sal = sc; n = c; }
            }
            // The true note an octave below shares every other harmonic; take it
            // when its fundamental and odd harmonics are clearly present too.
            if (n - 12 >= kLo) {
                const double f0 = 440.0 * std::pow(2.0, (n - 12 - 69) / 12.0);
                const double odd = partial(f0) + partial(3 * f0) + partial(5 * f0), even = partial(2 * f0) + partial(4 * f0) + partial(6 * f0);
                if (odd > 0.5 * even && salience(n - 12) > 0.7 * sal) { n -= 12; sal = salience(n); }
            }
        }
        if (n < 0 || sal <= 0.0) break;
        if (i == 0) firstSal = sal;
        else if (sal < NND_SAL * firstSal) break;   // what's left is too weak to be a note
        const double e = removeNote(n);
        if (i > 0 && e < NND_SHARE * newE) break;
        if (i == 0) {
            double left = 0.0; for (std::size_t k = 0; k < N_ / 2; ++k) left += static_cast<double>(diff_[k]) * diff_[k];
            if (left < NND_RES * newE) { r.notes[r.count++] = n; break; }   // one note explains the pluck
        }
        bool dup = false;
        for (int j = 0; j < r.count; ++j) if (r.notes[j] == n) dup = true;
        if (!dup) r.notes[r.count++] = n;
    }
    if (resultCount_ < static_cast<int>(results_.size())) {
        results_[static_cast<std::size_t>((resultHead_ + resultCount_) % static_cast<int>(results_.size()))] = r;
        ++resultCount_;
    }
}

} // namespace guitar_dsp::audio
