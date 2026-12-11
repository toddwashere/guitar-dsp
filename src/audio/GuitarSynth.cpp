#include "GuitarSynth.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

namespace {
constexpr float kPi = 3.14159265358979323846f;

inline float onePoleCoeff(double sr, float ms) {
    if (ms <= 0.0f) return 0.0f;
    return static_cast<float>(std::exp(-1.0 / (sr * ms * 0.001)));
}

// PolyBLEP residual for band-limited saw / square edges.
inline float polyBlep(double t, double dt) {
    if (t < dt) { const double x = t / dt; return static_cast<float>(x + x - x * x - 1.0); }
    if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return static_cast<float>(x * x + x + x + 1.0); }
    return 0.0f;
}

struct Vowel { float f1, f2, f3; };
constexpr Vowel kOo {300.0f,  870.0f, 2240.0f};
constexpr Vowel kOh {550.0f,  880.0f, 2400.0f};
constexpr Vowel kAh {730.0f, 1090.0f, 2440.0f};

inline Vowel lerpVowel(const Vowel& a, const Vowel& b, float t) {
    return {a.f1 + (b.f1 - a.f1) * t, a.f2 + (b.f2 - a.f2) * t, a.f3 + (b.f3 - a.f3) * t};
}
} // namespace

GuitarSynth::GuitarSynth() = default;

const std::vector<GuitarSynth::Preset>& GuitarSynth::presets() {
    // sound, tone, drive, glide, space, wah, talk, sub
    static const std::vector<Preset> p{
        {"Fat Saw Wah",  {Sound::Saw,    0.45f, 0.35f, 0.15f, 0.20f, 0.70f, 0.00f, 0.40f}},
        {"Square Lead",  {Sound::Square, 0.60f, 0.25f, 0.25f, 0.25f, 0.35f, 0.00f, 0.15f}},
        {"Soft Glow",    {Sound::Soft,   0.40f, 0.10f, 0.40f, 0.45f, 0.25f, 0.00f, 0.20f}},
        {"Talking Wah",  {Sound::Vocal,  0.50f, 0.30f, 0.10f, 0.15f, 0.55f, 0.85f, 0.25f}},
        {"Talk Box",     {Sound::TalkBox, 0.85f, 0.45f, 0.00f, 0.12f, 0.25f, 0.90f, 0.00f}},
        {"Sub Bass",     {Sound::Saw,    0.25f, 0.20f, 0.05f, 0.05f, 0.20f, 0.00f, 0.90f}},
    };
    return p;
}

void GuitarSynth::prepare(double sampleRate, int /*blockSize*/) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    envAtk_     = onePoleCoeff(sampleRate_, 1.5f);
    envRel_     = onePoleCoeff(sampleRate_, 140.0f);
    envPeakRel_ = onePoleCoeff(sampleRate_, 4000.0f);
    preLpA_     = 1.0f - static_cast<float>(std::exp(-2.0 * kPi * 900.0 / sampleRate_));

    const double scale = sampleRate_ / 44100.0;
    constexpr std::array<int, 4> combLen {1116, 1188, 1277, 1356};
    constexpr std::array<int, 2> apLen {556, 441};
    for (std::size_t i = 0; i < combs_.size(); ++i)
        combs_[i].buf.assign(static_cast<std::size_t>(combLen[i] * scale) + 1, 0.0f);
    for (std::size_t i = 0; i < allpasses_.size(); ++i)
        allpasses_[i].buf.assign(static_cast<std::size_t>(apLen[i] * scale) + 1, 0.0f);
    reset();
}

void GuitarSynth::reset() {
    env_ = 0.0f; envPeak_ = 1e-3f; envOut_.store(0.0f);
    dcX1_ = dcY1_ = 0.0f; preLp_ = 0.0f;
    subLp1_ = subLp2_ = 0.0f; subPeak_ = 1e-4f;
    subState_ = false; lastPositive_ = false; subSmooth_ = 0.0f;
    phase_ = 0.0; freq_ = 0.0f; heldHz_ = 0.0f; softLp_ = 0.0f;
    main_.reset();
    for (auto& f : formants_) f.reset();
    vowelSmooth_ = mouthVowel_.load(std::memory_order_relaxed);
    openSmooth_ = mouthOpen_.load(std::memory_order_relaxed);
    mouthLp_ = 0.0f;
    mouthCoefVowel_ = mouthCoefOpen_ = -1.0f;   // recompute on the next sample
    cutoffSmooth_ = 800.0f;
    for (auto& c : combs_) { std::fill(c.buf.begin(), c.buf.end(), 0.0f); c.idx = 0; c.store = 0.0f; }
    for (auto& a : allpasses_) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.idx = 0; }
    outX1_ = outY1_ = 0.0f;
}

void GuitarSynth::setSettings(const Settings& s) noexcept {
    sound_.store(static_cast<int>(s.sound), std::memory_order_relaxed);
    tone_.store(s.tone, std::memory_order_relaxed);
    drive_.store(s.drive, std::memory_order_relaxed);
    glide_.store(s.glide, std::memory_order_relaxed);
    space_.store(s.space, std::memory_order_relaxed);
    wah_.store(s.wah, std::memory_order_relaxed);
    talk_.store(s.talk, std::memory_order_relaxed);
    sub_.store(s.sub, std::memory_order_relaxed);
}

GuitarSynth::Settings GuitarSynth::settings() const noexcept {
    Settings s;
    s.sound = static_cast<Sound>(sound_.load(std::memory_order_relaxed));
    s.tone  = tone_.load(std::memory_order_relaxed);
    s.drive = drive_.load(std::memory_order_relaxed);
    s.glide = glide_.load(std::memory_order_relaxed);
    s.space = space_.load(std::memory_order_relaxed);
    s.wah   = wah_.load(std::memory_order_relaxed);
    s.talk  = talk_.load(std::memory_order_relaxed);
    s.sub   = sub_.load(std::memory_order_relaxed);
    return s;
}

float GuitarSynth::gFor(float hz) const noexcept {
    const float f = std::clamp(hz, 20.0f, static_cast<float>(sampleRate_) * 0.45f);
    return std::tan(kPi * f / static_cast<float>(sampleRate_));
}

void GuitarSynth::process(const float* in, float detectedHz, float* out,
                          std::size_t n) noexcept {
    const Settings s = settings();
    const float sr = static_cast<float>(sampleRate_);

    // Per-sound blend of A (shaped guitar) and B (tracked oscillator).
    float shapeK = 3.0f, asym = 0.3f, mixA = 0.45f, mixB = 0.55f;
    float talk = s.talk;
    switch (s.sound) {
        case Sound::Saw:    shapeK = 3.0f; asym = 0.30f; mixA = 0.45f; mixB = 0.55f; break;
        case Sound::Square: shapeK = 9.0f; asym = 0.00f; mixA = 0.55f; mixB = 0.45f; break;
        case Sound::Soft:   shapeK = 1.2f; asym = 0.10f; mixA = 0.25f; mixB = 0.60f; break;
        case Sound::Vocal:  shapeK = 2.5f; asym = 0.20f; mixA = 0.60f; mixB = 0.35f;
                            talk = std::max(talk, 0.6f); break;
        case Sound::TalkBox: shapeK = 1.6f; asym = 0.10f; mixA = 1.0f; mixB = 0.0f;
                             talk = 0.6f + 0.4f * talk; break;   // always a mouth; the slider sets how much
    }
    const bool talkBox = s.sound == Sound::TalkBox;
    const bool manual  = mouthManual_.load(std::memory_order_relaxed);
    const float vowelTarget = mouthVowel_.load(std::memory_order_relaxed);
    const float openTarget  = mouthOpen_.load(std::memory_order_relaxed);
    const float mouthA = onePoleCoeff(sampleRate_, 25.0f);   // pad / pedal smoothing
    const float shapeNorm = 1.0f / std::tanh(shapeK);

    // Filter settings.
    const float baseCut = 200.0f * std::pow(2.0f, s.tone * 5.0f);   // 200 .. 6400 Hz
    const float k       = 1.0f / (0.8f + 3.2f * s.wah);              // resonance rises with wah
    const float cutA    = onePoleCoeff(sampleRate_, 1.0f);

    // Glide (B oscillator), log-domain one-pole.
    const float glideMs = s.glide * 250.0f;
    const float glideA  = onePoleCoeff(sampleRate_, glideMs);

    const float driveGain = 1.0f + s.drive * 6.0f;
    const float driveNorm = 1.0f / (1.0f + s.drive * 1.5f);
    const float space     = s.space;

    if (detectedHz > 30.0f) heldHz_ = detectedHz;
    const float targetHz = heldHz_;
    // Sub-octave tracks the fundamental: two one-poles just above it.
    const float subCut = std::clamp(heldHz_ > 0.0f ? heldHz_ * 1.3f : 300.0f, 70.0f, 700.0f);
    const float subA   = 1.0f - std::exp(-2.0f * kPi * subCut / sr);

    float envOutLast = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        // ---- input DC blocker + envelope --------------------------------
        const float x0 = in[i];
        const float x  = x0 - dcX1_ + 0.995f * dcY1_;
        dcX1_ = x0; dcY1_ = x;

        const float ax = std::fabs(x);
        env_ = ax > env_ ? envAtk_ * env_ + (1.0f - envAtk_) * ax
                         : envRel_ * env_ + (1.0f - envRel_) * ax;
        envPeak_ = env_ > envPeak_ ? env_ : std::max(1e-3f, envPeak_ * envPeakRel_);
        float envNorm = std::min(1.0f, env_ / envPeak_);
        // Noise gate: at least -50 dBFS and within ~26 dB of the recent peak, so
        // room hiss between notes never "plays" the synth.
        const float gateAt = std::max(0.003f, envPeak_ * 0.05f);
        const float gate = std::clamp((env_ - gateAt) / gateAt, 0.0f, 1.0f);
        const float amp  = envNorm * gate;
        envOutLast = amp;

        // ---- A: squared guitar + sub-octave ------------------------------
        preLp_ += preLpA_ * (x - preLp_);
        // The talk box keeps the guitar's top end: vowels need a bright carrier.
        const float xn = (talkBox ? x : preLp_) / std::max(env_ * 1.4f, 1e-4f);     // ~±1 regardless of level
        const float shaped = std::tanh(shapeK * (xn + asym * xn * xn)) * shapeNorm;
        const float a = shaped * amp;

        subLp1_ += subA * (x - subLp1_);
        subLp2_ += subA * (subLp1_ - subLp2_);
        subPeak_ = std::max(std::fabs(subLp2_), subPeak_ * 0.9995f);
        const float sn = subLp2_ / std::max(subPeak_, 1e-5f);
        if (!lastPositive_ && sn > 0.2f)      { lastPositive_ = true; subState_ = !subState_; }
        else if (lastPositive_ && sn < -0.2f) { lastPositive_ = false; }
        subSmooth_ += 0.35f * ((subState_ ? 1.0f : -1.0f) - subSmooth_);
        const float sub = talkBox ? 0.0f : subSmooth_ * amp * s.sub * 0.6f;   // the talk box is the guitar alone

        // ---- B: tracked oscillator -------------------------------------
        float b = 0.0f;
        if (targetHz > 0.0f) {
            // Glide only between nearby notes; a big jump (new phrase, or the
            // tracker hopping an octave) snaps so it never swoops audibly.
            const bool bigJump = freq_ > 0.0f && std::fabs(std::log2(targetHz / freq_)) > 7.0f / 12.0f;
            if (freq_ <= 0.0f || glideA <= 0.0f || bigJump) freq_ = targetHz;
            else freq_ = std::exp(glideA * std::log(freq_) + (1.0f - glideA) * std::log(targetHz));
            const double dt = freq_ / sampleRate_;
            float osc;
            if (s.sound == Sound::Square) {
                osc = phase_ < 0.5 ? 1.0f : -1.0f;
                osc += polyBlep(phase_, dt);
                double p2 = phase_ + 0.5; if (p2 >= 1.0) p2 -= 1.0;
                osc -= polyBlep(p2, dt);
                osc *= 0.8f;
            } else {
                osc = static_cast<float>(2.0 * phase_ - 1.0) - polyBlep(phase_, dt);
                if (s.sound == Sound::Soft) {   // rounder: low-passed saw
                    softLp_ += 0.08f * (osc - softLp_);
                    osc = softLp_ * 1.6f;
                }
            }
            phase_ += dt; if (phase_ >= 1.0) phase_ -= 1.0;
            b = osc * amp;
        }

        float y = mixA * a + mixB * b + sub;

        // ---- envelope filter ("Wah") -----------------------------------
        const float cutTarget = std::min(baseCut * std::pow(2.0f, s.wah * envNorm * 4.0f), sr * 0.42f);
        cutoffSmooth_ = cutA * cutoffSmooth_ + (1.0f - cutA) * cutTarget;
        y = main_.process(y, gFor(cutoffSmooth_), k);

        // ---- vowel filter ("Talk") -------------------------------------
        if (talkBox) {
            // Manual: follow the pad / pedal. Auto: picking opens the mouth
            // (OO -> OH -> AH), the same "wah-wow" as Vocal.
            const float vt = manual ? vowelTarget : 1.0f - 0.5f * envNorm;
            const float ot = manual ? openTarget : 0.25f + 0.75f * envNorm;
            vowelSmooth_ = mouthA * vowelSmooth_ + (1.0f - mouthA) * vt;
            openSmooth_  = mouthA * openSmooth_  + (1.0f - mouthA) * ot;
            // Filter coefficients only when the mouth has moved (they cost logs/tans).
            if (std::fabs(vowelSmooth_ - mouthCoefVowel_) > 1e-4f || std::fabs(openSmooth_ - mouthCoefOpen_) > 1e-4f) {
                mouthCoefVowel_ = vowelSmooth_; mouthCoefOpen_ = openSmooth_;
                const Vowel3 v = vowelAt(vowelSmooth_);
                mouthG_[0] = gFor(v.f1); mouthG_[1] = gFor(v.f2); mouthG_[2] = gFor(v.f3);
                // A closing mouth muffles ("mm"): low-pass 250 Hz .. 8 kHz.
                const float lpHz = 250.0f * std::pow(2.0f, openSmooth_ * 5.0f);
                mouthLpA_ = 1.0f - std::exp(-2.0f * kPi * lpHz / sr);
            }
            float bp1 = 0.0f, bp2 = 0.0f, bp3 = 0.0f;
            formants_[0].process(y, mouthG_[0], 0.14f, &bp1);
            formants_[1].process(y, mouthG_[1], 0.12f, &bp2);
            formants_[2].process(y, mouthG_[2], 0.10f, &bp3);
            float f = (bp1 + 0.6f * bp2 + 0.35f * bp3) * 1.6f;
            mouthLp_ += mouthLpA_ * (f - mouthLp_);
            f = mouthLp_ * (0.3f + 0.7f * openSmooth_);
            y = (1.0f - talk) * y * openSmooth_ + talk * f;
        } else if (talk > 0.001f) {
            const float m = envNorm;   // closed "oo" when soft, open "ah" at the bloom
            const Vowel v = m < 0.5f ? lerpVowel(kOo, kOh, m * 2.0f)
                                     : lerpVowel(kOh, kAh, (m - 0.5f) * 2.0f);
            float bp1 = 0.0f, bp2 = 0.0f, bp3 = 0.0f;
            formants_[0].process(y, gFor(v.f1), 0.14f, &bp1);
            formants_[1].process(y, gFor(v.f2), 0.12f, &bp2);
            formants_[2].process(y, gFor(v.f3), 0.10f, &bp3);
            const float f = (bp1 + 0.6f * bp2 + 0.35f * bp3) * 1.6f;
            y = (1.0f - talk) * y + talk * f;
        }

        // ---- drive -------------------------------------------------------
        y = std::tanh(y * driveGain) * driveNorm;

        // ---- space -------------------------------------------------------
        if (space > 0.001f) {
            const float rin = y * 0.25f;
            float r = 0.0f;
            for (auto& c : combs_) r += c.process(rin, 0.80f, 0.25f);
            for (auto& ap : allpasses_) r = ap.process(r);
            y += space * 0.6f * r;
        }

        // ---- output DC block + safety -----------------------------------
        const float o = y - outX1_ + 0.995f * outY1_;
        outX1_ = y; outY1_ = o;
        out[i] = std::tanh(o * 0.9f);
    }
    envOut_.store(envOutLast, std::memory_order_relaxed);
    if (talkBox) {
        vowelNow_.store(vowelSmooth_, std::memory_order_relaxed);
        openNow_.store(openSmooth_, std::memory_order_relaxed);
    }
}

GuitarSynth::Vowel3 GuitarSynth::vowelAt(float pos) noexcept {
    // Same anchors as audio::Formant (Peterson & Barney-style adult values).
    static constexpr Vowel3 a[5] = {
        { 270.0f, 2300.0f, 3000.0f },   // EE
        { 530.0f, 1840.0f, 2480.0f },   // EH
        { 700.0f, 1220.0f, 2600.0f },   // AH
        { 500.0f, 1000.0f, 2400.0f },   // OH
        { 300.0f,  870.0f, 2240.0f },   // OO
    };
    const float p = std::clamp(pos, 0.0f, 1.0f) * 4.0f;
    const int i = std::min(3, static_cast<int>(p));
    const float t = p - static_cast<float>(i);
    // Interpolate in log frequency so the sweep sounds even.
    auto lg = [t](float x, float y) { return std::exp((1.0f - t) * std::log(x) + t * std::log(y)); };
    return { lg(a[i].f1, a[i + 1].f1), lg(a[i].f2, a[i + 1].f2), lg(a[i].f3, a[i + 1].f3) };
}

} // namespace guitar_dsp::audio
