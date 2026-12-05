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

namespace {
// Zero-crossing rate over 5 ms at `at`, in crossings per second. Voiced speech
// sits around 200-1000/s, fricatives well above 2500/s.
bool isFricative(const std::vector<float>& x, double sr, std::size_t at) {
    const auto half = static_cast<std::size_t>(0.0025 * sr);
    const std::size_t a = at > half ? at - half : 0;
    const std::size_t b = std::min(x.size(), at + half);
    if (b <= a + 1) return false;
    int crossings = 0;
    double energy = 0.0;
    for (std::size_t k = a + 1; k < b; ++k) {
        if ((x[k] >= 0.0f) != (x[k - 1] >= 0.0f)) ++crossings;
        energy += static_cast<double>(x[k]) * x[k];
    }
    if (energy / static_cast<double>(b - a) < 1e-8) return false;   // silence, not noise
    return crossings / (static_cast<double>(b - a) / sr) > 2500.0;
}

// Mean square over 5 ms centred at `at`.
double energyAt(const std::vector<float>& x, double sr, std::size_t at) {
    const auto half = std::max<std::size_t>(1, static_cast<std::size_t>(0.0025 * sr));
    const std::size_t a = at > half ? at - half : 0;
    const std::size_t b = std::min(x.size(), at + half);
    double e = 0.0;
    for (std::size_t k = a; k < b; ++k) e += static_cast<double>(x[k]) * x[k];
    return e / static_cast<double>(std::max<std::size_t>(1, b - a));
}
} // namespace

void EngineAligner::snapStarts(const std::vector<float>& samples, double sampleRate,
                               std::vector<std::size_t>& starts) {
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
        // A mark inside fricative noise ("s", "th", "f": many zero crossings)
        // is at or just after the word's first sound. The quietest spot near
        // it is usually the stop closure after the "s" ("s|t") or inside the
        // word before, so instead cut where the noise begins.
        if (isFricative(samples, sampleRate, starts[i])) {
            const auto ms = std::max<std::size_t>(1, static_cast<std::size_t>(0.001 * sampleRate));
            std::size_t p = starts[i];
            while (p >= lo + ms && isFricative(samples, sampleRate, p - ms)) p -= ms;
            starts[i] = std::max(p, prev);
            continue;
        }
        hi = std::min(hi, next > gap ? next - gap : next);
        // Move only to a real dip (>= 6 dB quieter than at the mark). In
        // connected speech with no dip, the engine's position is the better
        // guess; a "slightly quieter" spot 20 ms away is just noise.
        if (lo < hi) {
            const std::size_t q = quietestPoint(samples, sampleRate, lo, hi);
            if (energyAt(samples, sampleRate, q) < 0.25 * energyAt(samples, sampleRate, starts[i]))
                starts[i] = q;
        }
        starts[i] = std::max(starts[i], prev);
    }
    if (!starts.empty()) starts[0] = 0;   // keep the breath / attack before the first word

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

    snapStarts(samples, sampleRate, starts);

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

        std::vector<double> weights;
        for (const auto& p : parts) weights.push_back(static_cast<double>(std::max<std::size_t>(1, p.size())));
        for (auto& piece : splitWord(samples, sampleRate, seg, parts, weights)) out.push_back(std::move(piece));
    }
    return out;
}

std::vector<WordSegment> EngineAligner::slicesFromMarks(const std::vector<float>& samples,
                                                        double sampleRate,
                                                        const std::vector<EngineMark>& marks) {
    if (samples.empty() || sampleRate <= 0.0) return {};
    std::vector<const EngineMark*> wm;
    for (const auto& m : marks)
        if (m.kind == EngineMark::Kind::Word && !normalise(m.text).empty()) wm.push_back(&m);
    if (wm.empty()) return {};
    std::stable_sort(wm.begin(), wm.end(), [](auto* a, auto* b) { return a->sample < b->sample; });
    std::vector<std::size_t> starts;
    for (auto* m : wm) starts.push_back(std::min(m->sample, samples.size() - 1));
    snapStarts(samples, sampleRate, starts);
    std::vector<WordSegment> out;
    for (std::size_t i = 0; i < wm.size(); ++i) {
        WordSegment s;
        s.word = wm[i]->text;
        s.startSample = starts[i];
        s.endSample = i + 1 < starts.size() ? starts[i + 1] : samples.size();
        if (s.endSample <= s.startSample) return {};
        out.push_back(std::move(s));
    }
    return out;
}

bool EngineAligner::marksMatchWords(const std::vector<WordSegment>& slices,
                                    const std::vector<std::string>& words,
                                    std::string* why) {
    if (slices.size() != words.size()) {
        if (why) *why = std::to_string(slices.size()) + " engine words for " + std::to_string(words.size()) + " typed words";
        return false;
    }
    for (std::size_t i = 0; i < words.size(); ++i)
        if (normalise(slices[i].word) != normalise(words[i])) {
            if (why) *why = "word " + std::to_string(i + 1) + ": engine \"" + slices[i].word + "\" vs typed \"" + words[i] + "\"";
            return false;
        }
    return true;
}

std::vector<WordSegment> EngineAligner::splitWord(const std::vector<float>& samples,
                                                  double sampleRate,
                                                  const WordSegment& seg,
                                                  const std::vector<std::string>& labels,
                                                  const std::vector<double>& weights) {
    if (labels.size() <= 1 || labels.size() != weights.size() || seg.endSample <= seg.startSample
        || seg.endSample > samples.size())
        return {seg};
    double total = 0.0;
    for (double w : weights) total += std::max(1e-6, w);
    const double len = static_cast<double>(seg.endSample - seg.startSample);
    // Every part needs room (>= 15 ms) or the word stays whole.
    if (len < static_cast<double>(labels.size()) * 0.015 * sampleRate) return {seg};
    const auto minPart = static_cast<std::size_t>(0.040 * sampleRate);
    std::vector<WordSegment> out;
    std::size_t start = seg.startSample;
    double acc = 0.0;
    for (std::size_t p = 0; p < labels.size(); ++p) {
        WordSegment s;
        s.word = labels[p];
        s.startSample = start;
        if (p + 1 == labels.size()) {
            s.endSample = seg.endSample;
        } else {
            const double w = std::max(1e-6, weights[p]);
            const double wNext = std::max(1e-6, weights[p + 1]);
            acc += w;
            const auto guess = seg.startSample + static_cast<std::size_t>(len * acc / total);
            // Search only +-35 % of the smaller neighbouring part, so the cut
            // can't run into a word's fading tail (the quietest spot there).
            const auto reach = static_cast<std::size_t>(0.35 * len * std::min(w, wNext) / total);
            const std::size_t lo = std::max(start + minPart, guess > reach ? guess - reach : 0);
            const std::size_t hi = std::min(seg.endSample > minPart ? seg.endSample - minPart : 0, guess + reach);
            s.endSample = lo < hi ? quietestPoint(samples, sampleRate, lo, hi) : guess;
        }
        if (s.endSample < s.startSample + minPart || s.endSample > seg.endSample) return {seg};
        start = s.endSample;
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<std::string> EngineAligner::splitLabel(const std::string& word, int n,
                                                 const std::vector<double>& weights) {
    if (n <= 1) return {word};
    // Letters only (ASCII); anything else (punctuation) rides along at the ends.
    auto isLetter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; };
    std::size_t a = 0, b = word.size();
    while (a < b && !isLetter(word[a])) ++a;
    while (b > a && !isLetter(word[b - 1])) --b;
    const std::string core = word.substr(a, b - a);
    for (char c : core) if (!isLetter(c) && c != '\'') return {};
    auto isVowel = [&](std::size_t i) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(core[i])));
        if (c == 'y') return i > 0;   // "yes": consonant; "gently": vowel
        return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
    };
    // Vowel groups [begin, end).
    std::vector<std::pair<std::size_t, std::size_t>> groups;
    for (std::size_t i = 0; i < core.size();) {
        if (!isVowel(i)) { ++i; continue; }
        std::size_t j = i;
        while (j < core.size() && isVowel(j)) ++j;
        groups.push_back({i, j});
        i = j;
    }
    // Silent final "e" ("sentence", "gentle" keeps its "le").
    if (groups.size() > 1) {
        const auto& last = groups.back();
        const std::size_t L = core.size();
        if (last.first == L - 1 && std::tolower(static_cast<unsigned char>(core[L - 1])) == 'e'
            && !(L >= 3 && std::tolower(static_cast<unsigned char>(core[L - 2])) == 'l'
                 && !isVowel(L - 3)))
            groups.pop_back();
    }
    if (static_cast<int>(groups.size()) < n) return {};
    // Candidate cut between each pair of vowel groups: one consonant goes to
    // the next syllable (ba-by), a cluster splits after its first letter (sen-tence).
    std::vector<std::size_t> cand;
    for (std::size_t g = 0; g + 1 < groups.size(); ++g) {
        const std::size_t c0 = groups[g].second, c1 = groups[g + 1].first;
        cand.push_back(c1 - c0 <= 1 ? c0 : c0 + 1);
    }
    // Choose n-1 of them nearest the target split (weights, else even), in order.
    const bool useWeights = static_cast<int>(weights.size()) == n;
    double wTotal = 0.0;
    if (useWeights) for (double w : weights) wTotal += std::max(1e-6, w);
    std::vector<std::size_t> cuts;
    std::size_t from = 0;
    double wAcc = 0.0;
    for (int k = 1; k < n; ++k) {
        if (useWeights) wAcc += std::max(1e-6, weights[static_cast<std::size_t>(k - 1)]);
        const double target = useWeights ? static_cast<double>(core.size()) * wAcc / wTotal
                                         : static_cast<double>(core.size()) * k / n;
        const std::size_t last = cand.size() - static_cast<std::size_t>(n - k);   // leave room for the rest
        std::size_t best = from;
        for (std::size_t c = from; c <= last; ++c)
            if (std::abs(static_cast<double>(cand[c]) - target) < std::abs(static_cast<double>(cand[best]) - target))
                best = c;
        cuts.push_back(cand[best]);
        from = best + 1;
    }
    std::vector<std::string> out;
    std::size_t prev = 0;
    for (std::size_t c : cuts) { out.push_back(core.substr(prev, c - prev)); prev = c; }
    out.push_back(core.substr(prev));
    for (const auto& part : out) if (part.empty()) return {};
    out.front() = word.substr(0, a) + out.front();
    out.back() += word.substr(b);
    return out;
}

} // namespace guitar_dsp::audio
