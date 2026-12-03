#include "KeyedPlayer.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

KeyedPlayer::~KeyedPlayer() = default;

void KeyedPlayer::prepare(double sampleRate, int /*blockSize*/) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    onset_.prepare(sampleRate_);
    maxWaitSamples_ = static_cast<int>(sampleRate_ * 0.07);   // wait up to 70 ms for a pitch
    guitarStep_ = 1.0f / static_cast<float>(sampleRate_ * 0.01);   // 10 ms guitar fades
    reset();
}

void KeyedPlayer::reset() {
    onset_.reset();
    for (auto& v : voices_) v = Voice{};
    pendingOnsetSamples_ = -1;
    currentMidi_ = -1;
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

void KeyedPlayer::start_(int midi) noexcept {
    currentMidi_ = midi;
    lastNote_.store(midi, std::memory_order_relaxed);
    double rate = 1.0;
    const int idx = active_ ? pick(*active_, midi, rate) : -1;
    lastSound_.store(idx, std::memory_order_relaxed);

    // Fade out whatever is playing (20 ms), start the new sound in the other slot.
    for (auto& v : voices_)
        if (v.active() && v.fadeStep >= 0.0f) v.fadeStep = -1.0f / static_cast<float>(sampleRate_ * 0.02);
    if (idx >= 0) {
        auto& slot = voices_[0].active() ? voices_[1] : voices_[0];
        slot.sound = &active_->sounds[static_cast<std::size_t>(idx)];
        slot.pos = 0.0;
        // Sounds keep their own sample rate; fold the difference into the rate.
        const double srRatio = slot.sound->clip->sampleRate > 0.0 ? slot.sound->clip->sampleRate / sampleRate_ : 1.0;
        slot.rate = std::clamp(rate * srRatio, 0.125, 8.0);
        slot.gain = slot.sound->gain;
        slot.fade = 1.0f;
        slot.fadeStep = 0.0f;
    }
    const bool unmappedGuitar = idx < 0 && (!active_ || active_->unmapped == Unmapped::Guitar);
    guitarTarget_ = unmappedGuitar ? 1.0f : 0.0f;
}

void KeyedPlayer::process(const float* in, int detectedMidi, float* out, std::size_t n) noexcept {
    // Pick up a new map at block boundaries.
    const Map* want = want_.load(std::memory_order_acquire);
    if (want != active_) {
        active_ = want;
        for (auto& v : voices_) v = Voice{};   // old sounds may belong to the old map
        inUse_.store(active_, std::memory_order_release);
        guitarTarget_ = (active_ == nullptr || active_->unmapped == Unmapped::Guitar) ? 1.0f : 0.0f;
    }
    if (active_ == nullptr) {   // no kit: guitar through
        std::copy(in, in + n, out);
        return;
    }

    for (std::size_t i = 0; i < n; ++i) {
        if (onset_.processSample(in[i])) pendingOnsetSamples_ = 0;
        if (pendingOnsetSamples_ >= 0) {
            // Start as soon as there's a pitch; give up waiting after ~70 ms and use
            // whatever we have (the previous note's pitch as a last resort).
            if (detectedMidi >= 0 || pendingOnsetSamples_ >= maxWaitSamples_) {
                start_(detectedMidi >= 0 ? detectedMidi : currentMidi_);
                pendingOnsetSamples_ = -1;
            } else {
                ++pendingOnsetSamples_;
            }
        }

        float y = 0.0f;
        for (auto& v : voices_) {
            if (!v.active()) continue;
            const auto& s = v.sound->clip->samples;
            const auto i0 = static_cast<std::size_t>(v.pos);
            if (i0 + 1 >= s.size()) { v = Voice{}; continue; }
            const float frac = static_cast<float>(v.pos - static_cast<double>(i0));
            y += (s[i0] + (s[i0 + 1] - s[i0]) * frac) * v.gain * v.fade;
            v.pos += v.rate;
            if (v.fadeStep < 0.0f) { v.fade += v.fadeStep; if (v.fade <= 0.0f) v = Voice{}; }
        }

        // Guitar pass-through for unmapped notes (short ramps, no clicks).
        if (guitarGain_ < guitarTarget_) guitarGain_ = std::min(guitarTarget_, guitarGain_ + guitarStep_);
        else if (guitarGain_ > guitarTarget_) guitarGain_ = std::max(guitarTarget_, guitarGain_ - guitarStep_);
        out[i] = y + in[i] * guitarGain_;
    }
}

} // namespace guitar_dsp::audio
