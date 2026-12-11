#include "KeyedPlayer.h"
#ifdef KP_DEBUG
#include <cstdio>
#endif

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

KeyedPlayer::~KeyedPlayer() = default;

void KeyedPlayer::prepare(double sampleRate, int /*blockSize*/) {
    limAtk_ = static_cast<float>(std::exp(-1.0 / (sampleRate * 0.0005)));   // 0.5 ms
    limRel_ = static_cast<float>(std::exp(-1.0 / (sampleRate * 0.15)));     // 150 ms
    limEnv_ = 0.0f;
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    onset_.prepare(sampleRate_);
    maxWaitSamples_ = static_cast<int>(sampleRate_ * 0.10);   // give up waiting for a fresh pitch
    minWait_    = static_cast<int>(sampleRate_ * 0.008);
    stableNeed_ = static_cast<int>(sampleRate_ * 0.010);
    repeatWait_ = static_cast<int>(sampleRate_ * 0.058);
    changeNeed_ = static_cast<int>(sampleRate_ * 0.030);
    relDebounce_ = static_cast<int>(sampleRate_ * 0.07);
    fastRel_ = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.015));
    slowAtk_ = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.040));
    slowRel_ = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.200));
    wahOpenStep_ = 1.0f / static_cast<float>(sampleRate_ * 0.07);
    followAtk_ = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.015));
    followRel_ = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.160));
    wahSm_     = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.012));
    fadeOutStep_ = 1.0f / static_cast<float>(sampleRate_ * 0.045);   // overlap old and new sounds
    fadeInStep_  = 1.0f / static_cast<float>(sampleRate_ * 0.004);
    chokeStep_   = 1.0f / static_cast<float>(sampleRate_ * 0.010);   // choke groups: ~10 ms
    newNote_.prepare(sampleRate_);
    muteHold_ = static_cast<int>(sampleRate_ * 0.06);
    ringLockout_ = static_cast<int>(sampleRate_ * 0.04);
    hfFrame_ = std::max(64, static_cast<int>(sampleRate_ * 0.005));
    hfDebounce_ = static_cast<int>(sampleRate_ * 0.06);
    lowCoef_ = 1.0f - std::exp(-2.0f * 3.14159265f * 250.0f / static_cast<float>(sampleRate_));
    legatoNeed_ = static_cast<int>(sampleRate_ * 0.04);
    muteFadeStep_ = 1.0f / static_cast<float>(sampleRate_ * 0.15);
    glideCoef_   = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.012));
    levelAtk_    = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.008));
    levelRel_    = std::exp(-1.0f / static_cast<float>(sampleRate_ * 0.150));
    guitarStep_ = 1.0f / static_cast<float>(sampleRate_ * 0.01);   // 10 ms guitar fades
    reset();
}

void KeyedPlayer::reset() {
    onset_.reset();
    for (auto& v : voices_) v = Voice{};
    pendingOnsetSamples_ = -1;
    currentMidi_ = -1;
    stableNote_ = staleNote_ = prevBlockMidi_ = -1; stableSamples_ = 0;
    fastEnv_ = slowEnv_ = 0.0f; relArmed_ = true; sinceRelOnset_ = 1 << 20;
    newNote_.reset(); quietSamples_ = 0; quietAll_ = 0;
    playingSound_ = -1; noteEnvPeak_ = 0.0f; wahOpen_ = 0.0f; wahFollow_ = wahSmooth_ = 0.0f; levelFollow_ = 0.0f;
    toneF_ = toneF2_ = wahF_ = Svf{};
    guitarGain_ = guitarTarget_ = 1.0f;
}

void KeyedPlayer::setOnsetSensitivityDb(float dB) noexcept {
    onset_.setAttackThreshold(std::pow(10.0f, dB * 0.05f));
    onset_.setRearmThreshold(std::pow(10.0f, (dB - 8.0f) * 0.05f));
}

void KeyedPlayer::setMap(Map m) {
    std::lock_guard<std::mutex> lk(mapMutex_);
    auto sp = std::make_shared<const Map>(std::move(m));
    owned_.push_back(sp);
    latest_ = sp;
    want_.store(sp.get(), std::memory_order_release);
    // Free maps the audio thread can no longer be using.
    const Map* inUse = inUse_.load(std::memory_order_acquire);
    owned_.erase(std::remove_if(owned_.begin(), owned_.end(), [&](const std::shared_ptr<const Map>& p) {
        return p.get() != sp.get() && p.get() != inUse;
    }), owned_.end());
}

std::shared_ptr<const KeyedPlayer::Map> KeyedPlayer::map() const {
    std::lock_guard<std::mutex> lk(mapMutex_);
    return latest_;
}

int KeyedPlayer::pick(const Map& m, int midi, double& rate) {
    rate = 1.0;
    if (midi < 0 || m.sounds.empty()) return -1;
    for (std::size_t i = 0; i < m.sounds.size(); ++i) {
        const auto& s = m.sounds[i];
        if (midi >= s.lo && midi <= s.hi && s.clip && !s.clip->samples.empty()) {
            rate = s.followPitch ? std::pow(2.0, (midi - s.root) / 12.0) : 1.0;
            return static_cast<int>(i);
        }
    }
    if (m.unmapped == Unmapped::Guitar || m.unmapped == Unmapped::Silent) return -1;
    int best = -1, bestD = 1 << 30;
    for (std::size_t i = 0; i < m.sounds.size(); ++i) {
        const auto& s = m.sounds[i];
        if (!s.clip || s.clip->samples.empty()) continue;
        const int d = midi < s.lo ? s.lo - midi : midi > s.hi ? midi - s.hi : 0;
        if (d < bestD) { bestD = d; best = static_cast<int>(i); }
    }
    if (best >= 0 && m.unmapped == Unmapped::NearestPitched)
        rate = std::pow(2.0, (midi - m.sounds[static_cast<std::size_t>(best)].root) / 12.0);
    return best;
}

int KeyedPlayer::findGm(const Map& m, int gmKey) {
    if (gmKey < 0) return -1;
    for (std::size_t i = 0; i < m.sounds.size(); ++i)
        if (m.sounds[i].gm == gmKey && m.sounds[i].clip && !m.sounds[i].clip->samples.empty()) return static_cast<int>(i);
    return -1;
}

void KeyedPlayer::start_(int midi) noexcept {
    // Legato kits (theremin, slide whistle): if the same sound is still going,
    // a new pluck just carries on; the glide moves the pitch.
    if (active_ && active_->legato && playingSound_ >= 0) {
        double r = 1.0;
        if (pick(*active_, midi, r) == playingSound_) {
            for (const auto& v : voices_) {
                if (!v.active() || v.fadeStep < 0.0f || v.sound != &active_->sounds[static_cast<std::size_t>(playingSound_)]) continue;
                currentMidi_ = midi;
                lastNote_.store(midi, std::memory_order_relaxed);
                noteEnvPeak_ = std::max(fastEnv_, 1e-4f);
                return;
            }
        }
    }
    currentMidi_ = midi;
    recent_[static_cast<std::size_t>(recentPos_)] = {midi, clock_};
    recentPos_ = (recentPos_ + 1) % static_cast<int>(recent_.size());
    starts_.fetch_add(1, std::memory_order_relaxed);
    lastNote_.store(midi, std::memory_order_relaxed);
    double rate = 1.0;
    const int idx = active_ ? pick(*active_, midi, rate) : -1;
    lastSound_.store(idx, std::memory_order_relaxed);
    playingSound_ = idx;
    // Re-articulate: the plunger dips partway for the new syllable instead of
    // slamming shut (a full close on every note sounded choppy).
    noteEnvPeak_ = std::max(std::max(fastEnv_, noteEnvPeak_ * 0.6f), 1e-4f);
    if (active_ && active_->followLevel) noteEnvPeak_ = std::max(fastEnv_, 1e-4f);
    wahOpen_ = std::min(wahOpen_, 0.45f);

    const bool ring = active_ && active_->letRing;
    if (ring) {
        // Let ring: earlier notes keep sounding. Re-plucking a note replaces it;
        // with more than five ringing, the oldest starts to fade.
        int ringing = 0;
        for (auto& v : voices_) {
            if (!v.active() || v.fadeStep < 0.0f) continue;
            if (v.midi == midi) v.fadeStep = -fadeOutStep_; else ++ringing;
        }
        if (ringing >= 5) {
            Voice* oldest = nullptr;
            for (auto& v : voices_) if (v.active() && v.fadeStep >= 0.0f && (!oldest || v.age < oldest->age)) oldest = &v;
            if (oldest) oldest->fadeStep = -fadeOutStep_;
        }
    } else if (active_ && active_->oneShot) {
        // Drum kits: earlier hits keep ringing. With six already sounding, the
        // oldest fades so a free voice is always near.
        int ringing = 0;
        Voice* oldest = nullptr;
        for (auto& v : voices_) {
            if (!v.active() || v.fadeStep < 0.0f) continue;
            ++ringing;
            if (!oldest || v.age < oldest->age) oldest = &v;
        }
        if (ringing >= 6 && oldest) oldest->fadeStep = -fadeOutStep_;
    } else {
        // Fade out whatever is playing, start the new sound in a free slot.
        for (auto& v : voices_)
            if (v.active() && v.fadeStep >= 0.0f) v.fadeStep = -fadeOutStep_;
    }
    if (idx >= 0) {
        // Choke groups (drum kits): a closed hi-hat cuts the ringing open one.
        const int choke = active_->sounds[static_cast<std::size_t>(idx)].chokeGroup;
        if (choke >= 0)
            for (auto& v : voices_)
                if (v.active() && v.sound->chokeGroup == choke) v.fadeStep = std::min(v.fadeStep, -chokeStep_);
        // Free voice if any, else the quietest (the oldest fading one).
        Voice* pickV = nullptr;
        for (auto& v : voices_) if (!v.active()) { pickV = &v; break; }
        if (!pickV) for (auto& v : voices_) if (!pickV || v.fade < pickV->fade) pickV = &v;
        auto& slot = *pickV;
        slot.midi = midi;
        slot.age = ++voiceSeq_;
        slot.sound = &active_->sounds[static_cast<std::size_t>(idx)];
        slot.pos = 0.0;
        // Sounds keep their own sample rate; fold the difference into the rate.
        const double srRatio = slot.sound->clip->sampleRate > 0.0 ? slot.sound->clip->sampleRate / sampleRate_ : 1.0;
        slot.rate = std::clamp(rate * srRatio, 0.125, 8.0);
        slot.gain = slot.sound->gain;
        slot.fade = 0.0f;
        slot.fadeStep = fadeInStep_;      // > 0: fading in
        slot.loop = active_->sustainHold && slot.sound->hasLoop()
                 && slot.sound->loopEnd <= static_cast<double>(slot.sound->clip->samples.size());
        slot.wrapped = false;
    }
    const bool unmappedGuitar = idx < 0 && (!active_ || active_->unmapped == Unmapped::Guitar);
    guitarTarget_ = unmappedGuitar ? 1.0f : 0.0f;
}

// The highest note a guitar plays is about E6 (24th fret, high E), plus a
// bend: readings above that are noise from tapped strings or pick scrapes.
namespace { constexpr int kMaxGuitarMidi = 90; constexpr float kMaxGuitarHz = 1500.0f; }

// While gliding, follow small moves at once; believe a big jump (over 7
// semitones) only once it has held for ~25 ms. A slide or a new note holds;
// a tap's junk reading doesn't. 0 = no trustworthy pitch: hold where we are.
float KeyedPlayer::steadyGlideHz_(float hz, std::size_t n) noexcept {
    if (!(hz > 30.0f && hz < kMaxGuitarHz)) return 0.0f;
    if (glideHz_ <= 0.0) { glideHz_ = hz; return hz; }
    if (std::abs(12.0 * std::log2(hz / glideHz_)) <= 7.0) {
        glideHz_ = hz; pendingHz_ = 0.0; pendingSamples_ = 0;
        return hz;
    }
    if (pendingHz_ > 0.0 && std::abs(12.0 * std::log2(hz / pendingHz_)) < 1.0) pendingSamples_ += n;
    else { pendingHz_ = hz; pendingSamples_ = n; }
    if (static_cast<double>(pendingSamples_) >= sampleRate_ * 0.025) {
        glideHz_ = hz; pendingHz_ = 0.0; pendingSamples_ = 0;
        return hz;
    }
    return 0.0f;
}

void KeyedPlayer::process(const float* in, int detectedMidi, float* out, std::size_t n, float detectedHz) noexcept {
    if (detectedMidi > kMaxGuitarMidi) detectedMidi = -1;   // noise, not a note (G26)
    detectedHz = steadyGlideHz_(detectedHz, n);
    // Pick up a new map at block boundaries.
    const Map* want = want_.load(std::memory_order_acquire);
    if (want != active_) {
        active_ = want;
        for (auto& v : voices_) v = Voice{};   // old sounds may belong to the old map
        riffPos_ = 0;
        riffLastStart_ = -1;
        pendingOnsetSamples_ = -1;   // a pluck under the old kit doesn't carry over
        riffStep_.store(0, std::memory_order_relaxed);
        inUse_.store(active_, std::memory_order_release);
        guitarTarget_ = (active_ == nullptr || active_->unmapped == Unmapped::Guitar) ? 1.0f : 0.0f;
    }
    if (active_ == nullptr) {   // no kit: guitar through
        std::copy(in, in + n, out);
        return;
    }

    // Per-block filter coefficients.
    const float pi = 3.14159265f;
    const float sr = static_cast<float>(sampleRate_);
    const float toneHz = 1200.0f * std::pow(20000.0f / 1200.0f, std::clamp(active_->tone, 0.0f, 1.0f));
    const bool  toneOn = active_->tone < 0.98f;
    const float gTone = std::tan(pi * std::min(toneHz, sr * 0.45f) / sr);
    const float wahAmt = std::clamp(active_->wah, 0.0f, 1.0f);
    const bool  riffKit = !active_->riff.empty();
    if (riffRestart_.exchange(false, std::memory_order_relaxed)) { riffPos_ = 0; riffStep_.store(0, std::memory_order_relaxed); }
    const bool  glide = active_->glide && !active_->letRing && !riffKit && detectedHz > 30.0f;
    const double gCoef = std::exp(-1.0 / (sampleRate_ * std::clamp(static_cast<double>(active_->glideMs), 1.0, 500.0) / 1000.0));
    // Looping sounds fade over the kit's release time when let go.
    const float relStep = 1.0f / static_cast<float>(sampleRate_ * std::clamp(static_cast<double>(active_->releaseMs), 10.0, 3000.0) / 1000.0);

    for (std::size_t i = 0; i < n; ++i) {
        const float x = in[i];
        const bool absOnset = onset_.processSample(x);
        const bool relOnset = relativeOnset_(x);
        if (detectedMidi == stableNote_) ++stableSamples_;
        else { stableNote_ = detectedMidi; stableSamples_ = 0; }

        const bool ring = active_->letRing;
        ++clock_;
        // A looping sound plays only while the strings ring: once they have been
        // quiet for a moment (muted, or the note died away) it fades out. This
        // also means no voice can loop on forever over silence.
        quietAll_ = fastEnv_ < 0.0025f ? quietAll_ + 1 : 0;
        if (quietAll_ >= muteHold_)
            for (auto& v : voices_) if (v.active() && v.loop && v.fadeStep >= 0.0f) v.fadeStep = -relStep;
        // Pick attacks (high-frequency click) or low-string plucks (low-band jump).
#ifdef KP_NO_LOW
        const bool attack = attackOnset_(x);
#else
        const bool attack = attackOnset_(x) | lowOnset_(x);
#endif
        if (riffKit) {
            // Riff kit (G26): any pluck plays the riff's next note. One pluck can
            // trip both detectors, so starts closer than 70 ms are one pluck.
            if ((absOnset || attack) && (riffLastStart_ < 0 || clock_ - riffLastStart_ > static_cast<long long>(sampleRate_ * 0.07))) {
                riffLastStart_ = clock_;
                const int note = active_->riff[riffPos_ % active_->riff.size()];
                riffPos_ = (riffPos_ + 1) % active_->riff.size();
                riffStep_.store(static_cast<int>(riffPos_), std::memory_order_relaxed);
                start_(note);
            }
        } else if (ring) {
            newNote_.push(x);
            // Strings muted: let everything fade (notes ring only while you let them).
            quietSamples_ = fastEnv_ < 0.0025f ? quietSamples_ + 1 : 0;
            if (quietSamples_ == muteHold_)
                for (auto& v : voices_) if (v.active() && v.fadeStep >= 0.0f) v.fadeStep = v.loop ? -relStep : -muteFadeStep_;
            if (attack) newNote_.markOnset();
            while (newNote_.hasResult()) {
                const auto r = newNote_.popResult();
#ifdef KP_DEBUG
                std::fprintf(stderr, "t=%.3f   detect share %.2f notes", (dbgPos_ + i) / sampleRate_, r.newShare);
                for (int k = 0; k < r.count; ++k) std::fprintf(stderr, " %d", r.notes[k]);
                std::fprintf(stderr, "\n");
#endif
                if (r.newShare < 0.06f) continue;   // a string settling or a bump, not a note
                for (int k = 0; k < r.count; ++k) {
                    const int note = r.notes[k];
                    // Overlapping analyses of one sweep report the same note: once is enough.
                    if (note < 40 || note > 88 || startedWithin_(note, sampleRate_ * 0.15)) continue;
                    start_(note);
                }
            }
            // Hammer-ons, pull-offs, slides: a new steady pitch with no pick
            // attack. Hops between strings that are already ringing are ignored.
#ifndef KP_NO_LEGATO
            if (stableNote_ >= 40 && stableNote_ <= 88 && stableNote_ != legatoLast_
                && stableSamples_ >= legatoNeed_ && fastEnv_ > 0.004f && !newNote_.collecting()) {
                legatoLast_ = stableNote_;
                if (!sounding_(stableNote_) && !startedWithin_(stableNote_, sampleRate_ * 0.4)) {
#ifdef KP_DEBUG
                    std::fprintf(stderr, "t=%.3f   legato %d\n", (dbgPos_ + i) / sampleRate_, stableNote_);
#endif
                    start_(stableNote_);
                }
            }
#endif
        }
        if (!ring && !riffKit && (absOnset || attack) && pendingOnsetSamples_ < 0) {
            pendingOnsetSamples_ = 0;
            // What the tracker says right now is (mostly) the old note.
            staleNote_ = prevBlockMidi_ >= 0 ? prevBlockMidi_ : currentMidi_;
        }
        if (!ring && !riffKit && pendingOnsetSamples_ >= 0) {
            ++pendingOnsetSamples_;
            const bool steady = stableNote_ >= 0 && stableSamples_ >= stableNeed_;
            int note = -2;   // -2: keep waiting
            if (steady && stableNote_ != staleNote_ && pendingOnsetSamples_ >= minWait_) note = stableNote_;
            else if (steady && stableNote_ == staleNote_ && pendingOnsetSamples_ >= repeatWait_) note = stableNote_;
            else if (pendingOnsetSamples_ >= maxWaitSamples_)
                note = stableNote_ >= 0 ? stableNote_ : (detectedMidi >= 0 ? detectedMidi : currentMidi_);
            if (note != -2) { start_(note); pendingOnsetSamples_ = -1; }
        } else if (!ring && !riffKit && !active_->glide && !active_->oneShot && currentMidi_ >= 0 && stableNote_ >= 0 && stableNote_ != currentMidi_
                   && stableSamples_ >= changeNeed_ && fastEnv_ > 0.004f
                   && !startedWithin_(stableNote_, sampleRate_ * 1.5)) {
            changeNote_(stableNote_);
        }

        float y = 0.0f;
        for (auto& v : voices_) {
            if (!v.active()) continue;
            const auto& s = v.sound->clip->samples;
            const auto i0 = static_cast<std::size_t>(v.pos);
            float xm1, x0, x1, x2;
            if (v.loop) {
                // Sustain loop: read across the seam (indices wrap loopEnd -> loopStart),
                // so the interpolation sees the loop as one continuous wave.
                const auto ls = static_cast<std::size_t>(v.sound->loopStart), le = static_cast<std::size_t>(v.sound->loopEnd);
                const std::size_t len = le - ls;
                auto at = [&](std::size_t j) { return j >= le ? s[j - len] : s[j]; };
                x0 = at(i0); x1 = at(i0 + 1); x2 = at(i0 + 2);
                xm1 = i0 == 0 ? x0 : (v.wrapped && i0 == ls) ? s[le - 1] : s[i0 - 1];
            } else {
                if (i0 + 2 >= s.size()) { v = Voice{}; continue; }
                xm1 = i0 > 0 ? s[i0 - 1] : s[i0]; x0 = s[i0]; x1 = s[i0 + 1]; x2 = s[i0 + 2];
            }
            // 4-point Hermite: cleaner than linear when a sound is pitched up.
            const float t = static_cast<float>(v.pos - static_cast<double>(i0));
            const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2,
                        c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            y += (((c3 * t + c2) * t + c1) * t + x0) * v.gain * v.fade;
            if (glide && v.fadeStep >= 0.0f && v.sound->followPitch) {
                // Slides & bends: track the exact frequency, not the note.
                const double rootHz = 440.0 * std::pow(2.0, (v.sound->root - 69) / 12.0);
                const double srRatio = v.sound->clip->sampleRate > 0.0 ? v.sound->clip->sampleRate / sampleRate_ : 1.0;
                const double target = std::clamp(detectedHz / rootHz * srRatio, 0.125, 8.0);
                v.rate = gCoef * v.rate + (1.0 - gCoef) * target;
            }
            v.pos += v.rate;
            if (v.loop && v.pos >= v.sound->loopEnd) {   // keep the fraction: no jump in phase
                v.pos -= v.sound->loopEnd - v.sound->loopStart;
                v.wrapped = true;
            }
            if (v.fadeStep < 0.0f) { v.fade += v.fadeStep; if (v.fade <= 0.0f) v = Voice{}; }
            else if (v.fadeStep > 0.0f) { v.fade += v.fadeStep; if (v.fade >= 1.0f) { v.fade = 1.0f; v.fadeStep = 0.0f; } }
        }

        if (active_->followLevel) {
            // Volume follows the strings: swells with the pick, silent when muted.
            noteEnvPeak_ = std::max(noteEnvPeak_, fastEnv_);
            const float target = std::clamp(1.4f * fastEnv_ / std::max(noteEnvPeak_, 1e-4f), 0.0f, 1.0f);
            const float c = target > levelFollow_ ? levelAtk_ : levelRel_;
            levelFollow_ = c * levelFollow_ + (1.0f - c) * target;
            y *= levelFollow_;
        }
        if (toneOn) y = toneF2_.lp(toneF_.lp(y, gTone, 1.414f), gTone, 1.414f);   // 24 dB/oct
        if (wahAmt > 0.0f) {
            // Plunger mute: opens over ~70 ms after the note starts, then closes
            // as your guitar note fades (envelope relative to its attack).
            wahOpen_ = std::min(1.0f, wahOpen_ + wahOpenStep_);
            const float target = std::clamp(fastEnv_ / noteEnvPeak_, 0.0f, 1.0f);
            const float c = target > wahFollow_ ? followAtk_ : followRel_;
            wahFollow_ = c * wahFollow_ + (1.0f - c) * target;
            // Never fully shut while a sound plays (keeps "wah wah" connected).
            const float openRaw = 0.18f + 0.82f * wahOpen_ * std::sqrt(wahFollow_);
            wahSmooth_ = wahSm_ * wahSmooth_ + (1.0f - wahSm_) * openRaw;
            const float open = wahSmooth_;
            const float hz = 300.0f * std::pow(11.0f, open);   // 300 Hz .. 3.3 kHz
            const float g = std::tan(pi * hz / sr);
            const float w = wahF_.lp(y, g, 0.45f) * 1.2f;      // resonant, vowel-like
            y += wahAmt * (w - y);
        }

        // Guitar pass-through for unmapped notes (short ramps, no clicks).
        if (guitarGain_ < guitarTarget_) guitarGain_ = std::min(guitarTarget_, guitarGain_ + guitarStep_);
        else if (guitarGain_ > guitarTarget_) guitarGain_ = std::max(guitarTarget_, guitarGain_ - guitarStep_);
        {   // Limiter on the kit's sound (G26): stacked notes get turned down, not clipped.
            constexpr float ceiling = 0.89f;   // -1 dBFS
            const float a = std::abs(y);
            limEnv_ = a > limEnv_ ? limAtk_ * limEnv_ + (1.0f - limAtk_) * a : limRel_ * limEnv_ + (1.0f - limRel_) * a;
            const float gain = limEnv_ > ceiling ? ceiling / limEnv_ : 1.0f;
            y *= gain;
            const float ay = std::abs(y);
            if (ay > 0.9f)   // the odd fast peak the envelope hasn't caught: a smooth knee up to 1.0
                y = std::copysign(0.9f + 0.1f * std::tanh((ay - 0.9f) * 10.0f), y);
            if (i + 1 == n) limGainOut_.store(gain, std::memory_order_relaxed);
        }
        out[i] = y + x * guitarGain_;
    }
    prevBlockMidi_ = detectedMidi;
#ifdef KP_DEBUG
    dbgPos_ += static_cast<double>(n);
#endif
}

bool KeyedPlayer::lowOnset_(float x) noexcept {
    // Low strings plucked softly (thumb) have little click: watch the low band too.
    lowLp_ += lowCoef_ * (x - lowLp_);
    lowAcc_ += lowLp_ * lowLp_;
    if (lowSince_ < (1 << 20)) ++lowSince_;
    if (++lowCount_ < hfFrame_) return false;
    const float e = lowAcc_ / static_cast<float>(hfFrame_);
    lowAcc_ = 0.0f; lowCount_ = 0;
    float avg = 0.0f;
    for (float h : lowHist_) avg += h;
    avg /= static_cast<float>(lowHist_.size());
    lowHist_[static_cast<std::size_t>(lowHistPos_)] = e;
    lowHistPos_ = (lowHistPos_ + 1) % static_cast<int>(lowHist_.size());
#ifndef KP_LOW_RATIO
#define KP_LOW_RATIO 6.0f
#endif
    if (e > KP_LOW_RATIO * avg + 1e-7f && e > 1e-5f && lowSince_ > hfDebounce_) { lowSince_ = 0; return true; }
    return false;
}

bool KeyedPlayer::startedWithin_(int midi, double samples) const noexcept {
    for (const auto& r : recent_)
        if (r.midi == midi && static_cast<double>(clock_ - r.at) < samples) return true;
    return false;
}

bool KeyedPlayer::sounding_(int midi) const noexcept {
    for (const auto& v : voices_) if (v.active() && v.fadeStep >= 0.0f && v.midi == midi) return true;
    return false;
}

bool KeyedPlayer::attackOnset_(float x) noexcept {
    const float d = x - hfPrevX_;
    hfPrevX_ = x;
    hfAcc_ += d * d;
    if (hfSince_ < (1 << 20)) ++hfSince_;
    if (++hfCount_ < hfFrame_) return false;
    const float e = hfAcc_ / static_cast<float>(hfFrame_);
    hfAcc_ = 0.0f; hfCount_ = 0;
    float avg = 0.0f;
    for (float h : hfHist_) avg += h;
    avg /= static_cast<float>(hfHist_.size());
    hfHist_[static_cast<std::size_t>(hfHistPos_)] = e;
    hfHistPos_ = (hfHistPos_ + 1) % static_cast<int>(hfHist_.size());
    // A pick attack: a sudden jump in high-frequency energy. Ringing strings
    // beat in level but stay smooth up there.
    // The pick often touches the string ~50 ms before the note: a much bigger
    // attack inside the debounce window takes over.
#ifndef KP_HF_RATIO
#define KP_HF_RATIO 4.0f
#endif
    const bool jump = e > KP_HF_RATIO * avg + 1e-7f && e > 2e-6f;
    if (jump && (hfSince_ > hfDebounce_ || e > 3.0f * hfLastTrig_)) { hfSince_ = 0; hfLastTrig_ = e; return true; }
    return false;
}

bool KeyedPlayer::relativeOnset_(float x) noexcept {
    const float a = std::abs(x);
    fastEnv_ = a > fastEnv_ ? a : fastEnv_ * fastRel_;
    slowEnv_ = a > slowEnv_ ? slowAtk_ * slowEnv_ + (1.0f - slowAtk_) * a
                            : slowRel_ * slowEnv_ + (1.0f - slowRel_) * a;
    if (sinceRelOnset_ < (1 << 20)) ++sinceRelOnset_;
    // A pick attack on a ringing string: the fast envelope jumps well above
    // the slow one even though the level never dropped to silence.
    if (relArmed_ && fastEnv_ > 2.2f * slowEnv_ + 0.002f && sinceRelOnset_ > relDebounce_) {
        relArmed_ = false; sinceRelOnset_ = 0;
        return true;
    }
    if (!relArmed_ && fastEnv_ < 1.4f * slowEnv_) relArmed_ = true;
    return false;
}

void KeyedPlayer::changeNote_(int midi) noexcept {
    double rate = 1.0;
    const int idx = active_ ? pick(*active_, midi, rate) : -1;
    // The same sound is still playing: bend it to the new note, don't restart.
    if (idx >= 0 && idx == playingSound_) {
        for (auto& v : voices_) {
            if (!v.active() || v.fadeStep < 0.0f || v.sound != &active_->sounds[static_cast<std::size_t>(idx)]) continue;
            const double srRatio = v.sound->clip->sampleRate > 0.0 ? v.sound->clip->sampleRate / sampleRate_ : 1.0;
            v.rate = std::clamp(rate * srRatio, 0.125, 8.0);
            currentMidi_ = midi;
            lastNote_.store(midi, std::memory_order_relaxed);
            retunes_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    start_(midi);
}

} // namespace guitar_dsp::audio
