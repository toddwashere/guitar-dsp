#pragma once

#include <atomic>
#include <cstddef>

#include "OnsetDetector.h"
#include "TTSClip.h"
#include "WordSyncMode.h"

namespace guitar_dsp::audio {

// Plays a segmented TTSClip one word per guitar-note onset. An internal
// OnsetDetector watches the clean guitar (passed to process as onsetSrc); each
// onset advances to the next word (wrapping after the last) and plays that
// word's segment as the vocoder modulator. setClip uses the same atomic swap
// as TTSClipPlayer. Allocation-free in process().
class NoteSteppedTTSPlayer {
public:
    NoteSteppedTTSPlayer();

    void prepare(double sampleRate, int blockSize);
    void reset();

    // Message thread. Pass nullptr to clear.
    void setClip(TTSClipPtr clip);

    // Message thread. Default is WordSyncMode::Latch.
    void setMode(WordSyncMode m) noexcept;
    WordSyncMode mode() const noexcept;

    // Message thread. When false, the player stays on the last segment
    // after it plays — further onsets are ignored until rewind() or
    // setClip() resets the cursor. Default true (wrap after last). Set
    // false for one-shot content like LLM replies that shouldn't repeat.
    void setLoop(bool on) noexcept { loop_.store(on, std::memory_order_relaxed); }
    bool loop() const noexcept { return loop_.load(std::memory_order_relaxed); }

    // Message thread. Reset playback to the start of the sequence — next
    // onset plays segment 0 again. Useful when a phrase desyncs from the
    // performer (bad WordAligner output, lost a pluck, etc.). The actual
    // reset happens on the next audio block via an atomic pending flag,
    // so the call is RT-safe.
    void rewind() noexcept;

    // Message thread. The next pluck plays segment n (of the list being
    // stepped: syllables or words) and stepping carries on from there.
    // Tap-to-seek on the Talk waveform (G26). RT-safe like rewind().
    void cue(int n) noexcept { if (n >= 0) pendingCue_.store(n, std::memory_order_release); }

    // Audio thread. onsetSrc = clean guitar; writes the modulator to modOut.
    void process(const float* onsetSrc, float* modOut, std::size_t numSamples) noexcept;

    // Message thread. Onset detector attack threshold in dBFS — softer plucks
    // register when this is lower (more negative). See ClipBankPlayer for the
    // same convention. Rearm threshold is set 8 dB below.
    void setOnsetSensitivityDb(float dB) noexcept;
    void setOnsetAdaptive(bool on) noexcept { onset_.setAdaptive(on); }   // G26

    // UI: current spoken word index, or -1 when idle.
    int currentWordIndex() const noexcept {
        return currentWordIndex_.load(std::memory_order_relaxed);
    }

    // UI: index of the slice the NEXT pluck will play (in the list the
    // player is stepping: syllables or words), or -1 when there is no clip
    // or a one-shot phrase has finished. Updated every audio block.
    int nextSegmentIndex() const noexcept {
        return nextIndex_.load(std::memory_order_relaxed);
    }
    // UI: index of the slice sounding right now (-1 when silent between
    // plucks), and the sample position in the clip it has reached.
    int soundingSegmentIndex() const noexcept {
        return soundingIndex_.load(std::memory_order_relaxed);
    }
    std::size_t playSample() const noexcept {
        return playSample_.load(std::memory_order_relaxed);
    }
    // True once a one-shot (non-loop) phrase has played its last slice and
    // that slice has finished sounding. Talk then lets the dry guitar through.
    bool phraseFinished() const noexcept {
        return finished_.load(std::memory_order_relaxed);
    }
    // UI: true when the player steps through clip->syllables (Syllable
    // mode and the clip has them), false when it steps clip->words.
    bool steppingSyllables() const noexcept {
        return steppingSyllables_.load(std::memory_order_relaxed);
    }

private:
    OnsetDetector onset_;

    std::atomic<bool> newClipFlag_ {false};
    TTSClipPtr        pendingClip_;
    TTSClipPtr        activeClip_;

    int         wordIndex_  = -1;
    std::size_t playPos_    = 0;
    std::size_t segEnd_     = 0;
    bool        playing_    = false;

    std::atomic<int>  currentWordIndex_ {-1};
    std::atomic<int>  nextIndex_ {-1};
    std::atomic<int>  soundingIndex_ {-1};
    std::atomic<bool> finished_ {false};
    std::atomic<std::size_t> playSample_ {0};
    std::atomic<bool> steppingSyllables_ {false};
    std::atomic<int>  mode_ {static_cast<int>(WordSyncMode::Latch)};
    std::atomic<bool> pendingRewind_ {false};
    std::atomic<int>  pendingCue_ {-1};
    std::atomic<bool> loop_ {true};
};

} // namespace guitar_dsp::audio
