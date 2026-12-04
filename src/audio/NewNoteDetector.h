#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace guitar_dsp::audio {

// Finds the note that was just plucked while other notes keep ringing.
//
// A normal pitch tracker reports the strongest pitch, which during a
// let-ring riff is often an older, louder string. This compares the spectrum
// of the ~43 ms just before a pluck with the ~43 ms just after it and scores
// each candidate note (E2..E6) by how much energy appeared at its harmonics
// (subharmonic summation on the positive spectral difference). Ringing
// strings change little, so the new note wins.
//
// Use: push() every input sample; markOnset() on a pluck; when ready() is
// true, result() is the MIDI note (or -1). Allocation-free after prepare().
class NewNoteDetector {
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    void push(float x) noexcept;
    void markOnset() noexcept;          // snapshots "before", starts collecting "after"
    bool ready() const noexcept { return state_ == State::Done; }
    bool collecting() const noexcept { return state_ == State::After; }
    int  result() const noexcept { return result_; }
    float confidence() const noexcept { return confidence_; }   // 0..1, best vs runner-up
    float newShare() const noexcept { return newShare_; }       // share of the sound that is new (0..1)
    void consume() noexcept { state_ = State::Idle; }

    // Pure (testable): score candidates from two magnitude spectra.
    static int scoreNotes(const float* before, const float* after, std::size_t bins, double binHz,
                          int lo, int hi, float* scoreOut, float& confidenceOut);

private:
    enum class State { Idle, After, Done };
    void magnitudes_(const float* frame, float* out) noexcept;   // window + FFT + |X|
    void fft_(float* re, float* im) noexcept;
    int  residualPitch_() noexcept;

    double sampleRate_ = 48000.0;
    std::size_t W_ = 2048, N_ = 8192;   // window, zero-padded FFT size
    std::vector<float> history_;        // ring buffer of the last W samples
    std::size_t histPos_ = 0;
    std::vector<float> after_;          // samples since the onset
    std::size_t afterCount_ = 0;
    std::vector<float> window_, frame_, re_, im_, twRe_, twIm_;
    std::vector<std::size_t> bitrev_;
    std::vector<float> magBefore_, magAfter_, scores_;
    State state_ = State::Idle;
    int   result_ = -1;
    float confidence_ = 0.0f;
    float newShare_ = 0.0f;
};

} // namespace guitar_dsp::audio
