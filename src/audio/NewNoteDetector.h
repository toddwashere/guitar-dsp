#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace guitar_dsp::audio {

// Finds the notes that were just plucked while other notes keep ringing.
//
// A normal pitch tracker reports the strongest pitch, which during a let-ring
// riff is often an older, louder string, and it reports one note even when a
// sweep or strum starts several. This compares the spectrum of the ~43 ms
// just before a pluck with the ~43 ms just after it and keeps only the
// energy that is new. In that "new" spectrum it finds the strongest note
// (YIN-style period picking on its autocorrelation), removes that note's
// harmonics, and looks again: up to six notes per pluck. Up to three plucks
// can be analysed at once, so the notes of a fast sweep each get a turn.
//
// Use: push() every input sample; markOnset() on a pluck; while hasResult(),
// popResult(). Allocation-free after prepare().
class NewNoteDetector {
public:
    static constexpr int kMaxNotes = 6;
    struct Result {
        int   notes[kMaxNotes] {};
        int   count = 0;
        float newShare = 0.0f;   // how much of the sound after the pluck is new (0..1)
    };

    void prepare(double sampleRate);
    void reset() noexcept;

    void push(float x) noexcept;
    void markOnset() noexcept;
    bool hasResult() const noexcept { return resultCount_ > 0; }
    Result popResult() noexcept;
    bool collecting() const noexcept;

    // Legacy single-note view (tests): last result's strongest note.
    int   result() const noexcept { return last_.count ? last_.notes[0] : -1; }
    float newShare() const noexcept { return last_.newShare; }
    bool  ready() const noexcept { return hasResult(); }
    void  consume() noexcept { if (hasResult()) last_ = popResult(); }
    float confidence() const noexcept { return 1.0f; }

private:
    static constexpr int kJobs = 3;
    struct Job {
        bool active = false;
        std::size_t count = 0;
        std::vector<float> after, magBefore;
    };
    void magnitudes_(const float* frame, float* out) noexcept;
    void fft_(float* re, float* im) noexcept;
    void analyse_(Job& job) noexcept;
    int  strongestPitch_(const float* diff, double& confidence) noexcept;   // midi or -1

    double sampleRate_ = 48000.0;
    std::size_t W_ = 2048, N_ = 8192;
    std::vector<float> history_;
    std::size_t histPos_ = 0;
    std::array<Job, kJobs> jobs_;
    std::size_t sinceMark_ = 1u << 30;
    std::vector<float> window_, frame_, re_, im_, twRe_, twIm_, magAfter_, diff_;
    std::vector<std::size_t> bitrev_;
    std::array<Result, 8> results_ {};
    int resultHead_ = 0, resultCount_ = 0;
    Result last_ {};
};

} // namespace guitar_dsp::audio
