#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <sstream>
#include <string>

#include <juce_events/juce_events.h>

#include "AssetLocator.h"
#include "audio/GspeakBundle.h"
#include "audio/PrerenderCache.h"
#include "audio/TTSSynthChain.h"
#include "audio/EngineAligner.h"
#include "audio/Syllabifier.h"
#include "scenes/SceneLibrary.h"
#include "TtsStatusBar.h"
#include "SayPanel.h"
#include "util/PluginLogger.h"

namespace guitar_dsp {

class PluginProcessor::AssetsPoller : public juce::Timer {
public:
    explicit AssetsPoller(PluginProcessor& p) : owner_(p) {}
    void timerCallback() override {
        owner_.sceneEngine_.reloadFrom(AssetLocator::scenesDirectory());
    }
private:
    PluginProcessor& owner_;
};

// 4 Hz watchdog. Reads two atomics published by the audio thread and logs
// once per rising edge of (a) audio-thread stalled (no processBlock for >2s),
// and (b) audio silent with input present (>~290ms of input>-60 dBFS while
// output<-90 dBFS). Re-arms only after 10s of recovery so log volume stays
// at "1 line per event" regardless of how long the bad state lasts.
class PluginProcessor::SilenceWatchdog : public juce::Timer {
public:
    explicit SilenceWatchdog(PluginProcessor& p) : p_(p) { startTimerHz(4); }
    ~SilenceWatchdog() override { stopTimer(); }
    void timerCallback() override {
        // (1) Is the audio thread alive?
        const auto ctr = p_.audioBlockCounter_.load(std::memory_order_relaxed);
        if (ctr == lastBlockCtr_) {
            ++stalledTicks_;
            if (stalledTicks_ == 8 && !stallLogged_) {  // 8 ticks @ 4 Hz = 2s
                stallLogged_ = true;
                log::warn("audio thread stopped - no processBlock for >2s; scene="
                          + juce::String(p_.activeSceneId())
                          + " inCh="  + juce::String(p_.getLastInputChannelCount())
                          + " outCh=" + juce::String(p_.getLastOutputChannelCount()));
            }
        } else {
            if (stallLogged_) {
                log::info("audio thread resumed (after " + juce::String(stalledTicks_ / 4)
                          + "s stall)");
                stallLogged_ = false;
            }
            stalledTicks_ = 0;
            lastBlockCtr_ = ctr;
        }

        // (1b) Talk phrase ran out of words (one-shot Say/AI text): plucks
        //      give no voice until Start over or a new Say it. Logged once
        //      per edge so "I can't hear anything" shows up in the log.
        {
            const auto& player = p_.graph_.noteSteppedPlayer();
            const bool talkActive = p_.graph_.activeSpeechPlayer()
                                        == audio::AudioGraph::ActiveSpeechPlayer::NoteStepped
                                    && p_.lastV1Clip_ && !player.loop();
            const int next = talkActive ? (player.phraseFinished() ? -1 : std::max(0, player.nextSegmentIndex())) : -2;
            if (next == -1 && lastTalkNext_ >= 0)
                log::info("Talk phrase finished (" + juce::String((int) p_.lastV1Clip_->words.size())
                          + " slices); guitar plays through dry until Start over or a new Say it. mixWet="
                          + juce::String(p_.mixWet(), 2));
            else if (next == 0 && lastTalkNext_ == -1)
                log::info("Talk phrase restarted");
            lastTalkNext_ = next;
        }

        // (2) Input present + output silent?
        const auto streak = p_.silenceBlockStreak_.load(std::memory_order_relaxed);
        if (streak >= 100 && !silenceLogged_) {  // ~290ms at 44.1k/128
            silenceLogged_ = true;
            log::warn(juce::String("audio silent with input present; streak=")
                      + juce::String(streak)
                      + " scene="    + juce::String(p_.activeSceneId())
                      + " inPeak="   + juce::String(p_.getInputPeak(),  4)
                      + " outPeak="  + juce::String(p_.getOutputPeak(), 6)
                      + " gateGain=" + juce::String(p_.getGateGain(),   3)
                      + " wetSrc="   + juce::String((int)p_.graph_.wetSource())
                      + " limiterOn="    + juce::String(p_.limiterEnabled() ? 1 : 0)
                      + " limiterGRdB="  + juce::String(p_.limiterGainReductionDb(), 1));
        }
        if (streak == 0 && silenceLogged_) {
            if (++recoveryTicks_ >= 40) {  // 10s @ 4 Hz
                log::info("audio recovered (silence cleared)");
                silenceLogged_ = false;
                recoveryTicks_ = 0;
            }
        } else if (streak != 0) {
            recoveryTicks_ = 0;
        }
    }
private:
    PluginProcessor& p_;
    std::uint64_t lastBlockCtr_  = 0;
    int  stalledTicks_  = 0;
    int  recoveryTicks_ = 0;
    bool stallLogged_   = false;
    bool silenceLogged_ = false;
    int  lastTalkNext_  = -2;   // -2 = no Talk phrase installed
};

class PluginProcessor::ParameterSync : public juce::Timer {
public:
    explicit ParameterSync(PluginProcessor& p) : p_(p) { startTimerHz(15); }
    ~ParameterSync() override { stopTimer(); }
    void timerCallback() override { p_.syncHostParameters_(); }
private:
    PluginProcessor& p_;
};

void PluginProcessor::createHostParameters_() {
    addParameter(sceneParam_ = new juce::AudioParameterInt(
        juce::ParameterID{"scene", 1}, "Scene", 0, kMaxSceneId, 13));
    addParameter(voiceParam_ = new juce::AudioParameterInt(
        juce::ParameterID{"voice", 1}, "Voice", 0, kMaxVoiceIndex, 0));
    static const char* const vowelIds[kNumVowels]   = {"vowelAh", "vowelEh", "vowelEe", "vowelOh", "vowelOo"};
    static const char* const vowelNames[kNumVowels] = {"Vowel Ah", "Vowel Eh", "Vowel Ee", "Vowel Oh", "Vowel Oo"};
    for (int i = 0; i < kNumVowels; ++i)
        addParameter(vowelParams_[i] = new juce::AudioParameterBool(
            juce::ParameterID{vowelIds[i], 1}, vowelNames[i], true));
    addParameter(sensitivityParam_ = new juce::AudioParameterFloat(
        juce::ParameterID{"sensitivity", 1}, "Note sensitivity",
        juce::NormalisableRange<float>(-60.0f, 0.0f, 0.5f), -32.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    addParameter(volumeParam_ = new juce::AudioParameterFloat(
        juce::ParameterID{"volume", 1}, "Volume",
        juce::NormalisableRange<float>(-60.0f, 6.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    addParameter(mixParam_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mix", 1}, "Voice / synth mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.6f));
    addParameter(synthSoundParam_ = new juce::AudioParameterChoice(
        juce::ParameterID{"synthSound", 1}, "Synth sound",
        juce::StringArray{"Saw", "Square", "Soft", "Vocal", "Talk Box"}, 0));
    static const char* const ids[7]   = {"synthTone", "synthDrive", "synthGlide", "synthSpace", "synthWah", "synthTalk", "synthSub"};
    static const char* const names[7] = {"Synth tone", "Synth drive", "Synth glide", "Synth space", "Synth wah", "Synth talk", "Synth sub-octave"};
    const audio::GuitarSynth::Settings d;
    const float defs[7] = {d.tone, d.drive, d.glide, d.space, d.wah, d.talk, d.sub};
    for (int i = 0; i < 7; ++i)
        addParameter(synthParams_[static_cast<std::size_t>(i)] = new juce::AudioParameterFloat(
            juce::ParameterID{ids[i], 1}, names[i],
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), defs[i]));
    // Added last so existing hosts keep their parameter indices. Also the
    // host's own bypass (getBypassParameter), so both stay in sync.
    addParameter(bypassParam_ = new juce::AudioParameterBool(
        juce::ParameterID{"bypass", 1}, "Bypass", false));
    // Talk box mouth (G12a), after bypass so earlier indices stay put.
    addParameter(talkVowelParam_ = new juce::AudioParameterFloat(
        juce::ParameterID{"talkVowel", 1}, "Talk box vowel",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.5f));
    addParameter(talkMouthParam_ = new juce::AudioParameterFloat(
        juce::ParameterID{"talkMouth", 1}, "Talk box mouth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 1.0f));
    addParameter(talkManualParam_ = new juce::AudioParameterBool(
        juce::ParameterID{"talkManual", 1}, "Talk box manual", false));
}

void PluginProcessor::playKitPreview(std::shared_ptr<const std::vector<float>> samples) {
    if (samples == nullptr || samples->empty()) { stopKitPreview(); return; }
    kitPrevHoldIdx_ = (kitPrevHoldIdx_ + 1) % static_cast<int>(kitPrevHold_.size());
    kitPrevHold_[static_cast<std::size_t>(kitPrevHoldIdx_)] = samples;
    kitPrevPtr_.store(samples->data(), std::memory_order_relaxed);
    kitPrevLen_.store(static_cast<int>(samples->size()), std::memory_order_relaxed);
    kitPrevPlaying_.store(true, std::memory_order_release);   // until the audio thread says otherwise
    kitPrevSeq_.fetch_add(1, std::memory_order_release);
}

void PluginProcessor::previewSamples(audio::TTSClipPtr clip, std::size_t start, std::size_t end) {
    if (!clip || clip->samples.empty()) return;
    end = std::min(end, clip->samples.size());
    if (start >= end) return;
    previewHoldIdx_ = (previewHoldIdx_ + 1) % static_cast<int>(previewHold_.size());
    previewHold_[static_cast<std::size_t>(previewHoldIdx_)] = clip;
    previewPtr_.store(clip->samples.data() + start, std::memory_order_relaxed);
    previewLen_.store(static_cast<int>(end - start), std::memory_order_relaxed);
    previewSeq_.fetch_add(1, std::memory_order_release);
}

void PluginProcessor::recordInput_(const float* mono, int numSamples) noexcept {
    if (!recOn_.load(std::memory_order_acquire)) return;
    int pos = recPos_.load(std::memory_order_relaxed);
    const int limit = std::min(recLimit_.load(std::memory_order_relaxed), static_cast<int>(recBuf_.size()));
    const int n = std::min(numSamples, limit - pos);
    for (int i = 0; i < n; ++i) recBuf_[static_cast<std::size_t>(pos + i)] = mono[i];
    pos += std::max(0, n);
    recPos_.store(pos, std::memory_order_release);
    if (pos >= limit) recOn_.store(false, std::memory_order_release);
}

void PluginProcessor::startInputRecording(double seconds) {
    recOn_.store(false, std::memory_order_release);
    recPos_.store(0, std::memory_order_release);
    recLimit_.store(static_cast<int>(std::clamp(seconds, 0.1, 12.0) * recSampleRate_), std::memory_order_release);
    recOn_.store(true, std::memory_order_release);
}

std::vector<float> PluginProcessor::takeInputRecording() {
    recOn_.store(false, std::memory_order_release);
    // The audio thread may be finishing one block; it only writes below recPos_.
    juce::Thread::sleep(2);
    const int n = std::min(recPos_.load(std::memory_order_acquire), static_cast<int>(recBuf_.size()));
    return std::vector<float>(recBuf_.begin(), recBuf_.begin() + std::max(0, n));
}

int PluginProcessor::beatSamples_() const noexcept {
    return std::max(1, static_cast<int>(60.0 / metroBpm_.load(std::memory_order_relaxed) * recSampleRate_));
}

int PluginProcessor::captureCountInBeatsLeft() const noexcept {
    const int beat = beatSamples_();
    return (countInLeft_.load(std::memory_order_relaxed) + beat - 1) / beat;
}

void PluginProcessor::captureProcess_(float* mono, int numSamples) noexcept {
    recBlockN_ = 0;
    overlayN_ = 0;
    recSrcOffset_ = 0;
    ringPushWet_ = false;
    clickOn_ = false;
    const int cap = static_cast<int>(takeBuf_.size());
    if (cap == 0) return;
    const bool metro = metroOn_.load(std::memory_order_acquire);
    const int arm = armState_.load(std::memory_order_acquire);

    if (arm == 1) {   // waiting for the first note
        if (ringReset_.exchange(false, std::memory_order_acq_rel)) { ringPos_ = 0; ringFill_ = 0; noiseFloor_ = 0.002f; }
        float pk = 0.0f;
        for (int i = 0; i < numSamples; ++i) pk = std::max(pk, std::abs(mono[i]));
        if (pk < std::max(0.012f, 5.0f * noiseFloor_)) {
            noiseFloor_ = 0.9f * noiseFloor_ + 0.1f * pk;
            const int r = static_cast<int>(dryRing_.size());
            for (int i = 0; i < numSamples && r > 0; ++i) dryRing_[static_cast<std::size_t>((ringPos_ + i) % r)] = mono[i];
            ringPushWet_ = true;   // the heard version of this block goes into wetRing_ after the engine
            return;
        }
        // The first note: the take starts with the ~120 ms before it.
        const int r = static_cast<int>(dryRing_.size());
        const int pre = std::min({ringFill_, r, cap});
        const int oldest = r > 0 ? ((ringPos_ - pre) % r + r) % r : 0;
        for (int i = 0; i < pre; ++i) {
            takeBuf_[static_cast<std::size_t>(i)] = dryRing_[static_cast<std::size_t>((oldest + i) % r)];
            wetBuf_[static_cast<std::size_t>(i)]  = wetRing_[static_cast<std::size_t>((oldest + i) % r)];
        }
        takeLen_.store(pre, std::memory_order_release);
        wetLen_.store(pre, std::memory_order_release);
        armState_.store(0, std::memory_order_release);
        takeRec_.store(true, std::memory_order_release);
    } else if (arm == 2) {   // counting in: one bar of clicks, then record from the downbeat
        const int left = countInLeft_.load(std::memory_order_relaxed);
        clickOn_ = true;
        clickClock_ = -left;
        if (left > numSamples) { countInLeft_.store(left - numSamples, std::memory_order_relaxed); return; }
        countInLeft_.store(0, std::memory_order_relaxed);
        takeLen_.store(0, std::memory_order_release);
        wetLen_.store(0, std::memory_order_release);
        armState_.store(0, std::memory_order_release);
        takeRec_.store(true, std::memory_order_release);
        recSrcOffset_ = left;   // the take starts part-way through this block
    }

    if (takeRec_.load(std::memory_order_acquire)) {
        int len = takeLen_.load(std::memory_order_relaxed);
        const int off = recSrcOffset_;
        if (metro && !clickOn_) { clickOn_ = true; clickClock_ = len - off; }   // keep time while recording
        const int n = std::max(0, std::min(numSamples - off, cap - len));
        for (int i = 0; i < n; ++i) takeBuf_[static_cast<std::size_t>(len + i)] = mono[off + i];
        recBlockStart_ = len;   // the heard version of these samples is written after the engine
        recBlockN_ = n;
        len += n;
        takeLen_.store(len, std::memory_order_release);
        if (len >= cap) takeRec_.store(false, std::memory_order_release);
        return;   // you hear yourself live while recording
    }
    if (!takePlay_.load(std::memory_order_acquire)) return;
    const int len = takeLen_.load(std::memory_order_acquire);
    if (len <= 0) { takePlay_.store(false, std::memory_order_release); return; }
    const auto mode = static_cast<CapturePlayback>(capMode_.load(std::memory_order_acquire));
    const bool overlay = mode != CapturePlayback::ThroughCurrent;
    const bool useWet = mode == CapturePlayback::AsRecorded && wetLen_.load(std::memory_order_acquire) >= len;
    const float* src = useWet ? wetBuf_.data() : takeBuf_.data();
    const bool loop = capLoop_.load(std::memory_order_acquire);
    const int fadeN = std::max(1, static_cast<int>(recSampleRate_ * 0.005));   // 5 ms: no click at the ends
    const int n = overlay ? std::min(numSamples, static_cast<int>(overlay_.size())) : numSamples;
    const int rs = std::clamp(regionStart_.load(std::memory_order_acquire), 0, len - 1);
    int re = regionEnd_.load(std::memory_order_acquire);
    if (re <= rs || re > len) re = len;
    int pos = takePos_.load(std::memory_order_relaxed);
    if (pos < rs || pos >= re) pos = rs;
    if (metro && clickOnPlayback_.load(std::memory_order_acquire)) { clickOn_ = true; clickClock_ = pos; }
    int i = 0;
    for (; i < n; ++i) {
        if (pos >= re) {
            if (!loop) { takePlay_.store(false, std::memory_order_release); pos = rs; break; }
            pos = rs;
        }
        const float fade = std::min({1.0f, static_cast<float>(pos - rs) / static_cast<float>(fadeN),
                                     static_cast<float>(re - pos) / static_cast<float>(fadeN)});
        const float smp = src[static_cast<std::size_t>(pos)] * fade;
        if (overlay) overlay_[static_cast<std::size_t>(i)] = smp;   // added to the output after the engine
        else mono[i] = smp;                                         // the take replaces the live input
        ++pos;
    }
    if (overlay) {
        overlayN_ = i;
    } else {
        for (; i < numSamples; ++i) mono[i] = 0.0f;   // the take ended mid-block
    }
    takePos_.store(pos, std::memory_order_release);
}

void PluginProcessor::captureAfterGraph_(float* out, int numSamples) noexcept {
    if (ringPushWet_) {
        const int r = static_cast<int>(wetRing_.size());
        for (int i = 0; i < numSamples && r > 0; ++i) wetRing_[static_cast<std::size_t>((ringPos_ + i) % r)] = out[i];
        if (r > 0) { ringPos_ = (ringPos_ + numSamples) % r; ringFill_ = std::min(r, ringFill_ + numSamples); }
    }
    if (recBlockN_ > 0 && recBlockStart_ + recBlockN_ <= static_cast<int>(wetBuf_.size())) {
        const int n = std::min(recBlockN_, numSamples - recSrcOffset_);
        for (int i = 0; i < n; ++i) wetBuf_[static_cast<std::size_t>(recBlockStart_ + i)] = out[recSrcOffset_ + i];
        wetLen_.store(recBlockStart_ + n, std::memory_order_release);
    }
    for (int i = 0; i < std::min(overlayN_, numSamples); ++i) out[i] += overlay_[static_cast<std::size_t>(i)];
    // Metronome clicks: after the heard version is written, so they're never in a take.
    if (clickOn_ && !clickAccent_.empty()) {
        const long long beat = beatSamples_();
        const auto clickLen = static_cast<long long>(clickAccent_.size());
        for (int i = 0; i < numSamples; ++i) {
            const long long t = clickClock_ + i;
            const long long p = ((t % beat) + beat) % beat;
            if (p >= clickLen) continue;
            const long long b = (t - p) / beat;
            const bool accent = ((b % 4) + 4) % 4 == 0;
            if (p == 0) clickCount_.fetch_add(1, std::memory_order_relaxed);   // the UI swings the needle
            out[i] += (accent ? clickAccent_ : clickBeat_)[static_cast<std::size_t>(p)];
        }
    }
    recBlockN_ = 0;
    overlayN_ = 0;
    clickOn_ = false;
}

void PluginProcessor::captureSetRegion(int start, int end) noexcept {
    regionStart_.store(std::max(0, start), std::memory_order_release);
    regionEnd_.store(end > start ? end : 0, std::memory_order_release);
}

int PluginProcessor::captureRegionEnd() const noexcept {
    const int len = takeLen_.load(std::memory_order_acquire);
    const int e = regionEnd_.load(std::memory_order_acquire);
    return (e <= regionStart_.load(std::memory_order_acquire) || e > len) ? len : e;
}

void PluginProcessor::captureRecord() {
    regionStart_.store(0, std::memory_order_release);
    regionEnd_.store(0, std::memory_order_release);
    takePlay_.store(false, std::memory_order_release);
    takeRec_.store(false, std::memory_order_release);
    armState_.store(0, std::memory_order_release);
    takeLen_.store(0, std::memory_order_release);
    wetLen_.store(0, std::memory_order_release);
    takePos_.store(0, std::memory_order_release);
    takeVersion_.fetch_add(1, std::memory_order_acq_rel);
    if (metroOn_.load(std::memory_order_acquire)) {
        countInLeft_.store(4 * beatSamples_(), std::memory_order_relaxed);
        armState_.store(2, std::memory_order_release);
    } else {
        ringReset_.store(true, std::memory_order_release);
        armState_.store(1, std::memory_order_release);
    }
}

void PluginProcessor::capturePlay(double fromSeconds) {
    takeRec_.store(false, std::memory_order_release);
    const int len = takeLen_.load(std::memory_order_acquire);
    if (len <= 0) return;
    const int from = static_cast<int>(fromSeconds * recSampleRate_);
    takePos_.store(juce::jlimit(0, len - 1, from > 0 ? from : regionStart_.load(std::memory_order_acquire)), std::memory_order_release);
    takePlay_.store(true, std::memory_order_release);
}

void PluginProcessor::captureSeek(double seconds) noexcept {
    const int len = takeLen_.load(std::memory_order_acquire);
    if (len <= 0) return;
    takePos_.store(juce::jlimit(0, len - 1, static_cast<int>(seconds * recSampleRate_)), std::memory_order_release);
}

float PluginProcessor::capturePeak(int start, int end, bool heard) const noexcept {
    const auto& buf = heard ? wetBuf_ : takeBuf_;
    end = std::min({end, (heard ? wetLen_ : takeLen_).load(std::memory_order_acquire), static_cast<int>(buf.size())});
    float m = 0.0f;
    for (int i = std::max(0, start); i < end; ++i) m = std::max(m, std::abs(buf[static_cast<std::size_t>(i)]));
    return m;
}

void PluginProcessor::captureStop() noexcept {
    armState_.store(0, std::memory_order_release);
    takeRec_.store(false, std::memory_order_release);
    takePlay_.store(false, std::memory_order_release);
}

void PluginProcessor::captureFinishTake() {
    if (takeRec_.load(std::memory_order_acquire) || takeBuf_.empty()) return;
    juce::Thread::sleep(3);   // the audio thread may be finishing its last block
    const int cap = static_cast<int>(takeBuf_.size());
    const int len = takeLen_.load(std::memory_order_acquire);
    if (len <= 0) return;
    const bool wet = wetLen_.load(std::memory_order_acquire) >= len;
    int newLen = len;
    if (metroOn_.load(std::memory_order_acquire)) {
        // Whole bars, so the loop stays in time (pad a short last bar with silence).
        const int bar = 4 * beatSamples_();
        const int bars = std::max(1, static_cast<int>(std::lround(static_cast<double>(len) / bar)));
        newLen = std::min(cap, bars * bar);
        for (int i = len; i < newLen; ++i) {
            takeBuf_[static_cast<std::size_t>(i)] = 0.0f;
            wetBuf_[static_cast<std::size_t>(i)] = 0.0f;
        }
    } else {
        // Don't cut anything: set the play/loop range from where the sound
        // starts to just after the last note rings out (0.6 s). The handles
        // on the waveform move it.
        float peak = 0.0f;
        for (int i = 0; i < len; ++i) peak = std::max(peak, std::abs(takeBuf_[static_cast<std::size_t>(i)]));
        const float thr = std::max(0.008f, 0.06f * peak);
        int first = 0;
        while (first < len - 1 && std::abs(takeBuf_[static_cast<std::size_t>(first)]) < thr) ++first;
        int last = len - 1;
        while (last > first && std::abs(takeBuf_[static_cast<std::size_t>(last)]) < thr) --last;
        const int start = std::max(0, first - static_cast<int>(0.05 * recSampleRate_));
        const int end = std::min(len, last + static_cast<int>(0.6 * recSampleRate_));
        captureSetRegion(start, end >= len ? 0 : end);
    }
    if (newLen != len) {
        takeLen_.store(newLen, std::memory_order_release);
        if (wet) wetLen_.store(newLen, std::memory_order_release);
        takeVersion_.fetch_add(1, std::memory_order_acq_rel);
    }
}

void PluginProcessor::captureClear() {
    captureStop();
    juce::Thread::sleep(2);
    takeLen_.store(0, std::memory_order_release);
    wetLen_.store(0, std::memory_order_release);
    takePos_.store(0, std::memory_order_release);
    captureSetRegion(0, 0);
    takeVersion_.fetch_add(1, std::memory_order_acq_rel);
}

double PluginProcessor::captureSeconds() const noexcept {
    return recSampleRate_ > 0.0 ? takeLen_.load(std::memory_order_acquire) / recSampleRate_ : 0.0;
}

double PluginProcessor::capturePositionSeconds() const noexcept {
    if (!takePlay_.load(std::memory_order_acquire)) return 0.0;
    return recSampleRate_ > 0.0 ? takePos_.load(std::memory_order_acquire) / recSampleRate_ : 0.0;
}

std::vector<float> PluginProcessor::captureTake(bool heard) {
    takeRec_.store(false, std::memory_order_release);
    juce::Thread::sleep(5);   // the audio thread may be finishing a block; it only writes below the lengths
    const auto& buf = heard ? wetBuf_ : takeBuf_;
    const int n = std::min((heard ? wetLen_ : takeLen_).load(std::memory_order_acquire), static_cast<int>(buf.size()));
    return std::vector<float>(buf.begin(), buf.begin() + std::max(0, n));
}

bool PluginProcessor::captureLoad(std::vector<float> dry, std::vector<float> heard, double sampleRate) {
    if (dry.empty() || takeBuf_.empty() || !(sampleRate > 0.0)) return false;
    captureStop();
    juce::Thread::sleep(5);   // let the audio thread see the stop before the buffers change
    // Resample to the running rate (linear is fine for playing a take back).
    const double ratio = sampleRate / recSampleRate_;
    auto fill = [&](const std::vector<float>& in, std::vector<float>& out) {
        if (in.empty()) return 0;
        const int n = std::min(static_cast<int>(out.size()), static_cast<int>(static_cast<double>(in.size()) / ratio));
        for (int i = 0; i < n; ++i) {
            const double s = i * ratio;
            const auto a = static_cast<std::size_t>(s);
            const auto b = std::min(a + 1, in.size() - 1);
            const float t = static_cast<float>(s - static_cast<double>(a));
            out[static_cast<std::size_t>(i)] = in[a] + (in[b] - in[a]) * t;
        }
        return n;
    };
    const int n = fill(dry, takeBuf_);
    const int w = fill(heard, wetBuf_);
    takeLen_.store(n, std::memory_order_release);
    wetLen_.store(w >= n ? n : 0, std::memory_order_release);   // a shorter heard version is ignored
    takePos_.store(0, std::memory_order_release);
    captureSetRegion(0, 0);
    takeVersion_.fetch_add(1, std::memory_order_acq_rel);
    return n > 0;
}

void PluginProcessor::captureAndReplay_(float* mono, int numSamples) noexcept {
    if (capBuf_[0].empty()) return;
    const int capN = static_cast<int>(capBuf_[0].size());
    // 1) Capture: an attack (fast envelope jumps well above the slow one, above
    //    -45 dBFS) starts recording into the spare buffer for 1.5 s.
    for (int i = 0; i < numSamples; ++i) {
        const float a = std::abs(mono[i]);
        capEnvFast_ = a > capEnvFast_ ? capEnvAtk_ * capEnvFast_ + (1.0f - capEnvAtk_) * a
                                      : capEnvRelFast_ * capEnvFast_ + (1.0f - capEnvRelFast_) * a;
        capEnvSlow_ = capEnvRelSlow_ * capEnvSlow_ + (1.0f - capEnvRelSlow_) * a;
        quietSamples_ = capEnvFast_ < 0.0056f ? quietSamples_ + 1 : 0;   // -45 dBFS
        if (capRefractory_ > 0) --capRefractory_;
        if (capWriting_ < 0 && capRefractory_ == 0 && capEnvFast_ > 0.0056f && capEnvFast_ > 3.0f * capEnvSlow_ + 0.002f) {
            const int last = lastCapture_.load(std::memory_order_relaxed);
            capWriting_ = (last == 0) ? 1 : 0;
            // Don't overwrite the buffer that is being replayed right now.
            if (replayPos_ >= 0 && replaySrc_ == capBuf_[static_cast<std::size_t>(capWriting_)].data()) capWriting_ = -1;
            capPos_ = 0;
            capRefractory_ = static_cast<int>(getSampleRate() * 0.12);
        }
        if (capWriting_ >= 0) {
            auto& b = capBuf_[static_cast<std::size_t>(capWriting_)];
            b[static_cast<std::size_t>(capPos_++)] = mono[i];
            if (capPos_ >= capN) {
                capLen_[static_cast<std::size_t>(capWriting_)] = capN;
                lastCapture_.store(capWriting_, std::memory_order_release);
                capWriting_ = -1;
            }
        }
    }
    // 2) Replay request: start once the guitar is quiet, never while muted.
    if (replayRequest_.load(std::memory_order_acquire)
        && quietSamples_ > static_cast<int>(getSampleRate() * 0.5) && !isOutputMuted()) {
        replayRequest_.store(false, std::memory_order_release);
        const int last = lastCapture_.load(std::memory_order_acquire);
        replaySrc_ = last >= 0 ? capBuf_[static_cast<std::size_t>(last)].data() : fallbackE2_.data();
        replayLen_ = last >= 0 ? capLen_[static_cast<std::size_t>(last)] : static_cast<int>(fallbackE2_.size());
        replayPos_ = 0;
    }
    // 3) Mix the replayed note into the input, as if it were just played.
    if (replayPos_ >= 0 && replaySrc_ != nullptr) {
        for (int i = 0; i < numSamples && replayPos_ < replayLen_; ++i, ++replayPos_) {
            const float fadeOut = std::min(1.0f, static_cast<float>(replayLen_ - replayPos_) / 2000.0f);
            mono[i] += replaySrc_[replayPos_] * fadeOut;
        }
        if (replayPos_ >= replayLen_) { replayPos_ = -1; replaySrc_ = nullptr; }
    }
}

audio::GuitarSynth::Settings PluginProcessor::synthSettingsFromParams() const {
    audio::GuitarSynth::Settings s;
    if (synthSoundParam_ == nullptr) return s;
    s.sound = static_cast<audio::GuitarSynth::Sound>(synthSoundParam_->getIndex());
    s.tone  = synthParams_[0]->get(); s.drive = synthParams_[1]->get();
    s.glide = synthParams_[2]->get(); s.space = synthParams_[3]->get();
    s.wah   = synthParams_[4]->get(); s.talk  = synthParams_[5]->get();
    s.sub   = synthParams_[6]->get();
    return s;
}

void PluginProcessor::setSynthSettings(const audio::GuitarSynth::Settings& s) {
    if (synthSoundParam_ == nullptr) return;
    synthChosen_ = true;
    synthSoundParam_->setValueNotifyingHost(synthSoundParam_->convertTo0to1((float) static_cast<int>(s.sound)));
    const float v[7] = {s.tone, s.drive, s.glide, s.space, s.wah, s.talk, s.sub};
    for (std::size_t i = 0; i < 7; ++i) synthParams_[i]->setValueNotifyingHost(v[i]);
    graph_.guitarSynth().setSettings(s);
}

void PluginProcessor::beginTalkMouthGesture() {
    if (talkVowelParam_ == nullptr || talkGesture_) return;
    talkGesture_ = true;
    talkVowelParam_->beginChangeGesture(); talkMouthParam_->beginChangeGesture();
}

void PluginProcessor::endTalkMouthGesture() {
    if (talkVowelParam_ == nullptr || !talkGesture_) return;
    talkGesture_ = false;
    talkVowelParam_->endChangeGesture(); talkMouthParam_->endChangeGesture();
}

void PluginProcessor::setTalkMouth(float vowel, float open, bool manual) {
    if (talkVowelParam_ == nullptr) return;
    talkVowelParam_->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, vowel));
    talkMouthParam_->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, open));
    if (talkManualParam_->get() != manual) {   // a change, not every drag step
        talkManualParam_->beginChangeGesture();
        talkManualParam_->setValueNotifyingHost(manual ? 1.0f : 0.0f);
        talkManualParam_->endChangeGesture();
    }
    graph_.guitarSynth().setMouth(vowel, open);
    graph_.guitarSynth().setMouthManual(manual);
}

void PluginProcessor::syncHostParameters_() {
    graph_.guitarSynth().setSettings(synthSettingsFromParams());
    if (talkVowelParam_ != nullptr) {
        graph_.guitarSynth().setMouth(talkVowelParam_->get(), talkMouthParam_->get());
        graph_.guitarSynth().setMouthManual(talkManualParam_->get());
    }

    // Scene. A parameter change since the last sync = the host asked; otherwise
    // mirror whatever the plugin is doing (UI click, MIDI, restored state).
    const int engineScene = sceneEngine_.getActiveSceneId();
    const int wantScene = sceneParam_->get();
    if (wantScene != appliedScene_) {
        appliedScene_ = wantScene;
        if (wantScene != engineScene) {
            log::info("scene -> " + juce::String(wantScene) + " (host parameter)");
            sceneEngine_.activateScene(wantScene);
        }
    } else if (engineScene >= 0 && engineScene <= kMaxSceneId && engineScene != wantScene) {
        appliedScene_ = engineScene;
        *sceneParam_ = engineScene;
    }

    // Voice pack for the current scene.
    const int engineVoice = activeVoiceIndex();
    const int wantVoice = voiceParam_->get();
    if (wantVoice != appliedVoice_) {
        appliedVoice_ = wantVoice;
        if (wantVoice != engineVoice) setActiveVoiceIndex(wantVoice);
    } else if (engineVoice >= 0 && engineVoice <= kMaxVoiceIndex && engineVoice != wantVoice) {
        appliedVoice_ = engineVoice;
        *voiceParam_ = engineVoice;
    }

    // Vowel on/off switches (sung scenes).
    std::uint32_t wantMask = 0;
    for (int i = 0; i < kNumVowels; ++i)
        if (vowelParams_[i]->get()) wantMask |= (1u << i);
    const std::uint32_t engineMask = sungVowelMask() & 0x1Fu;
    if (wantMask != appliedVowelMask_) {
        appliedVowelMask_ = wantMask;
        if (wantMask != engineMask) setSungVowelMask(wantMask);
    } else if (engineMask != wantMask) {
        appliedVowelMask_ = engineMask;
        for (int i = 0; i < kNumVowels; ++i) *vowelParams_[i] = ((engineMask >> i) & 1u) != 0;
    }

    // Note-onset sensitivity.
    const float engineSens = onsetSensitivityDb();
    const float wantSens = sensitivityParam_->get();
    if (std::abs(wantSens - appliedSensitivity_) > 0.01f) {
        appliedSensitivity_ = wantSens;
        if (std::abs(wantSens - engineSens) > 0.01f) setOnsetSensitivityDb(wantSens);
    } else if (std::abs(engineSens - wantSens) > 0.01f) {
        appliedSensitivity_ = engineSens;
        *sensitivityParam_ = engineSens;
    }
}

class PluginProcessor::HostMidiPoller : public juce::Timer {
public:
    explicit HostMidiPoller(PluginProcessor& p) : p_(p) { startTimerHz(30); }
    ~HostMidiPoller() override { stopTimer(); }
    void timerCallback() override {
        const int s = p_.pendingHostScene_.exchange(-1, std::memory_order_acquire);
        if (s >= 0) {
            log::info("scene -> " + juce::String(s) + " (host MIDI)");
            p_.sceneEngine_.activateScene(s);
        }

        if (p_.pendingPitchSingingToggle_.exchange(false, std::memory_order_acquire)) {
            log::info("pitch-singing toggle (host MIDI)");
            p_.togglePitchSinging();
        }
    }
private:
    PluginProcessor& p_;
};

PluginProcessor::PluginProcessor()
    : juce::AudioProcessor(BusesProperties()
        // Input bus default = stereo for both targets:
        //   Standalone: the JUCE wrapper exposes 2 channels when the user
        //     enables a stereo input device (e.g. Scarlett "Input 1+2").
        //     ch 0 = guitar, ch 1 = mic.
        //   AU (Logic): stereo aligns with how Logic creates audio tracks.
        //     With a mono default + stereo audio track, Logic's aufx
        //     negotiation can silently drop region playback while live input
        //     monitoring still works. Stereo default avoids that path.
        // isBusesLayoutSupported accepts mono OR stereo for either target,
        // so either wrapper can still negotiate down to mono if it wants.
        .withInput ("Input",  juce::AudioChannelSet::stereo(), true)
        .withInput ("Mic",    juce::AudioChannelSet::mono(),   false)  // sidechain, disabled by default
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    // When stderr is redirected to a file (e.g. `open --stderr foo.log`),
    // it's fully buffered, so the conversational-AI diagnostics never
    // appear until process exit. Force unbuffered so live tailing works.
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    // File logger: ~/Library/Logs/Guitar Speech/Guitar Speech <date>.log
    // (idempotent; first plugin instance wins). Critical for AU diagnosis —
    // stderr is dropped inside Logic's sandboxed AUHostingServiceXPC.
    log::init();
    log::info("PluginProcessor ctor wrapperType=" + juce::String((int)wrapperType));

    // Pre-baked Sung Direct voices (tools/gspeak_bake → <repo>/prebake/<hash>.bake)
    // load instantly instead of the ~5 min first-activation WORLD render.
    // iPhone: <app>/assets/prebake (the iOS build stages <repo>/prebake there).
    // Mac dev builds: read <repo>/prebake in place (not copied into the bundles,
    // it's ~450 MB). An installed AU in Logic falls back to its app-data cache.
    if (const auto shipped = AssetLocator::resolveRelativePath("prebake"); ! shipped.empty())
        audio::PrerenderCache::addSearchDirectory(juce::File(juce::String(shipped)));
    if (const auto source = AssetLocator::resolveSourceRelativePath("../prebake"); ! source.empty())
        audio::PrerenderCache::addSearchDirectory(juce::File(juce::String(source)));

    prefs_ = std::make_unique<ai::AppPreferences>(ai::AppPreferences::defaultPath());

    // MIDI is optional (see AppPreferences::midiEnabled): off by default on iPhone.
    if (prefs_->midiEnabled())
    midiRouter_ = std::make_unique<midi::MidiRouter>(
        [this, weakAlive = std::weak_ptr<std::atomic<bool>>(alive_)]
        (const juce::MidiMessage& msg) {
            // This runs on the message thread after a callAsync hop. If we
            // were destroyed between the hop and the dispatch, the weak_ptr
            // will fail to lock (or the atomic will read false) — bail out
            // before touching any members on a dead `this`.
            auto alive = weakAlive.lock();
            if (!alive || !alive->load(std::memory_order_acquire)) return;

            // Record last summary for the diagnostic UI: pack the first two
            // bytes of the MIDI message into one int (status<<16 | data1).
            const auto* raw = msg.getRawData();
            const int byte0 = (msg.getRawDataSize() >= 1) ? (raw[0] & 0xFF) : 0;
            const int byte1 = (msg.getRawDataSize() >= 2) ? (raw[1] & 0xFF) : 0;
            const int packed = (byte0 << 16) | byte1;
            lastMidiSummary_.store(packed, std::memory_order_relaxed);

            if (auto cmd = midiMapping_.translate(msg)) {
                if (cmd->type == midi::SceneCommandType::ActivateScene) {
                    log::info("scene -> " + juce::String(cmd->payload) + " (direct MIDI)");
                    sceneEngine_.activateScene(cmd->payload);
                } else if (cmd->type == midi::SceneCommandType::TogglePitchSinging) {
                    log::info("pitch-singing toggle (direct MIDI)");
                    graph_.setPitchSinging(!graph_.pitchSinging());
                }
                else if (cmd->type == midi::SceneCommandType::SetWetDry
                         && sceneEngine_.getActiveSceneId() == kSceneSynth
                         && synthSettingsFromParams().sound == audio::GuitarSynth::Sound::TalkBox) {
                    // Pedal A works the talk box mouth: heel = closed "oo", toe = open "ah".
                    const float t = juce::jlimit(0, 127, cmd->payload) / 127.0f;
                    setTalkMouth(1.0f - 0.5f * t, 0.1f + 0.9f * t, true);
                }
                // Otherwise SetWetDry / SetMasterGain are recognized but no-op;
                // expression-pedal continuous control wires through later.
            }

            // AI pedal dispatch — runs after scene-change handling so a pedal can
            // (in principle) trigger both. In stock defaults the AI bindings are -1
            // so this is a no-op until the user configures FCB AI pedals.
            if (msg.isProgramChange() && engine_) {
                const int pc = msg.getProgramChangeNumber();
                auto action = midiMapping_.decodeAi(pc, false);
                switch (action) {
                    case midi::AiAction::PttToggle:  engine_->startTurn();         break;
                    case midi::AiAction::ClearChat:  engine_->clearConversation(); break;
                    case midi::AiAction::CancelTurn: engine_->cancelTurn();        break;
                    case midi::AiAction::None:        break;
                }
            }
        });

    if (const char* env = std::getenv("GUITAR_DSP_HOT_RELOAD"); env && std::string(env) == "1") {
        assetsPoller_ = std::make_unique<AssetsPoller>(*this);
        assetsPoller_->startTimer(2000);
    }

    // Only honor host MIDI when running as a plugin; the standalone uses its
    // own direct-CoreMIDI MidiRouter (avoids double-triggering).
    if (wrapperType != wrapperType_Standalone)
        hostMidiPoller_ = std::make_unique<HostMidiPoller>(*this);

    // Silence watchdog: detects "audio went quiet while input was present" and
    // "audio thread stopped firing processBlock" — one log line per event.
    silenceWatchdog_ = std::make_unique<SilenceWatchdog>(*this);

    // Host-visible parameters (scene, voice, vowels, sensitivity) and their sync.
    // Feedback safety (G25a): the standalone stays silent until its route rule
    // has read the route (FeedbackSafety). Replaces the iPhone's blanket
    // start-muted; plugin hosts are never touched (D46).
    if (juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone)
        setSafetyMuted(true);
    createHostParameters_();
    // Ear-safe limiter starts on (2026-12-11); a saved state can turn it off.
    {
        const app::PluginStateData defaults;
        setLimiterEnabled(defaults.limiterEnabled);
        setLimiterThresholdDb(defaults.limiterThresholdDb);
    }
    appliedScene_ = sceneParam_->get();
    appliedVoice_ = voiceParam_->get();
    appliedSensitivity_ = sensitivityParam_->get();
    parameterSync_ = std::make_unique<ParameterSync>(*this);

    // Conversational AI subsystem.

    whisper_ = std::make_unique<ai::WhisperTranscriber>(
        juce::File(juce::String(AssetLocator::whisperModelPath())));

    rebuildLlmClient();

    personas_.setSessionQaDoc(&sessionQaDoc_);

    engine_ = std::make_unique<ai::ConversationEngine>(
        *whisper_, llm_, micCapture_, convBuf_, personas_,
        [this](std::string text){ onLlmResponse(text); });
    engine_->setCannedFallbackEnabled(prefs_->cannedFallbackOnLlmError());
}

PluginProcessor::~PluginProcessor() {
    // Mark dead before member destructors run. Any callAsync lambdas
    // already queued by MidiRouter will see this and bail out instead
    // of dereferencing a half-destroyed `this`.
    alive_->store(false, std::memory_order_release);
    parameterSync_.reset();   // stop syncing before the scene engine and graph go away
    log::info("PluginProcessor dtor");
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    log::info("prepareToPlay sr=" + juce::String(sampleRate, 1)
              + " block=" + juce::String(samplesPerBlock));
    graph_.prepare(sampleRate, samplesPerBlock);
    graph_.setOnsetAdaptive(prefs_ != nullptr && prefs_->adaptiveTrigger());   // G26
    micCapture_.prepare(sampleRate, 1);
    monoScratch_.assign(static_cast<std::size_t>(samplesPerBlock), 0.0f);
    rawScratch_.assign(static_cast<std::size_t>(samplesPerBlock), 0.0f);
    bypassMix_ = isBypassed() ? 1.0f : 0.0f;
    recOn_.store(false);
    recSampleRate_ = sampleRate;
    recBuf_.assign(static_cast<std::size_t>(sampleRate * 12.0) + 1, 0.0f);
    {   // Capture take: keep it across re-prepares at the same rate.
        const auto takeN = static_cast<std::size_t>(sampleRate * kCaptureSeconds);
        takeRec_.store(false); takePlay_.store(false);
        if (takeBuf_.size() != takeN || wetBuf_.size() != takeN) {
            takeBuf_.assign(takeN, 0.0f); wetBuf_.assign(takeN, 0.0f);
            takeLen_.store(0); wetLen_.store(0);
        }
        takePos_.store(0);
        overlay_.assign(static_cast<std::size_t>(std::max(samplesPerBlock, 8192)), 0.0f);
        dryRing_.assign(static_cast<std::size_t>(sampleRate * 0.12), 0.0f);
        wetRing_.assign(dryRing_.size(), 0.0f);
        ringPos_ = 0; ringFill_ = 0; armState_.store(0);
        // Metronome clicks: short decaying sines (higher on beat 1).
        auto makeClick = [sampleRate](double hz, float gain) {
            std::vector<float> v(static_cast<std::size_t>(sampleRate * 0.03));
            for (std::size_t i = 0; i < v.size(); ++i) {
                const double t = static_cast<double>(i) / sampleRate;
                v[i] = gain * static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * hz * t) * std::exp(-t * 160.0));
            }
            return v;
        };
        clickAccent_ = makeClick(1760.0, 0.45f);
        clickBeat_ = makeClick(1175.0, 0.3f);
        recBlockN_ = 0; overlayN_ = 0;
    }

    // Replay-last-note buffers (1.5 s each) and the plucked-E2 stand-in.
    {
        const auto capN = static_cast<std::size_t>(sampleRate * 1.5);
        for (auto& b : capBuf_) b.assign(capN, 0.0f);
        capLen_ = {0, 0}; capWriting_ = -1; capPos_ = 0; lastCapture_.store(-1);
        replayPos_ = -1; replaySrc_ = nullptr;
        fallbackE2_.assign(capN, 0.0f);
        const int period = std::max(2, static_cast<int>(std::round(sampleRate / 82.41)));
        std::vector<float> line(static_cast<std::size_t>(period));
        juce::Random rnd(82);
        for (auto& v : line) v = rnd.nextFloat() * 2.0f - 1.0f;
        float prev = 0.0f;
        for (std::size_t i = 0; i < capN; ++i) {
            const auto k = i % line.size();
            const float x = line[k];
            line[k] = 0.996f * 0.5f * (x + prev);   // Karplus-Strong: averaged, slowly decaying
            prev = x;
            fallbackE2_[i] = 0.35f * x;
        }
        auto coeff = [sampleRate](float ms) { return std::exp(-1.0f / static_cast<float>(sampleRate * ms * 0.001)); };
        capEnvAtk_ = coeff(1.0f); capEnvRelFast_ = coeff(30.0f); capEnvRelSlow_ = coeff(400.0f);
        capEnvFast_ = capEnvSlow_ = 0.0f; quietSamples_ = 0; capRefractory_ = 0;
    }

    if (sceneEngine_.getSceneCount() == 0) {
        const auto dir = AssetLocator::scenesDirectory();
        auto scenes = scenes::SceneLibrary::loadDirectory(dir);
        if (scenes.empty()) scenes.push_back(scenes::Scene::defaults(0));
        sceneEngine_.loadScenes(std::move(scenes));
        // Default to Bypass (id 13, dryWet=0) on first load so a freshly
        // inserted AU passes audio through. The live demo scenes are 85-95%
        // wet and silence any source that doesn't trigger guitar onsets
        // (recorded clips, other tracks). setStateInformation (called next
        // by the host for saved projects) will override this with the saved
        // sceneId — fresh insertion lands on Bypass; reopened projects
        // restore whatever scene was active when saved.
        // Bypass scene is now at slot 13 (was 11 before sung-vowels landed).
        log::info("scene -> 13 (Bypass on fresh load)");
        sceneEngine_.activateScene(13);
    }

    prebakedTtsSource_ = std::make_unique<audio::PrebakedTTSSource>(
        AssetLocator::ttsDirectory());
    prebakedTtsSource_->prepare(sampleRate);

    vocalGuitarSource_ = std::make_unique<audio::PrebakedTTSSource>(
        AssetLocator::vocalGuitarClipsDirectory());
    vocalGuitarSource_->prepare(sampleRate);

    // Tear down prewarmer (joins its worker thread) BEFORE replacing the
    // AppleTTSSource it references. Otherwise the worker could call
    // synthesize() on a destroyed source if prepareToPlay() is invoked
    // a second time (e.g. host sample-rate change).
    applePrewarmer_.reset();
    appleTtsSource_ = std::make_unique<audio::AppleTTSSource>();
    appleTtsSource_->prepare(sampleRate);

    applePrewarmer_ = std::make_unique<audio::TTSPrewarmer>(*appleTtsSource_);
    if (!perWordSynth_) perWordSynth_ = std::make_unique<audio::PerWordSynth>(4);
    perWordSynth_->prepare(sampleRate);

    // Enqueue every Apple-source scene's text for background synthesis.
    sceneEngine_.forEachScene([this](const scenes::Scene& s) {
        if (s.tts.source == "apple" && !s.tts.text.empty()) {
            if (!s.tts.voice.empty()) appleTtsSource_->setVoice(s.tts.voice);
            applePrewarmer_->enqueue(s.tts.text);
        }
    });

    // Tear down the piper prewarmer first if it exists (same lifetime
    // rule as apple: prewarmer's worker may be calling synthesize on
    // the old source).
    piperPrewarmer_.reset();
    piperTtsSource_ = std::make_unique<audio::PiperTTSSource>(
        AssetLocator::piperBinaryPath(),
        AssetLocator::defaultPiperVoicePath());
    piperTtsSource_->prepare(sampleRate);

    piperPrewarmer_ = std::make_unique<audio::TTSPrewarmer>(*piperTtsSource_);

    // Enqueue every Piper-source scene's text for background synthesis.
    sceneEngine_.forEachScene([this](const scenes::Scene& s) {
        if (s.tts.source == "piper" && !s.tts.text.empty()) {
            piperPrewarmer_->enqueue(s.tts.text);
        }
    });

    // PhonemeExtractor uses the espeak-ng binary shipped next to Piper.
    phonemeExtractor_ = std::make_unique<audio::PhonemeExtractor>(
        AssetLocator::espeakBinaryPath());

    // Load the default RAVE model. The RavePanel picker can swap to any of
    // the bundled models at runtime via swapRaveModelByName. Graceful
    // degradation: if the file is missing, status flips to Unavailable and
    // scene 5 passes dry guitar through.
    graph_.loadRaveModel(AssetLocator::resolveRelativePath(
        std::string("assets/models/") + raveModelOptions()[0].filename));

    currentTtsClipKey_.clear();
    lastSeenSceneId_ = -1;
    graph_.ttsClipPlayer().setClip(nullptr);
}

void PluginProcessor::releaseResources() {
    log::info("releaseResources");
    graph_.reset();
}

void PluginProcessor::numChannelsChanged() {
    log::info("numChannelsChanged in=" + juce::String(getTotalNumInputChannels())
              + " out=" + juce::String(getTotalNumOutputChannels()));
}

void PluginProcessor::processorLayoutsChanged() {
    juce::String desc;
    for (int b = 0; b < getBusCount(true);  ++b)
        desc += "in["  + juce::String(b) + "]=" + getChannelLayoutOfBus(true,  b).getDescription() + " ";
    for (int b = 0; b < getBusCount(false); ++b)
        desc += "out[" + juce::String(b) + "]=" + getChannelLayoutOfBus(false, b).getDescription() + " ";
    log::info("processorLayoutsChanged " + desc);
}

void PluginProcessor::setMidiPreferredDeviceName(const juce::String& name) {
    if (midiRouter_) midiRouter_->setPreferredDeviceName(name);
}

void PluginProcessor::installEditedPhonemeClip(audio::TTSClipPtr clip) {
    if (!clip) return;
    graph_.phonemeSteppedPlayer().setClip(clip);
    lastPhonemeClip_ = clip;
}

void PluginProcessor::installEditedV1Clip(audio::TTSClipPtr clip) {
    lastV1Clip_ = clip;
    graph_.noteSteppedPlayer().setClip(clip);
}

void PluginProcessor::installImportedClip(audio::TTSClipPtr clip) {
    if (!clip || clip->samples.empty()) return;

    // Match the v1 branch of tryAutoLoadGspeak_ (see PluginProcessor.cpp:297-305).
    graph_.clipBankPlayer().setBank({});
    graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::NoteStepped);
    graph_.setActiveSpeechPlayer(audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
    graph_.ttsClipPlayer().setClip(nullptr);
    graph_.phonemeSteppedPlayer().setClip(nullptr);
    lastPhonemeClip_.reset();
    installEditedV1Clip(clip);
    graph_.noteSteppedPlayer().setLoop(true);
}

juce::String PluginProcessor::activeSceneGspeakPath() const {
    return juce::String(sceneEngine_.getActiveScene().gspeakPath);
}

juce::String PluginProcessor::currentSayText() const {
    return sayPanel_ ? sayPanel_->currentText() : juce::String{};
}

void PluginProcessor::setSayPanelText(juce::String t) {
    if (sayPanel_) sayPanel_->setText(std::move(t));
}

void PluginProcessor::flashStatusMessage(juce::String msg, int durationMs) {
    if (ttsStatusBar_) ttsStatusBar_->flashMessage(std::move(msg), durationMs);
}

double PluginProcessor::currentSampleRate() const noexcept {
    return getSampleRate();
}

bool PluginProcessor::tryAutoLoadGspeak_(const scenes::Scene& scene) {
    // Use voice-pack-aware resolved path when set.
    const int idx = activeVoiceIndex();
    const auto resolved = scene.resolvedGspeakPath(idx);
    if (resolved.empty() || !scene.gspeakAutoLoad) return false;

    const auto path = AssetLocator::resolveForRead(resolved);
    if (path.empty()) {
        if (ttsStatusBar_)
            ttsStatusBar_->flashMessage(
                juce::String(resolved) + " missing - using fallback", 5000);
        return false;
    }
    juce::File file(path);
    auto loaded = audio::GspeakBundle::read(file, getSampleRate());
    if (!loaded.has_value()) {
        if (ttsStatusBar_)
            ttsStatusBar_->flashMessage(
                juce::String(resolved) + " missing - using fallback", 5000);
        return false;
    }

    // Configure the player + modulator state for the scene, then install the clip.
    graph_.setClarity(scene.tts.clarity);
    if (scene.tts.wordSync == "latch")
        graph_.setWordSyncMode(audio::WordSyncMode::Latch);
    else if (scene.tts.wordSync == "advance")
        graph_.setWordSyncMode(audio::WordSyncMode::Advance);
    else if (scene.tts.wordSync == "syllable")
        graph_.setWordSyncMode(audio::WordSyncMode::Syllable);

    // SungDirect branch (scene 12): directShift.enabled drives routing to the
    // new SungDirectPath wet-bus. Split the master clip into per-grain sub-clips
    // keyed by bankKey and feed them to SungDirectPath. The vocoder + clip-bank
    // player are cleared so they don't bleed into this scene's output.
    if (scene.directShift.enabled) {
        auto bank = splitMasterClipIntoBank_(loaded->clip);
        sungBankForUi_ = bank;   // message thread copy for the simple screen's waveform
        // Hash the master clip's audio so SungDirectPath can locate (or
        // create) the matching on-disk .bake cache. Re-built bundles get a
        // different hash → different cache file → forced re-render.
        std::string bundleHash;
        if (loaded->clip && ! loaded->clip->samples.empty()) {
            bundleHash = audio::PrerenderCache::hashBytes(
                loaded->clip->samples.data(),
                loaded->clip->samples.size() * sizeof(float));
        }
        // Push the bank into SungDirectPath. First activation per voice
        // pre-renders (~90 s, background thread). Subsequent activations
        // mmap the cached file (~instant).
        graph_.sungDirectPath().setGrainsForBank(bank, bundleHash);
        graph_.sungDirectPath().setPortamentoMs(scene.directShift.portamentoMs);
        graph_.sungDirectPath().setFormantTintSemitones(
            scene.directShift.formantTintSemitones);
        log::info("wetSource -> SungDirect (gspeak autoload)");
        graph_.setWetSource(audio::AudioGraph::WetSource::SungDirect);

        // Clear vocoder + bank players so a prior scene doesn't bleed in.
        graph_.clipBankPlayer().setBank({});
        graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::NoteStepped);
        graph_.setActiveSpeechPlayer(
            audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
        graph_.ttsClipPlayer().setClip(nullptr);
        graph_.noteSteppedPlayer().setClip(nullptr);
        graph_.phonemeSteppedPlayer().setClip(nullptr);
        lastPhonemeClip_.reset();

        if (sayPanel_) sayPanel_->setText(juce::String(loaded->text));
        currentTtsClipKey_ = std::string("gspeak:") + resolved;
        return true;
    }

    // I7: Reset WetSource to Vocoder when leaving a directShift scene (or when
    // landing on a non-directShift scene that skipped the directShift branch above).
    // Without this, scene 12 → scene 11 transitions leave the wet bus on SungDirect.
    log::info("wetSource -> Vocoder (gspeak autoload non-directShift)");
    graph_.setWetSource(audio::AudioGraph::WetSource::Vocoder);

    // Clear any leftover clip-bank state from a previous scene (e.g. scene 2
    // Vocal-Guitar). The normal scene-activation paths do this branch-by-branch;
    // the autoload helper has to be explicit because it short-circuits them.
    graph_.clipBankPlayer().setBank({});
    // Modulator routes through the note-stepped (v1) / phoneme-stepped (v2)
    // player so onset-driven plucks actually advance through words / syllables.
    // The normal-path equivalents are at PluginProcessor.cpp ~797 (v2) and ~850 (v1).
    graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::NoteStepped);

    if (loaded->isV2) {
        graph_.setActiveSpeechPlayer(
            audio::AudioGraph::ActiveSpeechPlayer::PhonemeStepped);
        graph_.phonemeSteppedPlayer().setMaxSustainMs(scene.speech.maxSustainMs);
        graph_.ttsClipPlayer().setClip(nullptr);
        installEditedPhonemeClip(loaded->clip);
        graph_.phonemeSteppedPlayer().setLoop(true);
        // Push to the v1 player too, mirroring the normal v2 path — safe
        // because the inactive player is muted by setActiveSpeechPlayer.
        graph_.noteSteppedPlayer().setClip(loaded->clip);
    } else {
        graph_.setActiveSpeechPlayer(
            audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
        graph_.ttsClipPlayer().setClip(nullptr);
        graph_.phonemeSteppedPlayer().setClip(nullptr);
        lastPhonemeClip_.reset();
        installEditedV1Clip(loaded->clip);
        graph_.noteSteppedPlayer().setLoop(true);
    }

    if (sayPanel_) sayPanel_->setText(juce::String(loaded->text));

    // Mark the clip-key as "consumed" so the normal-path early-return
    // (`if (key == currentTtsClipKey_) return;`) fires if this scene is
    // re-activated without changing the bundle.
    currentTtsClipKey_ = std::string("gspeak:") + resolved;
    return true;
}

std::vector<audio::TTSClipPtr>
PluginProcessor::splitMasterClipIntoBank_(audio::TTSClipPtr master) {
    std::vector<audio::TTSClipPtr> out;
    if (!master) return out;
    const std::size_t totalSamples = master->samples.size();
    for (const auto& p : master->phonemes) {
        // Guard against out-of-range phoneme boundaries (can happen if the
        // resample scale nudged an endSample past the real end).
        const std::size_t start = std::min(p.startSample, totalSamples);
        const std::size_t end   = std::min(p.endSample,   totalSamples);
        if (end <= start) continue;  // skip zero-length grains

        auto sub = std::make_shared<audio::TTSClip>();
        sub->sampleRate = master->sampleRate;
        sub->samples.assign(master->samples.begin() + static_cast<std::ptrdiff_t>(start),
                            master->samples.begin() + static_cast<std::ptrdiff_t>(end));

        // Prefer per-phoneme bankKey (populated by GspeakBundle::read for v2
        // multi-grain bundles). Fall back to a vowel-label heuristic for older
        // bundles that don't carry per-phoneme bankKey.
        if (!p.bankKey.empty()) {
            sub->bankKey       = p.bankKey;
            sub->anchorPitchHz = p.anchorPitchHz;
        } else {
            // Heuristic: map vowel label → bankKey.
            //
            // Convention (I6): bundles built by tools/build_sung_vowel_bundle.py
            // write single-character IPA labels ("a","e","i","o","u"). This
            // heuristic matches that convention only. Legacy v2 bundles produced
            // by espeak-ng use multi-character labels (e.g. "AE", "IH", "OW")
            // which will fall through to the "sung_ah" default here — acceptable
            // because those bundles do not carry anchorPitchHz metadata either,
            // so the per-grain anchor path (I1) would have fallen back to 220 Hz
            // regardless. Do not change the single-char mapping without updating
            // tools/build_sung_vowel_bundle.py to match.
            if      (p.label == "a")  sub->bankKey = "sung_ah";
            else if (p.label == "e")  sub->bankKey = "sung_eh";
            else if (p.label == "i")  sub->bankKey = "sung_ee";
            else if (p.label == "o")  sub->bankKey = "sung_oh";
            else if (p.label == "u")  sub->bankKey = "sung_oo";
            else                       sub->bankKey = "sung_ah";  // safe default for unknown labels
            sub->anchorPitchHz = 0.0f;  // unknown in legacy bundles
        }
        sub->variantTag = master->variantTag;

        out.push_back(std::const_pointer_cast<const audio::TTSClip>(sub));
    }
    return out;
}

int PluginProcessor::activeVoiceIndex() const noexcept {
    const int id = sceneEngine_.getActiveSceneId();
    auto it = stateData_.activeVoiceIndexByScene.find(id);
    if (it != stateData_.activeVoiceIndexByScene.end()) return it->second;
    const auto& s = sceneEngine_.getActiveScene();
    return s.defaultVoiceIndex;
}

void PluginProcessor::setActiveVoiceIndex(int idx) {
    const auto& scene = sceneEngine_.getActiveScene();
    if (scene.voicePacks.empty()) return;
    if (idx < 0) idx = 0;
    if (idx >= static_cast<int>(scene.voicePacks.size()))
        idx = static_cast<int>(scene.voicePacks.size()) - 1;
    const int id = scene.id;
    stateData_.activeVoiceIndexByScene[id] = idx;

    // Arm the 50 ms output fade BEFORE the bundle reload so the audio
    // thread starts ramping immediately.
    voicePackSwapFadeSamples_.store(
        static_cast<int>(0.050 * getSampleRate()),
        std::memory_order_relaxed);
    voicePackSwapFadeArmed_.store(true, std::memory_order_release);

    // Re-use the existing auto-load path. tryAutoLoadGspeak_ reads
    // scene.gspeakPath; temporarily swap in the resolved path.
    auto sceneCopy        = scene;
    sceneCopy.gspeakPath  = scene.resolvedGspeakPath(idx);
    sceneCopy.gspeakAutoLoad = true;
    (void) tryAutoLoadGspeak_(sceneCopy);
}

// Ask the AI (Settings): the first choice, then the others switched on, each
// tried in turn until one answers (FallbackLlmClient). Default: Apple
// Intelligence on this device, then Claude (if a key is set), then Ollama.
void PluginProcessor::rebuildLlmClient() {
    std::vector<std::shared_ptr<ai::ILlmClient>> chain;
    for (const auto& p : prefs_->aiOrder()) {
        if (p == "apple")  chain.push_back(std::make_shared<ai::AppleLlmClient>());
        if (p == "claude") chain.push_back(std::make_shared<ai::AnthropicClient>(http_, prefs_->anthropicApiKey(), prefs_->claudeModel()));
        if (p == "ollama") chain.push_back(std::make_shared<ai::OllamaClient>(http_, prefs_->ollamaEndpoint(), prefs_->ollamaModel()));
    }
    llm_ = std::make_shared<ai::FallbackLlmClient>(std::move(chain));
    if (engine_) engine_->setLlmClient(llm_);
}

// Saved with the plugin state; the AI that answers comes from Settings now.
void PluginProcessor::selectModelId(std::string id) {
    selectedModelId_ = std::move(id);
}

// The full screen's model picker: make that model the first choice.
void PluginProcessor::chooseModelFromClassicPicker(const std::string& id) {
    selectedModelId_ = id;
    if (id.rfind("ollama:", 0) == 0) { prefs_->setOllamaModel(id.substr(7)); prefs_->setAiFirst("ollama"); }
    else if (id == "apple")          { prefs_->setAiFirst("apple"); }
    else if (!id.empty())            { prefs_->setClaudeModel(id); prefs_->setAiFirst("claude"); }
    rebuildLlmClient();
}

void PluginProcessor::setCurrentPersona(ai::PersonaId p, std::string custom) {
    currentPersonaId_ = p;
    if (! custom.empty()) personas_.setCustomPrompt(p, std::move(custom));
    if (engine_) engine_->setPersona(p, "");
}

void PluginProcessor::generateSong(
        ai::PersonaId p,
        std::function<void(std::string, std::string)> onDone) {
    if (!llm_) {
        if (onDone) onDone({}, "LLM client not initialised");
        return;
    }
    // Snapshot what the background thread needs. NOTE we capture llm_ by
    // shared_ptr so a model swap mid-flight doesn't invalidate the pointer.
    auto llm    = llm_;
    auto prompt = personas_.promptFor(p);
    auto weak   = std::weak_ptr<std::atomic<bool>>(alive_);

    juce::Thread::launch([llm, prompt, onDone = std::move(onDone), weak]() {
        ai::LlmRequest req;
        req.messages = {
            {ai::Message::Role::System, prompt},
            {ai::Message::Role::User,   "Write the song now."},
        };
        // Songs are ~80-150 syllables of structured verse; the 80-token
        // conversational default truncates them mid-chorus. Bump generously.
        req.maxTokens = 800;
        // LLM round-trips for ~800 tokens routinely take 5-15s; the
        // conversational 10s default sometimes truncates mid-song.
        req.timeout = std::chrono::milliseconds(30000);
        const auto reply = llm->generate(req);
        juce::MessageManager::callAsync([reply, onDone, weak]() {
            auto alive = weak.lock();
            if (!alive || !alive->load(std::memory_order_acquire)) return;
            if (onDone) onDone(reply.text, reply.error);
        });
    });
}

bool PluginProcessor::piperReady() const noexcept {
    return piperTtsSource_ && piperTtsSource_->isReady();
}

std::string PluginProcessor::piperStatusDetail() const {
    if (!piperTtsSource_) return "piper source not initialized";
    return piperTtsSource_->statusDetail();
}

juce::String PluginProcessor::activeTtsSourceName() const {
    return juce::String(sceneEngine_.activeTtsConfig().source);
}

juce::String PluginProcessor::lastResolvedSource() const noexcept {
    switch (lastResolvedSource_.load(std::memory_order_relaxed)) {
        case 1: return "prebaked";
        case 2: return "apple";
        case 3: return "piper";
        default: return "";
    }
}

std::vector<std::string> PluginProcessor::activeSceneWords() const {
    const auto cfg = sceneEngine_.activeTtsConfig();
    // If the user installed custom text via the Say textbox, that text wins
    // — otherwise the readout would still show the scene's default words
    // while the audio plays the typed clip.
    const std::string& sourceText = !currentSayText_.empty()
        ? currentSayText_
        : cfg.text;
    std::vector<std::string> tokens;
    // In Syllable mode, the player is stepping through TTSClip::syllables —
    // text "gui-tar" produced two segments ("gui", "tar"). The display needs
    // to match that segmentation, so split on hyphen as well as whitespace.
    // Otherwise the player advances past "gui" / "tar" / "gent" / "ly" while
    // the display ticks one token per WORD ("gui-tar", "gent-ly") and the
    // two indices diverge by one per hyphenated word.
    const bool syllableMode =
        (graph_.wordSyncMode() == audio::WordSyncMode::Syllable);
    if (syllableMode) {
        std::string cur;
        for (char c : sourceText) {
            if (c == ' ' || c == '\t' || c == '-' || c == '\n') {
                if (!cur.empty()) { tokens.push_back(cur); cur.clear(); }
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) tokens.push_back(cur);
    } else {
        std::istringstream iss(sourceText);
        std::string w;
        while (iss >> w) tokens.push_back(w);
    }
    return tokens;
}

namespace {
std::vector<std::string> splitWhitespace(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream iss(text);
    for (std::string w; iss >> w;) out.push_back(w);
    return out;
}
} // namespace

bool PluginProcessor::talkUsesApple_() const {
    // Piper phoneme slicing only when chosen AND available (never on iPhone).
    const bool piperChosen = prefs_ && prefs_->talkUsePiper()
                             && piperTtsSource_ && piperTtsSource_->isReady() && phonemeExtractor_;
    return !piperChosen;
}

bool PluginProcessor::sceneIsPhoneme_() const {
    return sceneEngine_.getActiveScene().speech.player
           == scenes::Scene::Speech::Player::PhonemeStepped;
}

bool PluginProcessor::talkScene_() const {
    return sceneIsPhoneme_() || sceneEngine_.activeTtsConfig().trigger == "note";
}

void PluginProcessor::enqueueSayText(const std::string& text,
                                      const std::string& voiceId) {
    if (text.empty()) return;
    // Piper phoneme slicing (Settings > Talk) builds its clip synchronously
    // in tryInstallSayText; no Apple synthesis needed.
    if (sceneIsPhoneme_() && !talkUsesApple_()) return;
    if (!appleTtsSource_ || !applePrewarmer_) return;
    if (!voiceId.empty()) appleTtsSource_->setVoice(voiceId);
    // One word at a time only where installTalkSay_ will pick it up.
    if (talkScene_() && text.find('-') == std::string::npos
        && prefs_ && prefs_->talkOneWordAtATime() && perWordSynth_) {
        perWordSynth_->setVoice(appleTtsSource_->voice());
        perWordSynth_->start(splitWhitespace(text));
        return;
    }
    applePrewarmer_->enqueue(text);
}

int PluginProcessor::tryInstallSayText(const std::string& text) {
    if (text.empty()) return -1;

    // Older Talk path (Settings > Talk > Piper): phoneme-aligned clip built
    // synchronously via Piper + espeak. Blocks the message thread for
    // ~300-800 ms (Piper subprocess), acceptable for a user-triggered Say.
    if (sceneIsPhoneme_() && !talkUsesApple_()) {
        audio::PhonemeAlignedClipBuilder builder(
            piperTtsSource_.get(), phonemeExtractor_.get());
        auto phonClip = builder.build(text);
        if (!phonClip || phonClip->samples.empty()) return -1;
        currentTtsClipKey_.clear();
        currentSayText_ = text;
        graph_.setActiveSpeechPlayer(
            audio::AudioGraph::ActiveSpeechPlayer::PhonemeStepped);
        graph_.phonemeSteppedPlayer().setClip(phonClip);
        // Say is one-shot, like the existing v1 Say flow.
        graph_.phonemeSteppedPlayer().setLoop(false);
        lastPhonemeClip_ = phonClip;
        graph_.setModulatorSource(
            audio::AudioGraph::ModulatorSource::NoteStepped);
        graph_.ttsClipPlayer().setClip(nullptr);
        graph_.noteSteppedPlayer().setClip(phonClip);   // safety; inactive
        lastTalkSlicing_ = "Piper phonemes";
        return 1;
    }

    // Talk (the Talk scene, or any note-triggered scene): one slice per
    // pluck, sliced by the Apple engine's own word timing. Hand-hyphenated
    // text ("gent-ly") keeps the older path below, which splits at the hyphens.
    const bool talkScene = talkScene_();
    if (talkScene && text.find('-') == std::string::npos)
        return installTalkSay_(text);

    if (!applePrewarmer_) return -1;
    if (!applePrewarmer_->isCached(text)) return 0;
    auto clip = applePrewarmer_->takeIfReady(text);
    if (!clip) return -1;
    // Bypass currentTtsClipKey_ tracking — this is an ad-hoc overlay, not a
    // scene-driven clip. The next scene change will replace it normally.
    currentTtsClipKey_.clear();
    // Remember the typed text so the WordReadout shows it instead of the
    // scene's default tts.text. Scene-change clears this.
    currentSayText_ = text;

    // If the active scene is note-triggered (per-pluck word advance), run
    // the same segmentation pipeline scene-activation uses so the typed
    // text plays word-by-word. Otherwise fall back to whole-clip playback.
    if (talkScene && !clip->samples.empty()) {
        auto seg = std::make_shared<audio::TTSClip>(*clip);
        std::vector<std::string> plainWords;
        std::vector<std::string> hyphenatedWords;
        {
            std::istringstream iss(text);
            std::string token;
            while (iss >> token) {
                hyphenatedWords.push_back(token);
                std::string plain;
                for (char c : token) if (c != '-') plain += c;
                plainWords.push_back(plain);
            }
        }
        // Prefer the speech engine's own word timing; fall back to finding
        // the words in the audio (WordAligner) when it gave none.
        bool engineCuts = false;
        if (!plainWords.empty()) {
            seg->words = audio::EngineAligner::alignWords(seg->samples, seg->sampleRate,
                                                          seg->engineMarks, plainWords);
            engineCuts = !seg->words.empty();
            if (!engineCuts)
                seg->words = audio::WordAligner::align(seg->samples, plainWords,
                                                       seg->sampleRate);
        }
        guitar_dsp::log::info(juce::String("Slicing: ") + (engineCuts ? "engine timing" : "audio gaps")
                              + " (" + juce::String((int) seg->engineMarks.size()) + " engine marks)");
        const bool anyHyphen = text.find('-') != std::string::npos;
        if (anyHyphen && !plainWords.empty() && seg->syllables.empty())
            seg->syllables = engineCuts
                ? audio::EngineAligner::splitSyllables(seg->samples, seg->sampleRate,
                                                       seg->words, hyphenatedWords)
                : audio::WordAligner::alignSyllables(
                      seg->samples, plainWords, hyphenatedWords, seg->sampleRate);
        graph_.setActiveSpeechPlayer(audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
        graph_.noteSteppedPlayer().setClip(seg);
        lastV1Clip_ = seg;
        lastPhonemeClip_.reset();
        lastTalkSlicing_ = engineCuts ? "engine word marks, hyphens" : "audio gaps, hyphens";
        // Say/LLM text is one-shot — disable loop so plucks past the last
        // word are ignored. Scene-activation paths set their own clips and
        // re-enable loop via the existing default (or scene-config later).
        graph_.noteSteppedPlayer().setLoop(false);
        graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::NoteStepped);
        graph_.ttsClipPlayer().setClip(nullptr);
    } else {
        graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::Linear);
        graph_.ttsClipPlayer().setClip(clip);
    }
    return 1;
}

int PluginProcessor::installTalkSay_(const std::string& text) {
    const auto words = splitWhitespace(text);
    if (words.empty()) return -1;
    const bool oneWord = prefs_ && prefs_->talkOneWordAtATime();

    // "One word at a time": slices are the words exactly.
    if (oneWord && perWordSynth_) {
        audio::TTSClipPtr joined;
        const int r = perWordSynth_->poll(words, joined);
        if (r == 0) return 0;
        if (r < 0) { guitar_dsp::log::warn("Talk: one-word-at-a-time synthesis failed"); return -1; }
        lastTalkSlicing_ = "one word at a time";
        installTalkClip_(joined, text);
        return 1;
    }

    if (!applePrewarmer_) return -1;
    if (!applePrewarmer_->isCached(text)) return 0;
    auto clip = applePrewarmer_->takeIfReady(text);
    if (!clip || clip->samples.empty()) return -1;

    // The engine's word marks: each slice's cut AND label come from one mark.
    auto slices = audio::EngineAligner::slicesFromMarks(clip->samples, clip->sampleRate,
                                                        clip->engineMarks);
    std::string why;
    if (audio::EngineAligner::marksMatchWords(slices, words, &why)) {
        auto seg = std::make_shared<audio::TTSClip>(*clip);
        seg->words = std::move(slices);
        seg->syllables.clear();
        lastTalkSlicing_ = "engine word marks";
        installTalkClip_(seg, text);
        return 1;
    }

    // Marks missing or don't match the typed words: never shift labels.
    // Speak the words one at a time instead (exact slices).
    if (clip->engineMarks.empty()) why = "the engine gave no word timing";
    if (perWordSynth_) {
        perWordSynth_->setVoice(appleTtsSource_ ? appleTtsSource_->voice() : std::string());
        perWordSynth_->start(words);
        audio::TTSClipPtr joined;
        const int r = perWordSynth_->poll(words, joined);
        if (r == 0) return 0;   // caller polls again; the phrase clip stays cached
        if (r > 0) {
            lastTalkSlicing_ = "one word at a time (" + why + ")";
            installTalkClip_(joined, text);
            return 1;
        }
    }

    // Last resort: find the words in the audio (WordAligner), labelled by
    // the typed words it was given.
    auto seg = std::make_shared<audio::TTSClip>(*clip);
    seg->words = audio::WordAligner::align(seg->samples, words, seg->sampleRate);
    seg->syllables.clear();
    if (seg->words.size() != words.size()) return -1;
    lastTalkSlicing_ = "audio gaps (" + why + ")";
    installTalkClip_(seg, text);
    return 1;
}

void PluginProcessor::installTalkClip_(audio::TTSClipPtr clip, const std::string& text) {
    auto seg = std::make_shared<audio::TTSClip>(*clip);
    if (prefs_ && prefs_->talkSyllables()) splitTalkSyllables_(*seg);
    guitar_dsp::log::info(juce::String("Talk slicing: ") + lastTalkSlicing_ + ", "
                          + juce::String((int) seg->words.size()) + " slices");
    // Bypass currentTtsClipKey_ tracking — this is an ad-hoc overlay, not a
    // scene-driven clip. The next scene change will replace it normally.
    currentTtsClipKey_.clear();
    // The WordReadout shows the typed text instead of the scene's default.
    currentSayText_ = text;
    // One list (seg->words) for both the player and the display.
    graph_.setActiveSpeechPlayer(audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
    graph_.noteSteppedPlayer().setClip(seg);
    // Say/AI text is one-shot: plucks past the last slice are ignored.
    graph_.noteSteppedPlayer().setLoop(false);
    graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::NoteStepped);
    graph_.ttsClipPlayer().setClip(nullptr);
    lastV1Clip_ = seg;
    lastPhonemeClip_.reset();
}

void PluginProcessor::splitTalkSyllables_(audio::TTSClip& clip) {
    if (!phonemeExtractor_ || !phonemeExtractor_->isReady() || clip.words.empty()) return;
    // espeak per word, in parallel (~30-80 ms each).
    std::vector<std::future<std::vector<audio::Phoneme>>> jobs;
    for (const auto& w : clip.words) {
        const auto word = audio::EngineAligner::normalise(w.word);
        auto* ex = phonemeExtractor_.get();
        jobs.push_back(std::async(std::launch::async, [ex, word] {
            return word.empty() ? std::vector<audio::Phoneme>{} : ex->extract(word, 48000.0);
        }));
    }
    std::vector<audio::WordSegment> out;
    for (std::size_t i = 0; i < clip.words.size(); ++i) {
        const auto& w = clip.words[i];
        const auto syls = audio::Syllabifier::group(jobs[i].get());
        const int n = static_cast<int>(syls.size());
        std::vector<double> weights;
        for (const auto& s : syls) weights.push_back(static_cast<double>(std::max<std::size_t>(1, s.phonemeIndices.size())));
        const auto labels = n > 1 ? audio::EngineAligner::splitLabel(w.word, n, weights) : std::vector<std::string>{};
        if (static_cast<int>(labels.size()) != n || n <= 1) { out.push_back(w); continue; }   // stays whole
        for (auto& piece : audio::EngineAligner::splitWord(clip.samples, clip.sampleRate, w, labels, weights))
            out.push_back(std::move(piece));
    }
    clip.words = std::move(out);
    lastTalkSlicing_ += ", syllables";
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto inputs  = layouts.getMainInputChannelSet();
    const auto outputs = layouts.getMainOutputChannelSet();
    if (inputs.isDisabled() || outputs.isDisabled()) return false;

    const bool inputOk = (inputs  == juce::AudioChannelSet::mono()
                       || inputs  == juce::AudioChannelSet::stereo());
    const bool outputOk = (outputs == juce::AudioChannelSet::mono()
                        || outputs == juce::AudioChannelSet::stereo());
    if (! inputOk || ! outputOk) return false;

    // Optional sidechain mic input bus: disabled, mono, or stereo (we'll downmix).
    if (layouts.inputBuses.size() >= 2) {
        const auto sc = layouts.inputBuses[1];
        if (! sc.isDisabled()
            && sc != juce::AudioChannelSet::mono()
            && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

bool PluginProcessor::micBusIsActive() const noexcept {
    if (getBusCount(/*isInput=*/true) < 2) return false;
    return getChannelCountOfBus(/*isInput=*/true, /*busIndex=*/1) > 0;
}

void PluginProcessor::onLlmResponse(const std::string& text) {
    if (text.empty()) return;
    // Synthesize via Apple TTS in the background.
    enqueueSayText(text);
    // Hand off to SayPanel's timer to populate the input field and
    // auto-trigger the Say flow — that installs the clip via
    // tryInstallSayText, which (because Scene 4 has trigger=note) routes
    // through WordAligner + noteSteppedPlayer so the user can pluck
    // through the reply word-by-word.
    std::lock_guard lk(pendingAutoSayMutex_);
    pendingAutoSay_ = text;
}

std::string PluginProcessor::takePendingAutoSay() {
    std::lock_guard lk(pendingAutoSayMutex_);
    auto r = std::move(pendingAutoSay_);
    pendingAutoSay_.clear();
    return r;
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    // Clears the output on every way out of this function while muted.
    struct OutputMuteGuard {
        juce::AudioBuffer<float>& b; const bool muted;
        ~OutputMuteGuard() { if (muted) b.clear(); }
    } outputMuteGuard { buffer, isOutputSilenced() };

    // Plugin host MIDI -> pending scene (applied on the message thread by
    // HostMidiPoller). Lock-free; safe on the audio thread.
    if (wrapperType != wrapperType_Standalone) {
        const int s = midi::sceneFromMidiBuffer(midiMessages, midiMapping_);
        if (s >= 0) pendingHostScene_.store(s, std::memory_order_release);
    }

    if (wrapperType != wrapperType_Standalone) {
        if (midi::pitchSingingToggleFromMidiBuffer(midiMessages, midiMapping_))
            pendingPitchSingingToggle_.store(true, std::memory_order_release);
    }

    juce::ScopedNoDenormals noDenormals;

    const auto sceneParams = sceneEngine_.currentMixerParams();
    graph_.mixer().setMasterGainDb(sceneParams.masterGainDb);
    float dryWet = mixParam_ != nullptr ? mixParam_->get() : sceneParams.dryWet;
    // Talk: once a one-shot phrase has run out of words, let the guitar
    // through at full level instead of near-silence (the Mixer smooths the
    // change). Start over or a new Say it brings the voice back.
    if (graph_.wetSource() == audio::AudioGraph::WetSource::Vocoder
        && graph_.activeSpeechPlayer() == audio::AudioGraph::ActiveSpeechPlayer::NoteStepped
        && graph_.noteSteppedPlayer().phraseFinished())
        dryWet = 0.0f;
    graph_.mixer().setDryWet(dryWet);

    // Check if the active scene id changed. If so, hop to the message
    // thread to (a) re-check (scene may have moved again), (b) read the
    // scene's TTS key, and (c) load + setClip the corresponding clip.
    // This keeps the audio thread allocation-free; the actual file load
    // happens on the message thread.
    const int activeSceneId = sceneEngine_.getActiveSceneId();
    if (activeSceneId != lastSeenSceneId_) {
        lastSeenSceneId_ = activeSceneId;
        // Any pending Say overlay is per-scene — clear it so the new scene's
        // default text wins.
        currentSayText_.clear();
        juce::MessageManager::callAsync([this, activeSceneId] {
            if (sceneEngine_.getActiveSceneId() != activeSceneId) return;

            // Each scene (pack) carries its own voice/synth mix.
            if (mixParam_ != nullptr)
                setMixWet(sceneEngine_.getActiveScene().mixer.dryWet);

            // Gspeak auto-load: if the scene declares a .gspeak bundle with
            // gspeakAutoLoad=true and we can read it, install the clip and
            // skip the normal TTS source dispatch.
            if (tryAutoLoadGspeak_(sceneEngine_.getActiveScene())) return;

            // Carousel branch selection + config push (message thread).
            const auto carouselCfg = sceneEngine_.activeCarouselConfig();
            graph_.carousel().setConfig(carouselCfg);
            const auto& scene = sceneEngine_.getActiveScene();

            // Wet-source precedence: Synth > SungDirect > Rave > Carousel > Vocoder.
            using WS = audio::AudioGraph::WetSource;
            WS desired = WS::Vocoder;
            if (scene.keyed)                   desired = WS::Keyed;
            else if (scene.synth.enabled)      desired = WS::Synth;
            else if (scene.directShift.enabled) desired = WS::SungDirect;
            else if (scene.raveConfig.enabled) desired = WS::Rave;
            else if (carouselCfg.enabled)      desired = WS::Carousel;

            log::info(juce::String("wetSource -> ")
                      + (desired == WS::Keyed      ? "Keyed"
                       : desired == WS::Synth      ? "Synth"
                       : desired == WS::SungDirect ? "SungDirect"
                       : desired == WS::Rave       ? "Rave"
                       : desired == WS::Carousel   ? "Carousel"
                                                   : "Vocoder")
                      + " (scene-change callAsync)");
            graph_.setWetSource(desired);

            if (scene.raveConfig.enabled) {
                graph_.setRaveGateDb(scene.raveConfig.gateDb);
                graph_.setRavePresence(scene.raveConfig.presence);
                graph_.setRaveDriveDb(scene.raveConfig.driveDb);
                graph_.setRaveDryWet(scene.raveConfig.dryWet);
            }

            if (scene.synth.enabled && !synthChosen_) {
                for (const auto& p : audio::GuitarSynth::presets())
                    if (scene.synth.preset == p.name) { setSynthSettings(p.settings); break; }
            }

            if (carouselCfg.enabled || scene.synth.enabled || scene.keyed) {
                // Instrument scene: no TTS clip plays under it. Clear both TTS
                // players + revert the modulator so a prior note-triggered scene
                // can't keep speaking.
                currentTtsClipKey_.clear();
                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::Linear);
                graph_.ttsClipPlayer().setClip(nullptr);
                graph_.noteSteppedPlayer().setClip(nullptr);
                graph_.phonemeSteppedPlayer().setClip(nullptr);
                lastPhonemeClip_.reset();
                return;
            }

            const auto cfg = sceneEngine_.activeTtsConfig();

            // Per-scene "speak-clearly" blend. Applied on every scene change
            // (even if the TTS clip key is unchanged) so toggling scenes always
            // refreshes the clarity setting.
            graph_.setClarity(cfg.clarity);

            // Per-scene word-sync mode override. Applied on every scene change
            // so a scene's declared wordSync always wins over the UI selection.
            // "global" (or unrecognized): leave whatever the UI selected in place.
            if (cfg.wordSync == "latch")
                graph_.setWordSyncMode(audio::WordSyncMode::Latch);
            else if (cfg.wordSync == "advance")
                graph_.setWordSyncMode(audio::WordSyncMode::Advance);
            else if (cfg.wordSync == "syllable")
                graph_.setWordSyncMode(audio::WordSyncMode::Syllable);

            // -------------------------------------------------------------
            // Mic source (Phase B — Mic Talkbox, Scene 3)
            // -------------------------------------------------------------
            // No clip to load — the mic stream becomes the modulator. Clear
            // the linear / note-stepped / clipBank players so a prior scene's
            // state doesn't bleed into this scene's audio.
            if (cfg.source == "mic") {
                static const std::string kMicKey = "mic:";
                if (currentTtsClipKey_ == kMicKey) return;
                currentTtsClipKey_ = kMicKey;

                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::Mic);
                graph_.ttsClipPlayer().setClip(nullptr);
                graph_.noteSteppedPlayer().setClip(nullptr);
                graph_.phonemeSteppedPlayer().setClip(nullptr);
                lastPhonemeClip_.reset();
                graph_.clipBankPlayer().setBank({});
                lastResolvedSource_.store(0, std::memory_order_relaxed);  // "none"
                return;
            }

            // -------------------------------------------------------------
            // Clip-bank source (Phase A — Vocal Guitar, Scene 2)
            // -------------------------------------------------------------
            // Distinct from "prebaked": the unit of playback is the BANK,
            // not a single clip. Each onset advances to the next clip.
            // Skip the synthesizeWithFallback chain and the
            // currentTtsClipKey_ short-circuit entirely.
            if (cfg.source == "clipBank") {
                // Build a stable key from the bank contents so a re-entry
                // to the same scene with an unchanged bank short-circuits.
                std::string bankKey = "clipBank:";
                for (const auto& k : cfg.bank) { bankKey += k; bankKey += '|'; }
                if (bankKey == currentTtsClipKey_) return;
                currentTtsClipKey_ = bankKey;

                std::vector<audio::TTSClipPtr> clips;
                clips.reserve(cfg.bank.size());
                if (vocalGuitarSource_) {
                    for (const auto& clipKey : cfg.bank) {
                        auto clip = vocalGuitarSource_->synthesize(clipKey);
                        if (clip && !clip->samples.empty())
                            clips.push_back(std::move(clip));
                    }
                }

                graph_.clipBankPlayer().setBank(std::move(clips));
                graph_.clipBankPlayer().rewind();  // start at clip 0 on entry
                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::ClipBank);
                graph_.ttsClipPlayer().setClip(nullptr);
                graph_.noteSteppedPlayer().setClip(nullptr);
                graph_.phonemeSteppedPlayer().setClip(nullptr);
                lastPhonemeClip_.reset();
                lastResolvedSource_.store(1, std::memory_order_relaxed);  // "prebaked-ish"
                return;
            }

            // Build a per-source key (matches what synthesize() expects).
            std::string key;
            if (cfg.source == "prebaked") key = cfg.clip;
            else                          key = cfg.text;  // live sources (apple, piper)

            if (key == currentTtsClipKey_) return;
            currentTtsClipKey_ = key;

            if (key.empty()) {
                // No-TTS vocoder scene (e.g. clean), OR a phoneme-stepped scene
                // whose text hasn't been set yet (e.g. Conversation scene before
                // the first LLM reply). In both cases silence the clip players +
                // revert the modulator.
                // Pre-emptively set the active player based on the scene's
                // speech.player declaration so UI affordances (Ph pill,
                // WaveformView, syllable readout) reflect intent immediately —
                // even before a clip has been built.
                const auto speechCfgEmpty = sceneEngine_.getActiveScene().speech;
                const bool usePhonemeEmpty =
                    (speechCfgEmpty.player == scenes::Scene::Speech::Player::PhonemeStepped);
                if (usePhonemeEmpty) {
                    graph_.setActiveSpeechPlayer(
                        audio::AudioGraph::ActiveSpeechPlayer::PhonemeStepped);
                    graph_.phonemeSteppedPlayer().setMaxSustainMs(speechCfgEmpty.maxSustainMs);
                } else {
                    graph_.setActiveSpeechPlayer(
                        audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                }
                graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::Linear);
                graph_.ttsClipPlayer().setClip(nullptr);
                graph_.noteSteppedPlayer().setClip(nullptr);
                graph_.phonemeSteppedPlayer().setClip(nullptr);
                lastPhonemeClip_.reset();
                return;
            }

            // Build a registry of sources for the chain helper.
            audio::TTSSourceRegistry registry;
            if (prebakedTtsSource_) registry["prebaked"] = prebakedTtsSource_.get();
            if (appleTtsSource_)    registry["apple"]    = appleTtsSource_.get();
            if (piperTtsSource_)    registry["piper"]    = piperTtsSource_.get();

            // keyFor: prebaked uses cfg.clip; live sources use cfg.text.
            auto keyFor = [&cfg](const std::string& sourceName) -> std::string {
                if (sourceName == "prebaked") return cfg.clip;
                return cfg.text;  // apple, piper, anything else
            };

            // Set voice on apple before synthesis (no-op if other sources are picked).
            if (!cfg.voice.empty() && appleTtsSource_) {
                appleTtsSource_->setVoice(cfg.voice);
            }

            // Prefer the prewarmer cache for live sources when the primary is apple
            // or piper — falls through to synthesizeWithFallback on cache miss.
            audio::TTSClipPtr clip;
            if (cfg.source == "apple" && applePrewarmer_ && applePrewarmer_->isCached(cfg.text)) {
                clip = applePrewarmer_->takeIfReady(cfg.text);
            } else if (cfg.source == "piper" && piperPrewarmer_ && piperPrewarmer_->isCached(cfg.text)) {
                clip = piperPrewarmer_->takeIfReady(cfg.text);
            } else {
                clip = audio::synthesizeWithFallback(cfg, registry, keyFor);
            }

            // If the prewarmer cache held a *failure* (nullptr) — e.g. a live
            // engine like Piper isn't installed — the branches above yield no
            // clip and would leave the scene silent. Walk to the scene's
            // declared fallback source directly so it still speaks. We do NOT
            // re-invoke the live primary here (the prewarmer already tried it),
            // and we never synthesize apple on the message thread (that would
            // deadlock AVSpeechSynthesizer). The fallback is normally a
            // prebaked file load, which is message-thread-safe.
            if (!clip && !cfg.fallback.empty() && cfg.fallback != "apple") {
                if (auto it = registry.find(cfg.fallback);
                        it != registry.end() && it->second) {
                    clip = it->second->synthesize(keyFor(cfg.fallback));
                }
            }

            // Record the source that actually produced the clip (for the status
            // readout). If piper was requested but isn't ready, the fallback
            // source produced it; otherwise it's cfg.source. nullptr -> none.
            int resolved = 0;
            if (clip) {
                const std::string& s = (cfg.source == "piper" && !piperReady())
                    ? cfg.fallback : cfg.source;
                if      (s == "prebaked") resolved = 1;
                else if (s == "apple")    resolved = 2;
                else if (s == "piper")    resolved = 3;
            }
            lastResolvedSource_.store(resolved, std::memory_order_relaxed);

            // Read the active scene's speech config to pick v1 vs v2 player.
            const auto speechCfg = sceneEngine_.getActiveScene().speech;
            const bool usePhoneme =
                (speechCfg.player == scenes::Scene::Speech::Player::PhonemeStepped);

            // Pre-emptively switch the active player so UI affordances (Ph pill,
            // WaveformView, syllable readout) reflect the scene's intent even
            // before a clip is built. The clip-building branches below may
            // rebuild this or fall back; in the empty-text case (e.g. the
            // Conversation scene where the LLM hasn't replied yet), this is the
            // only place it gets set (the key.empty() branch above handles the
            // truly-empty-text path, so we arrive here only when cfg.text is
            // non-empty; still, set it unconditionally for robustness).
            if (usePhoneme) {
                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::PhonemeStepped);
                graph_.phonemeSteppedPlayer().setMaxSustainMs(speechCfg.maxSustainMs);
            } else {
                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
            }

            // Route the clip per the scene's tts.trigger and speech.player.
            // "note" + NoteStepped (v1) → word-per-pluck (unchanged v1 path).
            // PhonemeStepped (v2) → phoneme-aligned syllable-per-onset path.
            // Anything else (default "auto") → linear whole-clip playback.
            if (usePhoneme && piperTtsSource_ && phonemeExtractor_
                    && !cfg.text.empty()) {
                // Build a phoneme-aligned clip via PhonemeAlignedClipBuilder.
                // This re-synthesizes via Piper + espeak-ng even if a plain clip
                // was already fetched above, because the prewarmer cache holds
                // plain clips (no phoneme timing data). Ideally the prewarmer
                // would use PhonemeAlignedClipBuilder directly — that's a future
                // optimisation; for now re-synthesize is acceptable (same Piper
                // subprocess, ~300-800 ms, happens on the message thread).
                audio::PhonemeAlignedClipBuilder builder(
                    piperTtsSource_.get(), phonemeExtractor_.get());
                auto phonClip = builder.build(cfg.text);
                if (phonClip && !phonClip->samples.empty()) {
                    // setActiveSpeechPlayer + setMaxSustainMs already called
                    // in the pre-emptive block above; just install the clip.
                    graph_.phonemeSteppedPlayer().setClip(phonClip);
                    lastPhonemeClip_ = phonClip;
                    graph_.phonemeSteppedPlayer().setLoop(true);
                    // Also push to v1 player so it has a clip in case the selector
                    // ever reverts mid-scene (safe — inactive player ignores it).
                    graph_.noteSteppedPlayer().setClip(phonClip);
                    graph_.setModulatorSource(
                        audio::AudioGraph::ModulatorSource::NoteStepped);
                    graph_.ttsClipPlayer().setClip(nullptr);
                } else {
                    // PhonemeAlignedClipBuilder failed (e.g. Piper not installed).
                    // Fall back to linear playback of whatever clip we have.
                    graph_.setActiveSpeechPlayer(
                        audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                    graph_.setModulatorSource(
                        audio::AudioGraph::ModulatorSource::Linear);
                    graph_.ttsClipPlayer().setClip(clip);
                    graph_.noteSteppedPlayer().setClip(nullptr);
                }
            } else if (cfg.trigger == "note" && clip && !clip->samples.empty()) {
                // v1 word-per-pluck path (unchanged).
                // WordAligner needs a mutable copy (TTSClipPtr is shared<const>).
                auto seg = std::make_shared<audio::TTSClip>(*clip);
                // Build per-word hyphenated + plain lists. clip->words labels
                // must never contain hyphens; clip->syllables is populated only
                // when the source text actually contains hyphens (deterministic
                // — no automatic syllabification of unhyphenated text).
                const std::string& sourceText =
                    cfg.text.empty() ? clip->name : cfg.text;
                std::vector<std::string> plainWords;
                std::vector<std::string> hyphenatedWords;
                {
                    std::istringstream iss(sourceText);
                    std::string token;
                    while (iss >> token) {
                        hyphenatedWords.push_back(token);
                        std::string plain;
                        for (char c : token) if (c != '-') plain += c;
                        plainWords.push_back(plain);
                    }
                }
                bool engineCuts = false;
                if (!plainWords.empty()) {
                    seg->words = audio::EngineAligner::alignWords(seg->samples, seg->sampleRate,
                                                                  seg->engineMarks, plainWords);
                    engineCuts = !seg->words.empty();
                    if (!engineCuts)
                        seg->words = audio::WordAligner::align(seg->samples, plainWords,
                                                               seg->sampleRate);
                }
                const bool anyHyphen = sourceText.find('-') != std::string::npos;
                // PrebakedTTSSource may have already populated `syllables`
                // from a hand-authored `syllableTimingsMs` in the clip's
                // meta.json. Those override the energy-gap heuristic.
                if (anyHyphen && !plainWords.empty() && seg->syllables.empty())
                    seg->syllables = engineCuts
                        ? audio::EngineAligner::splitSyllables(seg->samples, seg->sampleRate,
                                                               seg->words, hyphenatedWords)
                        : audio::WordAligner::alignSyllables(
                              seg->samples, plainWords, hyphenatedWords, seg->sampleRate);
                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                graph_.noteSteppedPlayer().setClip(seg);
                lastV1Clip_ = seg;
                // Scene-activation installs default to loop=true so chant
                // scenes (e.g. Developers!) repeat. tryInstallSayText flips
                // this to false for one-shot Say / LLM replies.
                graph_.noteSteppedPlayer().setLoop(true);
                graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::NoteStepped);
                graph_.ttsClipPlayer().setClip(nullptr);
            } else {
                graph_.setActiveSpeechPlayer(
                    audio::AudioGraph::ActiveSpeechPlayer::NoteStepped);
                graph_.setModulatorSource(audio::AudioGraph::ModulatorSource::Linear);
                graph_.ttsClipPlayer().setClip(clip);  // nullptr is OK (silences)
            }
        });
    }

    const int totalOut = getTotalNumOutputChannels();
    const int totalIn = getTotalNumInputChannels();
    if (totalOut == 0) return;

    lastInputChannels_.store(totalIn, std::memory_order_relaxed);
    lastOutputChannels_.store(totalOut, std::memory_order_relaxed);

    // Never allocate on the audio thread. If the host sends a larger
    // block than declared in prepareToPlay, process only what fits in
    // the pre-sized scratch; tail samples are left as-is.
    const int numSamples = std::min(buffer.getNumSamples(),
                                    static_cast<int>(monoScratch_.size()));

    // ------------------------------------------------------------------
    // Decide mic + guitar routing once, then extract both before
    // graph_.process(). Three cases:
    //   1. AU plugin with sidechain ENABLED → bus 1 = mic, bus 0 = guitar
    //      (mono or stereo, downmixed if stereo).
    //   2. Standalone with 2 input channels on bus 0 (e.g., Scarlett with
    //      "Input 1+2" active) → bus 0 ch 0 = guitar, bus 0 ch 1 = mic.
    //   3. Single input channel (bus 0 mono) → mic == guitar (self-mod).
    // ------------------------------------------------------------------
    const bool hasSidechainMic = (getBusCount(/*isInput=*/true) >= 2
                                  && getChannelCountOfBus(true, 1) > 0);
    auto bus0 = getBusBuffer(buffer, /*isInput=*/true, /*busIdx=*/0);
    const int bus0Channels = bus0.getNumChannels();
    // Only standalone treats bus 0 ch 1 as the mic. In AU/AAX/VST3 hosts,
    // both bus 0 channels are guitar (e.g., a stereo guitar track in Logic).
    const bool standaloneStereo = (wrapperType == wrapperType_Standalone)
                                  && !hasSidechainMic
                                  && bus0Channels >= 2;

    // --- Mic extraction --------------------------------------------------
    {
        const float* micPtr = nullptr;
        int           micLen = 0;
        constexpr int kMaxBlock = 8192;
        float         micTmp[kMaxBlock];
        int           micSourceTag = 0;  // 0=none, 1=sidechain, 2=ch2, 3=self-mod

        if (hasSidechainMic) {
            auto micBus = getBusBuffer(buffer, /*isInput=*/true, /*busIdx=*/1);
            const int n = std::min(micBus.getNumSamples(), kMaxBlock);
            if (micBus.getNumChannels() == 1) {
                micPtr = micBus.getReadPointer(0);
                micLen = n;
            } else if (micBus.getNumChannels() >= 2) {
                const float* L = micBus.getReadPointer(0);
                const float* R = micBus.getReadPointer(1);
                for (int i = 0; i < n; ++i) micTmp[i] = 0.5f * (L[i] + R[i]);
                micPtr = micTmp;
                micLen = n;
            }
            micSourceTag = 1;
        } else if (standaloneStereo) {
            // Standalone stereo input: channel 1 is the mic.
            micPtr = bus0.getReadPointer(1);
            micLen = bus0.getNumSamples();
            micSourceTag = 2;
        } else if (bus0Channels >= 1) {
            // Single-channel input: self-modulation fallback.
            micPtr = bus0.getReadPointer(0);
            micLen = bus0.getNumSamples();
            micSourceTag = 3;
        }

        micRoutingSource_.store(micSourceTag, std::memory_order_relaxed);

        if (micPtr != nullptr && micLen > 0) {
            // Apply the user-tunable mic capture gain (default 4x = +12 dB)
            // so quiet mic interfaces still drive whisper and the meter
            // reliably. Clamp into [-1, 1] so we don't feed clipped samples
            // into the vocoder modulator path. Same boosted buffer is then
            // used for both the meter (via setMicBlock) and recording.
            const float gain = micCaptureGain_.load(std::memory_order_relaxed);
            float boostedBuf[kMaxBlock];
            const int boostN = std::min(micLen, kMaxBlock);
            for (int i = 0; i < boostN; ++i) {
                const float s = micPtr[i] * gain;
                boostedBuf[i] = std::clamp(s, -1.0f, 1.0f);
            }
            graph_.setMicBlock(boostedBuf, static_cast<std::size_t>(boostN));
            micScope_.push(boostedBuf, static_cast<std::size_t>(boostN));
            if (micCapture_.isCapturing())
                micCapture_.appendFromAudioBlock(boostedBuf, boostN);
        } else {
            graph_.setMicBlock(nullptr, 0);
        }
    }

    // --- Guitar carrier --------------------------------------------------
    // The guitar carrier always comes from bus 0. We downmix to mono only
    // when bus 0 is genuinely stereo guitar (AU plugin sidechain case);
    // when bus 0 channel 1 is the mic (standalone stereo case), we use
    // channel 0 only so the mic doesn't contaminate the carrier.
    float inPeak = 0.0f;
    if (bus0Channels == 0) {
        std::fill_n(monoScratch_.begin(), numSamples, 0.0f);
        std::fill_n(rawScratch_.begin(), numSamples, 0.0f);
    } else if (hasSidechainMic && bus0Channels >= 2) {
        // AU with stereo guitar bus: downmix L+R.
        const float* l = bus0.getReadPointer(0);
        const float* r = bus0.getReadPointer(1);
        for (int i = 0; i < numSamples; ++i) {
            const float m = 0.5f * (l[i] + r[i]);
            monoScratch_[static_cast<std::size_t>(i)] = m;
            const float a = std::abs(m);
            if (a > inPeak) inPeak = a;
        }
        recordInput_(monoScratch_.data(), numSamples);
        captureProcess_(monoScratch_.data(), numSamples);
        captureAndReplay_(monoScratch_.data(), numSamples);
        std::copy_n(monoScratch_.begin(), numSamples, rawScratch_.begin());
        graph_.process(monoScratch_.data(), monoScratch_.data(),
                       static_cast<std::size_t>(numSamples));
    } else {
        // Standalone stereo (ch 0 = guitar), or any single-channel bus 0.
        const float* in = bus0.getReadPointer(0);
        for (int i = 0; i < numSamples; ++i) {
            const float a = std::abs(in[i]);
            if (a > inPeak) inPeak = a;
            monoScratch_[static_cast<std::size_t>(i)] = in[i];
        }
        recordInput_(monoScratch_.data(), numSamples);
        captureProcess_(monoScratch_.data(), numSamples);
        captureAndReplay_(monoScratch_.data(), numSamples);
        std::copy_n(monoScratch_.begin(), numSamples, rawScratch_.begin());
        graph_.process(monoScratch_.data(), monoScratch_.data(),
                       static_cast<std::size_t>(numSamples));
    }

    // Capture: write the heard version of a take being recorded; mix in a take
    // playing back on top (AsRecorded / RawGuitar).
    captureAfterGraph_(monoScratch_.data(), numSamples);

    // Slice preview from the editor ("Hear lo"), straight to the output.
    {
        const int seq = previewSeq_.load(std::memory_order_acquire);
        if (seq != previewSeqSeen_) {
            previewSeqSeen_ = seq;
            previewCur_ = previewPtr_.load(std::memory_order_relaxed);
            previewCurLen_ = previewLen_.load(std::memory_order_relaxed);
            previewPos_ = 0;
        }
        if (previewCur_ != nullptr && previewPos_ < previewCurLen_) {
            for (int i = 0; i < numSamples && previewPos_ < previewCurLen_; ++i, ++previewPos_) {
                const int left = previewCurLen_ - previewPos_;
                const float fade = std::min({1.0f, static_cast<float>(previewPos_) / 96.0f, static_cast<float>(left) / 96.0f});
                monoScratch_[static_cast<std::size_t>(i)] += 0.8f * fade * previewCur_[previewPos_];
            }
        }
    }

    // Bypass: crossfade (about 20 ms) from the processed sound to the raw
    // guitar input. The graph keeps running underneath, so turning bypass off
    // picks up where it is. Volume below still applies.
    {
        const float target = isBypassed() ? 1.0f : 0.0f;
        if (target != bypassMix_ || target > 0.0f) {
            const float step = 1.0f / static_cast<float>(std::max(1.0, getSampleRate() * 0.02));
            for (int i = 0; i < numSamples; ++i) {
                bypassMix_ = target > bypassMix_ ? std::min(target, bypassMix_ + step)
                                                 : std::max(target, bypassMix_ - step);
                auto& o = monoScratch_[static_cast<std::size_t>(i)];
                o += bypassMix_ * (rawScratch_[static_cast<std::size_t>(i)] - o);
            }
        }
    }

    // Kit preview from the Sounds list: after the effects and bypass (so it is
    // heard as recorded, even while bypassed), before the output volume.
    {
        const int seq = kitPrevSeq_.load(std::memory_order_acquire);
        if (seq != kitPrevSeqSeen_) {
            kitPrevSeqSeen_ = seq;
            kitPrevCur_ = kitPrevPtr_.load(std::memory_order_relaxed);
            kitPrevCurLen_ = kitPrevLen_.load(std::memory_order_relaxed);
            kitPrevPos_ = 0; kitPrevAge_ = 0;
            kitPrevFade_ = 0.0f;
            kitPrevFadeStep_ = 1.0f / static_cast<float>(std::max(1.0, getSampleRate() * 0.005));
            kitPrevInEnv_ = inPeak;
        }
        const int stopSeq = kitPrevStopSeq_.load(std::memory_order_acquire);
        bool stop = stopSeq != kitPrevStopSeen_;
        kitPrevStopSeen_ = stopSeq;
        if (kitPrevCur_ != nullptr) {
            // The guitar is played: a pick attack well above the recent input level
            // (and above the onset sensitivity) stops the demo.
            const float thr = juce::Decibels::decibelsToGain(sensitivityDbParam());
            if (kitPrevAge_ > static_cast<int>(getSampleRate() * 0.1) && inPeak > thr && inPeak > 4.0f * kitPrevInEnv_ + 0.002f)
                stop = true;
            kitPrevInEnv_ = std::max(inPeak, 0.9f * kitPrevInEnv_ + 0.1f * inPeak);
            if (isOutputMuted()) { kitPrevCur_ = nullptr; stop = false; }
        }
        if (stop && kitPrevCur_ != nullptr && kitPrevFadeStep_ >= 0.0f)
            kitPrevFadeStep_ = -1.0f / static_cast<float>(std::max(1.0, getSampleRate() * 0.015));
        if (kitPrevCur_ != nullptr) {
            for (int i = 0; i < numSamples; ++i) {
                if (kitPrevPos_ >= kitPrevCurLen_) { kitPrevCur_ = nullptr; break; }
                kitPrevFade_ = std::clamp(kitPrevFade_ + kitPrevFadeStep_, 0.0f, 1.0f);
                if (kitPrevFadeStep_ < 0.0f && kitPrevFade_ <= 0.0f) { kitPrevCur_ = nullptr; break; }
                const int left = kitPrevCurLen_ - kitPrevPos_;
                const float tail = std::min(1.0f, static_cast<float>(left) / 96.0f);
                monoScratch_[static_cast<std::size_t>(i)] += 0.8f * kitPrevFade_ * tail * kitPrevCur_[kitPrevPos_++];
            }
            kitPrevAge_ += numSamples;
        }
        if (kitPrevCur_ == nullptr && kitPrevPlaying_.load(std::memory_order_relaxed)
            && kitPrevSeqSeen_ == kitPrevSeq_.load(std::memory_order_acquire))
            kitPrevPlaying_.store(false, std::memory_order_release);
    }

    // Output volume (simple screen / host "volume" parameter): ramp per block.
    {
        const float target = volumeParam_ != nullptr
            ? juce::Decibels::decibelsToGain(volumeParam_->get(), -60.0f) : 1.0f;
        const float start = lastVolumeGain_;
        if (target != 1.0f || start != 1.0f) {
            const float step = (target - start) / static_cast<float>(std::max(1, numSamples));
            for (int i = 0; i < numSamples; ++i)
                monoScratch_[static_cast<std::size_t>(i)] *= start + step * static_cast<float>(i + 1);
        }
        lastVolumeGain_ = target;
    }

    // Output peak from the post-DSP mono scratch.
    float outPeak = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        const float a = std::abs(monoScratch_[static_cast<std::size_t>(i)]);
        if (a > outPeak) outPeak = a;
    }

    inputPeak_.store(inPeak, std::memory_order_relaxed);
    outputPeak_.store(outPeak, std::memory_order_relaxed);
    {   // Running max for the UI's peak-hold readouts (lock-free, no allocation).
        auto raise = [](std::atomic<float>& a, float v) {
            float cur = a.load(std::memory_order_relaxed);
            while (v > cur && !a.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {}
        };
        raise(inputPeakMax_, inPeak);
        raise(outputPeakMax_, outPeak);
    }
    gateGain_.store(graph_.input().currentGateGain(), std::memory_order_relaxed);

    // Silence-watchdog publish (read by SilenceWatchdog::timerCallback at 4 Hz).
    // Two relaxed atomic ops — zero allocations, no file I/O on the audio path.
    audioBlockCounter_.fetch_add(1, std::memory_order_relaxed);
    constexpr float kInputPresentLin = 0.001f;     // -60 dBFS
    constexpr float kOutputSilentLin = 3.16e-5f;   // -90 dBFS
    if (inPeak > kInputPresentLin && outPeak < kOutputSilentLin)
        silenceBlockStreak_.fetch_add(1, std::memory_order_relaxed);
    else
        silenceBlockStreak_.store(0, std::memory_order_relaxed);

    // Write post-DSP mono samples into the visualization ring buffer.
    // Bitmask wraparound (kAudioRingSize is power-of-two).
    constexpr int mask = kAudioRingSize - 1;
    int idx = audioRingWriteIdx_.load(std::memory_order_relaxed);
    for (int i = 0; i < numSamples; ++i) {
        audioRing_[static_cast<std::size_t>(idx & mask)] = monoScratch_[static_cast<std::size_t>(i)];
        ++idx;
    }
    audioRingWriteIdx_.store(idx & mask, std::memory_order_release);

    // Voice-pack swap fade: triangular dip across 50 ms masks the bundle
    // handover transient. Runs on monoScratch_ before fan-out to channels.
    if (voicePackSwapFadeArmed_.exchange(false, std::memory_order_acquire)) {
        voicePackSwapFadeCounter_ =
            voicePackSwapFadeSamples_.load(std::memory_order_relaxed);
        voicePackSwapFadeTotal_ = voicePackSwapFadeCounter_;  // captured once
    }
    if (voicePackSwapFadeCounter_ > 0) {
        const int n = numSamples;
        // Use the total captured at arm-time so the gain denominator is stable
        // across block boundaries — produces a true triangle 1→0→1 over the
        // full 50 ms window rather than a per-block sawtooth.
        const int total = std::max(1, voicePackSwapFadeTotal_);
        auto* w = monoScratch_.data();
        for (int i = 0; i < n && voicePackSwapFadeCounter_ > 0; ++i) {
            // Symmetric: ramp DOWN for the first half, UP for the second.
            const float halfPos = (total - voicePackSwapFadeCounter_)
                                / static_cast<float>(total);
            const float gain = halfPos < 0.5f
                ? 1.0f - 2.0f * halfPos
                : 2.0f * (halfPos - 0.5f);
            w[i] *= gain;
            --voicePackSwapFadeCounter_;
        }
    }

    // Fan the mono graph output to all output channels.
    for (int ch = 0; ch < totalOut; ++ch) {
        float* out = buffer.getWritePointer(ch);
        std::memcpy(out, monoScratch_.data(), sizeof(float) * static_cast<std::size_t>(numSamples));
    }

}

void PluginProcessor::snapshotRecentSamples(float* dest, int count) const noexcept {
    constexpr int N = kAudioRingSize;
    const int safeCount = std::min(count, N);
    const int writeIdx = audioRingWriteIdx_.load(std::memory_order_acquire);
    const int startIdx = (writeIdx - safeCount + N) % N;
    for (int i = 0; i < safeCount; ++i) {
        dest[i] = audioRing_[static_cast<std::size_t>((startIdx + i) % N)];
    }
    for (int i = safeCount; i < count; ++i) dest[i] = 0.0f;
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() {
    return new PluginEditor(*this);
}

// getStateInformation / setStateInformation: called by the AU host (Logic) to
// save/restore the plugin's state inside a project, AND by JUCE's
// StandalonePluginHolder to persist the standalone's last UI state across
// launches via its juce::PropertiesFile. One code path covers both formats.
void PluginProcessor::getStateInformation(juce::MemoryBlock& dest) {
    app::PluginStateData d;
    d.sceneId      = sceneEngine_.getActiveSceneId();
    d.makeup       = graph_.vocoderMakeup();
    d.carrierNoise = graph_.vocoderCarrierNoise();
    d.sibilance    = graph_.vocoderSibilance();
    d.onsetSensitivityDb = graph_.onsetSensitivityDb();
    d.micCaptureGain  = micCaptureGain();
    d.pitchSinging = graph_.pitchSinging();
    d.singing = graph_.singing();
    d.wordSyncMode = static_cast<int>(graph_.wordSyncMode());
    // clarity intentionally not persisted — it's per-scene. See PluginState.h.

    d.selectedModelId = selectedModelId_;
    d.personaId       = currentPersonaId_;

    d.activeVoiceIndexByScene = stateData_.activeVoiceIndexByScene;
    d.sungVowelMask            = sungVowelMask();
    d.limiterEnabled           = limiterEnabled();
    d.limiterThresholdDb       = limiterThresholdDb();
    for (auto* p : getParameters())
        if (auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*>(p))
            if (persistsHostParam_(wid->paramID)) {
                // Plain values (the sound's index, knob 0..1), so adding a sound
                // or changing a range later can't shift what was saved.
                auto* r = dynamic_cast<juce::RangedAudioParameter*>(p);
                d.hostParams[wid->paramID.toStdString()] = r != nullptr ? r->convertFrom0to1(p->getValue()) : p->getValue();
            }

    // Snapshot only custom prompts that differ from defaults.
    static constexpr ai::PersonaId kAllPersonas[] = {
        ai::PersonaId::Interviewer, ai::PersonaId::Snarky,
        ai::PersonaId::WeatheredGuitar, ai::PersonaId::StudioEngineer,
        ai::PersonaId::CuriousAi, ai::PersonaId::PlainAssistant,
        ai::PersonaId::SongOldGuitar, ai::PersonaId::SongRockingGuitar,
    };
    for (auto id : kAllPersonas) {
        auto current = personas_.promptFor(id);
        if (current != ai::PersonaRegistry::defaultPromptFor(id))
            d.customPromptByPersona[id] = current;
    }

    const auto json = app::PluginState::toJson(d);
    dest.replaceAll(json.toRawUTF8(), json.getNumBytesAsUTF8());
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes) {
    const juce::String json = juce::String::fromUTF8(static_cast<const char*>(data), sizeInBytes);
    const auto d = app::PluginState::fromJson(json);
    stateData_.activeVoiceIndexByScene = d.activeVoiceIndexByScene;
    graph_.setVocoderMakeup(d.makeup);
    graph_.setVocoderCarrierNoise(d.carrierNoise);
    graph_.setVocoderSibilance(d.sibilance);
    graph_.setOnsetSensitivityDb(d.onsetSensitivityDb);
    setMicCaptureGain(d.micCaptureGain);
    graph_.setPitchSinging(d.pitchSinging);
    graph_.setSinging(d.singing);
    graph_.setWordSyncMode(static_cast<audio::WordSyncMode>(d.wordSyncMode));
    setSungVowelMask(d.sungVowelMask);
    setLimiterEnabled(d.limiterEnabled);
    setLimiterThresholdDb(d.limiterThresholdDb);
    for (auto* p : getParameters())
        if (auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*>(p))
            if (persistsHostParam_(wid->paramID))
                if (auto it = d.hostParams.find(wid->paramID.toStdString()); it != d.hostParams.end()) {
                    auto* r = dynamic_cast<juce::RangedAudioParameter*>(p);
                    p->setValueNotifyingHost(r != nullptr ? r->convertTo0to1(it->second) : juce::jlimit(0.0f, 1.0f, it->second));
                    synthChosen_ = true;
                }
    graph_.guitarSynth().setSettings(synthSettingsFromParams());   // heard now, not on the next sync tick
    log::info("scene -> " + juce::String(d.sceneId) + " (setStateInformation)");
    sceneEngine_.activateScene(d.sceneId);

    selectModelId(d.selectedModelId);
    currentPersonaId_ = d.personaId;
    for (auto& [id, prompt] : d.customPromptByPersona)
        personas_.setCustomPrompt(id, prompt);
    if (engine_) engine_->setPersona(currentPersonaId_, "");
}

} // namespace guitar_dsp

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new guitar_dsp::PluginProcessor();
}
