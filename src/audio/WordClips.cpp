#include "WordClips.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::audio {

TTSClipPtr joinWordClips(const std::vector<TTSClipPtr>& clips,
                         const std::vector<std::string>& labels,
                         double sampleRate,
                         double gapMs) {
    if (clips.empty() || clips.size() != labels.size() || sampleRate <= 0.0) return nullptr;
    auto out = std::make_shared<TTSClip>();
    out->sampleRate = sampleRate;
    const auto pad = static_cast<std::size_t>(0.010 * sampleRate);
    const auto gap = static_cast<std::size_t>(std::max(0.0, gapMs) * 0.001 * sampleRate);

    for (std::size_t w = 0; w < clips.size(); ++w) {
        const auto& c = clips[w];
        if (!c || c->samples.empty() || c->sampleRate <= 0.0) return nullptr;

        // Resample (linear) to the output rate.
        std::vector<float> x;
        if (std::abs(c->sampleRate - sampleRate) < 0.5) {
            x = c->samples;
        } else {
            const double ratio = c->sampleRate / sampleRate;
            const auto n = static_cast<std::size_t>(static_cast<double>(c->samples.size()) / ratio);
            x.resize(n);
            for (std::size_t i = 0; i < n; ++i) {
                const double pos = static_cast<double>(i) * ratio;
                const auto i0 = static_cast<std::size_t>(pos);
                const auto i1 = std::min(i0 + 1, c->samples.size() - 1);
                const float f = static_cast<float>(pos - static_cast<double>(i0));
                x[i] = c->samples[i0] * (1.0f - f) + c->samples[i1] * f;
            }
        }

        // Trim silence below -40 dB of the peak.
        float peak = 0.0f;
        for (float v : x) peak = std::max(peak, std::abs(v));
        if (peak <= 0.0f) return nullptr;
        const float thr = peak * 0.01f;
        std::size_t a = 0, b = x.size();
        while (a < b && std::abs(x[a]) < thr) ++a;
        while (b > a && std::abs(x[b - 1]) < thr) --b;
        a = a > pad ? a - pad : 0;
        b = std::min(x.size(), b + pad);

        WordSegment seg;
        seg.word = labels[w];
        seg.startSample = out->samples.size();
        out->samples.insert(out->samples.end(), x.begin() + static_cast<long>(a), x.begin() + static_cast<long>(b));
        if (w + 1 < clips.size()) out->samples.insert(out->samples.end(), gap, 0.0f);
        seg.endSample = out->samples.size();
        out->words.push_back(std::move(seg));
    }
    std::string name;
    for (const auto& l : labels) name += (name.empty() ? "" : " ") + l;
    out->name = name.substr(0, 32);
    return out;
}

} // namespace guitar_dsp::audio
