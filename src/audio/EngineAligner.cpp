#include "EngineAligner.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace guitar_dsp::audio {

std::string EngineAligner::normalise(const std::string& word) {
    std::string out;
    for (unsigned char c : word) {
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
        else if (c == '\'') out += '\'';
        else if (c >= 0x80) out += static_cast<char>(c);   // keep UTF-8 letters as-is
    }
    // Curly apostrophe (U+2019, E2 80 99) -> '
    for (std::size_t p; (p = out.find("\xE2\x80\x99")) != std::string::npos;) out.replace(p, 3, "'");
    return out;
}

std::size_t EngineAligner::quietestPoint(const std::vector<float>& samples, double sampleRate,
                                         std::size_t lo, std::size_t hi) {
    if (samples.empty()) return 0;
    hi = std::min(hi, samples.size());
    if (lo >= hi) return std::min(lo, samples.size() - 1);
    const std::size_t half = std::max<std::size_t>(1, static_cast<std::size_t>(0.0025 * sampleRate));
    // Running sum of squares over [i - half, i + half).
    auto energyAt = [&](std::size_t i) {
        const std::size_t a = i > half ? i - half : 0;
        const std::size_t b = std::min(samples.size(), i + half);
        double e = 0.0;
        for (std::size_t k = a; k < b; ++k) e += static_cast<double>(samples[k]) * samples[k];
        return e / static_cast<double>(std::max<std::size_t>(1, b - a));
    };
    std::size_t best = lo;
    double bestE = energyAt(lo);
    const std::size_t step = std::max<std::size_t>(1, static_cast<std::size_t>(0.0005 * sampleRate));  // 0.5 ms
    for (std::size_t i = lo + step; i < hi; i += step) {
        const double e = energyAt(i);
        if (e < bestE) { bestE = e; best = i; }
    }
    return best;
}

std::vector<WordSegment> EngineAligner::alignWords(const std::vector<float>& samples,
                                                   double sampleRate,
                                                   const std::vector<EngineMark>& marks,
                                                   const std::vector<std::string>& words) {
    if (samples.empty() || words.empty() || sampleRate <= 0.0) return {};
    std::vector<const EngineMark*> wm;
    for (const auto& m : marks)
        if (m.kind == EngineMark::Kind::Word) wm.push_back(&m);
    std::stable_sort(wm.begin(), wm.end(), [](auto* a, auto* b) { return a->sample < b->sample; });
    if (wm.size() < words.size()) return {};

    // Match words to marks in order by text. A mark may be skipped (the
    // engine can report extra tokens), a word may not.
    std::vector<std::size_t> starts;
    std::size_t j = 0;
    for (const auto& w : words) {
        const auto nw = normalise(w);
        bool found = false;
        for (std::size_t k = j; k < wm.size() && k <= j + 2; ++k) {
            if (!nw.empty() && normalise(wm[k]->text) == nw) {
                starts.push_back(std::min(wm[k]->sample, samples.size() - 1));
                j = k + 1;
                found = true;
                break;
            }
        }
        if (!found) { starts.clear(); break; }
    }
    // Same count but some text differs (numbers, abbreviations: "3" vs
    // "three")? Pair them by position if most of them agree.
    if (starts.empty() && wm.size() == words.size()) {
        std::size_t agree = 0;
        for (std::size_t i = 0; i < words.size(); ++i)
            if (normalise(words[i]) == normalise(wm[i]->text)) ++agree;
        if (agree * 2 < words.size()) return {};
        for (auto* m : wm) starts.push_back(std::min(m->sample, samples.size() - 1));
    }
    if (starts.size() != words.size()) return {};

    // Snap each cut (not the first start) to the quietest point nearby,
    // keeping at least 10 ms between cuts.
    const auto win = static_cast<std::size_t>(kSnapWindowMs * 0.001 * sampleRate);
    const auto gap = static_cast<std::size_t>(0.010 * sampleRate);
    for (std::size_t i = 1; i < starts.size(); ++i) {
        const std::size_t prev = starts[i - 1] + gap;
        const std::size_t next = (i + 1 < starts.size() ? starts[i + 1] : samples.size());
        std::size_t lo = starts[i] > win ? starts[i] - win : 0;
        std::size_t hi = starts[i] + win;
        lo = std::max(lo, prev);
        hi = std::min(hi, next > gap ? next - gap : next);
        if (lo < hi) starts[i] = quietestPoint(samples, sampleRate, lo, hi);
        starts[i] = std::max(starts[i], prev);
    }
    if (!starts.empty()) starts[0] = 0;   // keep the breath / attack before the first word

    std::vector<WordSegment> out;
    for (std::size_t i = 0; i < words.size(); ++i) {
        WordSegment s;
        s.word = words[i];
        s.startSample = starts[i];
        s.endSample = i + 1 < starts.size() ? starts[i + 1] : samples.size();
        if (s.endSample <= s.startSample) return {};
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<WordSegment> EngineAligner::splitSyllables(const std::vector<float>& samples,
                                                       double sampleRate,
                                                       const std::vector<WordSegment>& words,
                                                       const std::vector<std::string>& hyphenatedWords) {
    if (words.size() != hyphenatedWords.size()) return {};
    std::vector<WordSegment> out;
    for (std::size_t w = 0; w < words.size(); ++w) {
        const auto& seg = words[w];
        std::vector<std::string> parts;
        {
            std::string cur;
            for (char c : hyphenatedWords[w]) {
                if (c == '-') { if (!cur.empty()) parts.push_back(cur); cur.clear(); }
                else cur += c;
            }
            if (!cur.empty()) parts.push_back(cur);
        }
        if (parts.size() <= 1) { out.push_back(seg); continue; }

        std::size_t totalLetters = 0;
        for (const auto& p : parts) totalLetters += std::max<std::size_t>(1, p.size());
        const double len = static_cast<double>(seg.endSample - seg.startSample);
        std::size_t start = seg.startSample, acc = 0;
        for (std::size_t p = 0; p < parts.size(); ++p) {
            WordSegment s;
            s.word = parts[p];
            s.startSample = start;
            if (p + 1 == parts.size()) {
                s.endSample = seg.endSample;
            } else {
                acc += std::max<std::size_t>(1, parts[p].size());
                const double partLen = len * static_cast<double>(std::max<std::size_t>(1, parts[p].size())) / totalLetters;
                const auto guess = seg.startSample + static_cast<std::size_t>(len * acc / totalLetters);
                const auto reach = static_cast<std::size_t>(0.35 * partLen);
                const std::size_t lo = std::max(start + 1, guess > reach ? guess - reach : 0);
                const std::size_t hi = std::min(seg.endSample - 1, guess + reach);
                s.endSample = lo < hi ? quietestPoint(samples, sampleRate, lo, hi) : guess;
                s.endSample = std::clamp(s.endSample, start + 1, seg.endSample - 1);
            }
            start = s.endSample;
            out.push_back(std::move(s));
        }
    }
    return out;
}

} // namespace guitar_dsp::audio
