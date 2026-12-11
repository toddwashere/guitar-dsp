#pragma once

// Shared bits for the Speak Kit screens (design doc §22): drawing helpers,
// note names, fret positions, take trimming, and Pack -> KeyedPlayer map.

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "PackStore.h"
#include "audio/KeyedPlayer.h"

namespace guitar_dsp::app::kitui {

namespace col {
inline juce::Colour bg()      { return juce::Colour(0xff0e0f12); }
inline juce::Colour surface() { return juce::Colour(0xff17191f); }
inline juce::Colour border()  { return juce::Colour(0xff262a33); }
inline juce::Colour border2() { return juce::Colour(0xff3a3f4a); }
inline juce::Colour text()    { return juce::Colour(0xfff2f3f5); }
inline juce::Colour text2()   { return juce::Colour(0xffc9cdd4); }
inline juce::Colour muted()   { return juce::Colour(0xff9aa0aa); }
inline juce::Colour dim()     { return juce::Colour(0xff6f7682); }
inline juce::Colour blue()    { return juce::Colour(0xff3eafff); }
inline juce::Colour green()   { return juce::Colour(0xff7fe0a0); }
inline juce::Colour red()     { return juce::Colour(0xffff5a4f); }
inline juce::Colour sel()     { return juce::Colour(0xff2a3442); }
}

inline juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

inline void panel(juce::Graphics& g, juce::Rectangle<int> r, float radius, juce::Colour fill, juce::Colour stroke,
                  float strokeW = 1.0f) {
    g.setColour(fill);
    g.fillRoundedRectangle(r.toFloat(), radius);
    if (strokeW > 0.0f) {
        g.setColour(stroke);
        g.drawRoundedRectangle(r.toFloat().reduced(strokeW * 0.5f), radius, strokeW);
    }
}

// Filled (primary) or outlined button.
inline void button(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool primary,
                   bool enabled = true, juce::Colour accent = col::blue()) {
    if (r.isEmpty()) return;
    if (primary) panel(g, r, 12.0f, enabled ? accent : col::border2(), accent, 0.0f);
    else         panel(g, r, 12.0f, col::surface(), col::border2());
    g.setFont(font(primary ? 15.0f : 14.0f, true));
    g.setColour(primary ? col::bg() : (enabled ? col::text() : col::dim()));
    g.drawFittedText(text, r.reduced(6, 0), juce::Justification::centred, 1);
}

inline juce::String noteName(int midi) {
    if (midi < 0) return juce::String::fromUTF8("\xe2\x80\x93");
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return juce::String(names[midi % 12]) + juce::String(midi / 12 - 1);
}

inline juce::String rangeName(int lo, int hi) {
    return lo == hi ? noteName(lo) : noteName(lo) + juce::String::fromUTF8("\xe2\x80\x93") + noteName(hi);
}

inline juce::Colour soundColour(int i) {
    static const juce::uint32 c[8] = {0xff2fd3b5, 0xff3eafff, 0xffff9a3c, 0xffc792ff,
                                      0xfff5c84c, 0xff7fe0a0, 0xffff7a70, 0xff8fa8ff};
    return juce::Colour(c[((i % 8) + 8) % 8]);
}

// Standard tuning, low E first.
inline constexpr int kOpen[6] = {40, 45, 50, 55, 59, 64};
inline const char* stringName(int s) {
    static const char* n[6] = {"low E", "A", "D", "G", "B", "high E"};
    return n[s];
}
inline juce::String ordinal(int n) {
    const int t = n % 100;
    const char* suf = (t >= 11 && t <= 13) ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
    return juce::String(n) + suf;
}
// "low E · 5th fret\nopen A string"
inline juce::String positionsText(int midi, int maxFret = 12) {
    juce::StringArray lines;
    for (int s = 0; s < 6; ++s) {
        const int f = midi - kOpen[s];
        if (f < 0 || f > maxFret) continue;
        lines.add(f == 0 ? juce::String("open ") + stringName(s) + " string"
                         : juce::String(stringName(s)) + juce::String::fromUTF8(" \xc2\xb7 ") + ordinal(f) + " fret");
        if (lines.size() == 2) break;
    }
    return lines.joinIntoString("\n");
}

// Trim a take: drop leading/trailing quiet, normalise to -1 dBFS, short fades.
// Returns empty when there is nothing above the noise.
inline std::vector<float> trimTake(const std::vector<float>& x, double sr) {
    float peak = 0.0f;
    for (float v : x) peak = std::max(peak, std::abs(v));
    if (peak < 0.003f) return {};
    const float startTh = std::max(peak * 0.08f, 0.002f), endTh = std::max(peak * 0.02f, 0.0015f);
    std::size_t a = 0, b = x.size();
    while (a < x.size() && std::abs(x[a]) < startTh) ++a;
    while (b > a && std::abs(x[b - 1]) < endTh) --b;
    const auto pre = static_cast<std::size_t>(0.008 * sr), post = static_cast<std::size_t>(0.06 * sr);
    a = a > pre ? a - pre : 0;
    b = std::min(x.size(), b + post);
    std::vector<float> y(x.begin() + static_cast<std::ptrdiff_t>(a), x.begin() + static_cast<std::ptrdiff_t>(b));
    const float gain = 0.89f / peak;
    const std::size_t fin = std::min(y.size() / 4, static_cast<std::size_t>(0.003 * sr));
    const std::size_t fout = std::min(y.size() / 3, static_cast<std::size_t>(0.03 * sr));
    for (std::size_t i = 0; i < y.size(); ++i) {
        float g = gain;
        if (i < fin) g *= static_cast<float>(i) / static_cast<float>(fin);
        if (i + fout > y.size()) g *= static_cast<float>(y.size() - i) / static_cast<float>(fout);
        y[i] *= g;
    }
    return y;
}

// Linear resample to the engine rate (used for imported files).
inline std::vector<float> resample(const std::vector<float>& x, double from, double to) {
    if (from <= 0.0 || to <= 0.0 || std::abs(from - to) < 1.0 || x.size() < 2) return x;
    const double step = from / to;
    const auto n = static_cast<std::size_t>(static_cast<double>(x.size() - 1) / step);
    std::vector<float> y(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double p = static_cast<double>(i) * step;
        const auto j = static_cast<std::size_t>(p);
        const float f = static_cast<float>(p - static_cast<double>(j));
        y[i] = x[j] + f * (x[std::min(j + 1, x.size() - 1)] - x[j]);
    }
    return y;
}

inline audio::TTSClipPtr toClip(const Pack::KitSound& k) {
    auto c = std::make_shared<audio::TTSClip>();
    c->name = k.name;
    c->sampleRate = k.sampleRate;
    if (k.samples) c->samples = *k.samples;
    return c;
}

inline audio::KeyedPlayer::Map toKeyedMap(const Pack& p) {
    audio::KeyedPlayer::Map m;
    m.unmapped = static_cast<audio::KeyedPlayer::Unmapped>(juce::jlimit(0, 3, p.unmapped));
    m.tone = p.tone;
    m.wah = p.wah;
    m.glide = p.glide;
    m.glideMs = p.glideMs;
    m.legato = p.legato;
    m.followLevel = p.followLevel;
    m.letRing = p.letRing;
    m.sustainHold = p.sustainHold();
    m.releaseMs = p.releaseMs();
    m.oneShot = p.kitType() == "drums";   // drums ring out (D25 follow-up, 2026-12-05)
    if (auto* riff = p.extra.getProperty("riff", {}).getArray())   // riff kits (G26): MIDI notes
        for (const auto& v : *riff)
            if (v.isInt() || v.isDouble()) m.riff.push_back(juce::jlimit(24, 108, static_cast<int>(v)));
    const auto chokes = p.chokeGroups();
    // Zones that share a recording share one clip.
    std::vector<std::pair<const void*, audio::TTSClipPtr>> clips;
    for (const auto& k : p.sounds) {
        if (!k.samples || k.samples->empty()) continue;
        audio::KeyedPlayer::Sound s;
        s.name = k.name;
        auto it = std::find_if(clips.begin(), clips.end(), [&](const auto& c) { return c.first == k.samples.get(); });
        if (it != clips.end()) s.clip = it->second;
        else { s.clip = toClip(k); clips.emplace_back(k.samples.get(), s.clip); }
        s.lo = k.lo; s.hi = std::max(k.lo, k.hi); s.root = k.root;
        s.followPitch = k.followPitch; s.gain = k.gain;
        // The clip keeps the file's sample rate (the player folds the rate
        // difference into playback), so loop frames carry over unscaled.
        // Too short (< 50 ms) or outside the clip: no loop.
        const auto n = static_cast<double>(k.samples->size());
        if (k.hasLoop() && static_cast<double>(k.loopEnd) <= n
            && static_cast<double>(k.loopEnd - k.loopStart) >= 0.05 * k.sampleRate) {
            s.loopStart = static_cast<double>(k.loopStart);
            s.loopEnd = static_cast<double>(k.loopEnd);
        }
        s.gm = k.gm;
        for (std::size_t g = 0; g < chokes.size() && s.gm >= 0; ++g)
            if (std::find(chokes[g].begin(), chokes[g].end(), s.gm) != chokes[g].end()) { s.chokeGroup = static_cast<int>(g); break; }
        m.sounds.push_back(std::move(s));
    }
    return m;
}

inline const char* unmappedLabel(int u) {
    static const char* l[4] = {"Guitar", "Nearest sound", "Nearest, as is", "Silent"};
    return l[juce::jlimit(0, 3, u)];
}
inline const char* unmappedSub(int u) {
    static const char* l[4] = {"your guitar plays through", "stretched to the note", "not stretched", "nothing plays"};
    return l[juce::jlimit(0, 3, u)];
}

} // namespace guitar_dsp::app::kitui
