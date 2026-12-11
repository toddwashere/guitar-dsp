#include "EditSlicesView.h"
#include "TapGuard.h"

#include "audio/Syllabifier.h"
#include "audio/V1BoundaryEdits.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::app {

namespace {
const juce::Colour kBg(0xff0e0f12), kSurface(0xff17191f), kBorder(0xff262a33), kBorder2(0xff3a3f4a),
    kText(0xfff2f3f5), kText2(0xffc9cdd4), kMuted(0xff9aa0aa), kDim(0xff6f7682), kAccent(0xff3eafff),
    kGreen(0xff7fe0a0);

juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

void panel(juce::Graphics& g, juce::Rectangle<int> r, float radius, juce::Colour fill, juce::Colour stroke) {
    g.setColour(fill); g.fillRoundedRectangle(r.toFloat(), radius);
    g.setColour(stroke); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), radius, 1.0f);
}

void button(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool primary, bool enabled = true) {
    if (r.isEmpty()) return;
    panel(g, r, 12.0f, primary ? kAccent : kSurface, primary ? kAccent : juce::Colour(0xff2e323b));
    g.setFont(font(14.0f, primary));
    g.setColour(!enabled ? kDim : primary ? kBg : kText);
    g.drawText(text, r, juce::Justification::centred, true);
}

// "everybody", 4 -> ev / ery / bod / y (labels only)
std::vector<juce::String> splitWord(const juce::String& word, int n) {
    std::vector<juce::String> out;
    if (n <= 1 || word.length() <= 1) { out.push_back(word); return out; }
    const int per = std::max(1, word.length() / n);
    for (int i = 0; i < n; ++i)
        out.push_back(i == n - 1 ? word.substring(i * per) : word.substring(i * per, (i + 1) * per));
    return out;
}

int vowelGroups(const juce::String& w) {
    int n = 0; bool prev = false;
    for (auto ch : w) { const bool v = juce::String("aeiouyAEIOUY").containsChar(ch); if (v && !prev) ++n; prev = v; }
    return std::max(1, n);
}
} // namespace

EditSlicesView::EditSlicesView(PluginProcessor& p, std::function<void()> onClose)
    : processor_(p), onClose_(std::move(onClose)) {
    setOpaque(true);
    setWantsKeyboardFocus(true);
}

bool EditSlicesView::open(const juce::String& title, std::vector<std::string> sceneWords) {
    auto src = processor_.lastPhonemeClip();
    v2_ = true;
    if (!src || src->sylsV2.size() < 2) { src = processor_.lastV1Clip(); v2_ = false; }
    if (!src || src->samples.empty()) return false;
    if (!v2_ && src->syllables.size() < 2 && src->words.size() >= 2) {
        auto c = std::make_shared<audio::TTSClip>(*src);
        c->syllables = c->words;   // edit word cuts
        src = c;
    }
    if ((v2_ ? src->sylsV2.size() : src->syllables.size()) < 2) return false;
    clip_ = std::make_shared<audio::TTSClip>(*src);
    words_ = std::move(sceneWords);
    title_ = title;
    sel_ = 1; zoomSec_ = 0.3f; chipScroll_ = 0;
    repaint();
    return true;
}

std::vector<EditSlicesView::Seg> EditSlicesView::segs() const {
    std::vector<Seg> out;
    if (!clip_) return out;
    if (v2_) {
        for (const auto& s : clip_->sylsV2) out.push_back({s.startSample, s.endSample, {}});
        // Labels: the clip's word map if it has one, else the scene's words.
        std::size_t si = 0;
        if (!clip_->words.empty()) {
            for (const auto& w : clip_->words) {
                std::vector<std::size_t> idx;
                for (std::size_t i = 0; i < out.size(); ++i)
                    if (out[i].a >= w.startSample && out[i].a < w.endSample) idx.push_back(i);
                const auto parts = splitWord(juce::String(w.word), static_cast<int>(idx.size()));
                for (std::size_t k = 0; k < idx.size() && k < parts.size(); ++k) out[idx[k]].label = parts[k];
            }
        } else {
            for (const auto& w : words_) {
                const juce::String word(w);
                for (const auto& part : splitWord(word, vowelGroups(word))) if (si < out.size()) out[si++].label = part;
            }
        }
    } else {
        for (const auto& s : clip_->syllables) out.push_back({s.startSample, s.endSample, juce::String(s.word)});
    }
    for (std::size_t i = 0; i < out.size(); ++i)
        if (out[i].label.isEmpty()) out[i].label = juce::String(static_cast<int>(i) + 1);
    return out;
}

int EditSlicesView::numCuts() const {
    if (!clip_) return 0;
    return static_cast<int>(v2_ ? clip_->sylsV2.size() : clip_->syllables.size()) - 1;
}

std::size_t EditSlicesView::cutSample(int k) const {
    return v2_ ? clip_->sylsV2[static_cast<std::size_t>(k)].startSample
               : clip_->syllables[static_cast<std::size_t>(k)].startSample;
}

void EditSlicesView::moveCut(int k, std::size_t to) {
    if (k < 1 || k > numCuts()) return;
    if (v2_) audio::moveBoundary(clip_->sylsV2, static_cast<std::size_t>(k), to, clip_->samples, clip_->sampleRate);
    else     audio::moveBoundaryV1(clip_->syllables, static_cast<std::size_t>(k), to);
    repaint();
}

void EditSlicesView::addCut() {
    // Split the slice after the selected cut at its quietest point.
    const auto s = segs();
    const int slice = std::min(sel_, static_cast<int>(s.size()) - 1);
    const auto& seg = s[static_cast<std::size_t>(slice)];
    const std::size_t win = static_cast<std::size_t>(clip_->sampleRate * 0.01);
    std::size_t best = (seg.a + seg.b) / 2; float bestE = 1e9f;
    for (std::size_t x = seg.a + win * 3; x + win * 3 < seg.b; x += win / 2) {
        float e = 0.0f;
        for (std::size_t j = x; j < x + win && j < clip_->samples.size(); ++j) e += clip_->samples[j] * clip_->samples[j];
        if (e < bestE) { bestE = e; best = x + win / 2; }
    }
    const bool ok = v2_ ? audio::addBoundary(clip_->sylsV2, best, clip_->samples, clip_->sampleRate)
                        : audio::addBoundaryV1(clip_->syllables, best);
    if (ok) select(slice + 1);
    repaint();
}

void EditSlicesView::removeCut() {
    if (numCuts() < 1) return;
    const bool ok = v2_ ? audio::removeBoundary(clip_->sylsV2, static_cast<std::size_t>(sel_), clip_->samples, clip_->sampleRate)
                        : audio::removeBoundaryV1(clip_->syllables, static_cast<std::size_t>(sel_));
    if (ok) select(std::min(sel_, numCuts()));
    repaint();
}

void EditSlicesView::autoSlice() {
    if (v2_) audio::snapBoundariesToEnergyValleys(clip_->sylsV2, clip_->samples, clip_->sampleRate);
    else     audio::snapBoundariesToEnergyValleysV1(clip_->syllables, clip_->samples, clip_->sampleRate);
    repaint();
}

void EditSlicesView::hear(bool after) {
    const auto s = segs();
    const int idx = after ? sel_ : sel_ - 1;
    if (idx < 0 || idx >= static_cast<int>(s.size())) return;
    processor_.previewSamples(clip_, s[static_cast<std::size_t>(idx)].a, s[static_cast<std::size_t>(idx)].b);
}

void EditSlicesView::select(int k) {
    sel_ = juce::jlimit(1, std::max(1, numCuts()), k);
    repaint();
}

std::vector<std::size_t> EditSlicesView::soundStarts(std::size_t from, std::size_t to) const {
    // 5 ms energy frames; a start = level rising > 8 dB over the previous 20 ms.
    std::vector<std::size_t> out;
    const std::size_t hop = std::max<std::size_t>(1, static_cast<std::size_t>(clip_->sampleRate * 0.005));
    std::vector<float> db;
    for (std::size_t x = from; x + hop <= to && x + hop <= clip_->samples.size(); x += hop) {
        float e = 1e-9f;
        for (std::size_t j = x; j < x + hop; ++j) e += clip_->samples[j] * clip_->samples[j];
        db.push_back(10.0f * std::log10(e / static_cast<float>(hop)));
    }
    for (std::size_t i = 4; i < db.size(); ++i) {
        const float before = *std::min_element(db.begin() + static_cast<std::ptrdiff_t>(i - 4), db.begin() + static_cast<std::ptrdiff_t>(i));
        if (db[i] - before > 8.0f && db[i] > -50.0f && (out.empty() || from + i * hop - out.back() > hop * 8))
            out.push_back(from + (i - 1) * hop);
    }
    return out;
}

std::size_t EditSlicesView::snapped(std::size_t s) const {
    if (!snap_ || juce::ModifierKeys::currentModifiers.isAltDown()) return s;
    const auto range = static_cast<std::size_t>(clip_->sampleRate * 0.02);
    const auto from = s > range * 3 ? s - range * 3 : 0;
    std::size_t best = s, bestD = range + 1;
    for (auto c : soundStarts(from, s + range * 3)) {
        const auto d = c > s ? c - s : s - c;
        if (d < bestD) { bestD = d; best = c; }
    }
    return best;
}

void EditSlicesView::close(bool keep) {
    if (keep && clip_) {
        if (v2_) processor_.installEditedPhonemeClip(clip_);
        else     processor_.installEditedV1Clip(clip_);
    }
    if (onClose_) onClose_();
}

// ---------------------------------------------------------------------------
void EditSlicesView::resized() {
    auto r = getLocalBounds().reduced(16, 8);
    const int cw = std::min(r.getWidth(), 640);
    r = r.withSizeKeepingCentre(cw, r.getHeight());
    top_ = r.removeFromTop(44);
    cancel_ = top_.withWidth(80);
    done_ = top_.withTrimmedLeft(top_.getWidth() - 80);
    r.removeFromTop(8);
    info_ = r.removeFromTop(40);
    zoomIn_ = info_.removeFromRight(40).withSizeKeepingCentre(40, 40);
    info_.removeFromRight(6);
    zoomOut_ = info_.removeFromRight(40).withSizeKeepingCentre(40, 40);
    r.removeFromTop(10);
    overview_ = r.removeFromTop(34);
    r.removeFromTop(10);
    chips_ = r.removeFromTop(38);
    r.removeFromTop(10);
    zoom_ = r.removeFromTop(std::min(220, std::max(140, r.getHeight() - 330)));
    r.removeFromTop(12);
    auto row = r.removeFromTop(48);
    prev_ = row.removeFromLeft(48); row.removeFromLeft(8);
    next_ = row.removeFromRight(48); row.removeFromRight(8);
    hearL_ = row.removeFromLeft((row.getWidth() - 8) / 2); row.removeFromLeft(8);
    hearR_ = row;
    r.removeFromTop(8);
    row = r.removeFromTop(48);
    add_ = row.removeFromLeft((row.getWidth() - 8) / 2); row.removeFromLeft(8);
    remove_ = row;
    autoCard_ = r.removeFromBottom(108);
    auto c = autoCard_.reduced(14, 12);
    snapBox_ = c.removeFromTop(36);
    c.removeFromTop(8);
    autoBtn_ = c.removeFromTop(44);
}

void EditSlicesView::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    g.setFont(font(16.0f)); g.setColour(kText2);
    g.drawText("Cancel", cancel_, juce::Justification::centredLeft);
    g.setFont(font(16.0f, true)); g.setColour(kAccent);
    g.drawText("Done", done_, juce::Justification::centredRight);
    g.setFont(font(17.0f, true)); g.setColour(kText);
    g.drawText("Edit slices", top_, juce::Justification::centred);
    if (!clip_) return;

    const auto s = segs();
    const double sr = clip_->sampleRate;
    const auto total = static_cast<double>(clip_->samples.size());

    // Info row.
    g.setFont(font(15.0f, true)); g.setColour(kText);
    g.drawText(title_, info_.removeFromTop(20), juce::Justification::centredLeft, true);
    g.setFont(font(12.0f)); g.setColour(kMuted);
    g.drawText(juce::String(static_cast<int>(s.size())) + juce::String::fromUTF8(" slices  \xc2\xb7  ") + juce::String(total / sr, 1) + " s",
               info_, juce::Justification::centredLeft);
    button(g, zoomOut_, "-", false); button(g, zoomIn_, "+", false);

    // Overview: whole phrase.
    {
        float peak = 1e-4f; for (float v : clip_->samples) peak = std::max(peak, std::abs(v));
        const int bars = overview_.getWidth() / 2;
        const auto per = static_cast<std::size_t>(std::max(1.0, total / bars));
        for (int b = 0; b < bars; ++b) {
            float m = 0.0f;
            for (std::size_t k = 0; k < per; ++k) { const auto i = static_cast<std::size_t>(b) * per + k; if (i < clip_->samples.size()) m = std::max(m, std::abs(clip_->samples[i])); }
            const auto x = static_cast<std::size_t>(b) * per;
            const bool nearSel = sel_ >= 1 && sel_ < static_cast<int>(s.size())
                && x >= s[static_cast<std::size_t>(sel_ - 1)].a && x < s[static_cast<std::size_t>(sel_)].b;
            g.setColour(nearSel ? kAccent : juce::Colour(0xff5a6272));
            const float h = std::max(1.5f, m / peak * static_cast<float>(overview_.getHeight()) * 0.9f);
            g.fillRect(static_cast<float>(overview_.getX() + b * 2), static_cast<float>(overview_.getCentreY()) - h * 0.5f, 1.4f, h);
        }
        for (int k = 1; k <= numCuts(); ++k) {
            const float x = static_cast<float>(overview_.getX()) + static_cast<float>(cutSample(k) / total) * static_cast<float>(overview_.getWidth());
            g.setColour(k == sel_ ? kText : juce::Colour(0xff4a5060));
            g.drawLine(x, static_cast<float>(overview_.getY()), x, static_cast<float>(overview_.getBottom()), k == sel_ ? 2.0f : 1.0f);
        }
    }

    // Chips with cuts between them; scrolled so the selected cut is visible.
    {
        chipHits_.clear();
        g.saveState();
        g.reduceClipRegion(chips_);
        std::vector<int> widths;
        for (const auto& seg : s) widths.push_back(juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(15.0f), seg.label)) + 24);
        int selX = 0, x = 0;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (i > 0) { if (static_cast<int>(i) == sel_) selX = x; x += 22; }
            x += widths[i];
        }
        const int scroll = juce::jlimit(0, std::max(0, x - chips_.getWidth()), selX - chips_.getWidth() / 2);
        x = chips_.getX() - scroll;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (i > 0) {
                auto cut = juce::Rectangle<int>(x, chips_.getY(), 22, chips_.getHeight());
                const bool on = static_cast<int>(i) == sel_;
                g.setColour(on ? kAccent : juce::Colour(0xff4a5060));
                g.fillRoundedRectangle(cut.withSizeKeepingCentre(on ? 4 : 2, on ? 28 : 20).toFloat(), 2.0f);
                chipHits_.push_back({cut, static_cast<int>(i)});
                x += 22;
            }
            auto chip = juce::Rectangle<int>(x, chips_.getY() + 1, widths[i], chips_.getHeight() - 2);
            const bool hi = static_cast<int>(i) == sel_ - 1 || static_cast<int>(i) == sel_;
            panel(g, chip, 10.0f, hi ? juce::Colour(0xff14222f) : kSurface, hi ? kAccent : juce::Colour(0xff2e323b));
            g.setFont(font(15.0f, hi)); g.setColour(hi ? kText : kText2);
            g.drawText(s[i].label, chip, juce::Justification::centred);
            chipHits_.push_back({chip, -static_cast<int>(i) - 1});
            x += widths[i];
        }
        g.restoreState();
    }

    // Zoom view around the selected cut (fixed in the middle).
    {
        panel(g, zoom_, 16.0f, kSurface, kBorder);
        auto z = zoom_.reduced(1);
        const auto cut = static_cast<double>(cutSample(sel_));
        const double half = zoomSec_ * sr;
        const double spp = 2.0 * half / z.getWidth();          // samples per pixel
        const double start = cut - half;
        g.saveState(); g.reduceClipRegion(z);
        g.setColour(juce::Colour(0xff151c26)); g.fillRect(z.withWidth(z.getWidth() / 2));
        g.setColour(juce::Colour(0xff18161f)); g.fillRect(z.withTrimmedLeft(z.getWidth() / 2));
        float peak = 1e-4f;
        for (int px = 0; px < z.getWidth(); ++px) {
            const auto a = static_cast<long>(start + px * spp);
            for (long i = std::max(0L, a); i < a + static_cast<long>(spp) && i < static_cast<long>(clip_->samples.size()); ++i)
                peak = std::max(peak, std::abs(clip_->samples[static_cast<std::size_t>(i)]));
        }
        const float waveH = static_cast<float>(z.getHeight() - 40);
        const float mid = static_cast<float>(z.getY() + 28) + waveH * 0.5f;
        for (int px = 0; px < z.getWidth(); px += 3) {
            const auto a = static_cast<long>(start + px * spp);
            float m = 0.0f;
            for (long i = std::max(0L, a); i < a + static_cast<long>(spp * 3) && i < static_cast<long>(clip_->samples.size()); ++i)
                m = std::max(m, std::abs(clip_->samples[static_cast<std::size_t>(i)]));
            const float h = std::max(2.0f, m / peak * waveH * 0.95f);
            g.setColour(px < z.getWidth() / 2 ? juce::Colour(0xff5fa8e0) : kText2);
            g.fillRoundedRectangle(static_cast<float>(z.getX() + px), mid - h * 0.5f, 2.0f, h, 1.0f);
        }
        // Other cuts in view.
        for (int k = 1; k <= numCuts(); ++k) {
            if (k == sel_) continue;
            const double px = (static_cast<double>(cutSample(k)) - start) / spp;
            if (px < 0 || px > z.getWidth()) continue;
            g.setColour(juce::Colour(0xff4a5060));
            g.drawVerticalLine(z.getX() + static_cast<int>(px), static_cast<float>(z.getY() + 28), static_cast<float>(z.getY() + 28) + waveH);
        }
        // Sound starts (snap targets).
        for (auto c : soundStarts(static_cast<std::size_t>(std::max(0.0, start)), static_cast<std::size_t>(std::max(0.0, cut + half)))) {
            const float px = static_cast<float>(z.getX()) + static_cast<float>((static_cast<double>(c) - start) / spp);
            juce::Path t; t.addTriangle(px - 5, static_cast<float>(z.getBottom() - 4), px + 5, static_cast<float>(z.getBottom() - 4), px, static_cast<float>(z.getBottom() - 12));
            g.setColour(kGreen); g.fillPath(t);
        }
        // The cut.
        const float cx = static_cast<float>(z.getCentreX());
        g.setColour(kText); g.drawLine(cx, static_cast<float>(z.getY()) + 26.0f, cx, static_cast<float>(z.getBottom()) - 14.0f, 2.5f);
        const juce::String lbl = (sel_ - 1 < static_cast<int>(s.size()) ? s[static_cast<std::size_t>(sel_ - 1)].label : "")
                               + "  |  " + (sel_ < static_cast<int>(s.size()) ? s[static_cast<std::size_t>(sel_)].label : "");
        const int lw = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(12.0f, true), lbl)) + 20;
        auto pill = juce::Rectangle<float>(cx - static_cast<float>(lw) * 0.5f, static_cast<float>(z.getY()) + 4.0f, static_cast<float>(lw), 22.0f);
        g.fillRoundedRectangle(pill, 11.0f);
        g.setColour(kBg); g.setFont(font(12.0f, true)); g.drawText(lbl, pill.toNearestInt(), juce::Justification::centred);
        g.setColour(kMuted); g.setFont(font(12.0f));
        g.drawText(juce::String(cut / sr, 3) + juce::String::fromUTF8(" s  \xc2\xb7  drag the wave to move the cut"),
                   z.removeFromBottom(14).translated(0, -1), juce::Justification::centred);
        g.restoreState();
    }

    button(g, prev_, "<", false, sel_ > 1);
    button(g, next_, ">", false, sel_ < numCuts());
    button(g, hearL_, "Hear " + (sel_ - 1 < static_cast<int>(s.size()) ? s[static_cast<std::size_t>(sel_ - 1)].label : juce::String()), false);
    button(g, hearR_, "Hear " + (sel_ < static_cast<int>(s.size()) ? s[static_cast<std::size_t>(sel_)].label : juce::String()), true);
    button(g, add_, "Add cut", false);
    button(g, remove_, "Remove cut", false, numCuts() > 1);

    panel(g, autoCard_, 16.0f, kSurface, kBorder);
    {
        auto b = snapBox_;
        g.setFont(font(14.0f)); g.setColour(kText);
        g.drawText("Snap cuts to sound starts", b, juce::Justification::centredLeft);
        auto box = b.removeFromRight(22).withSizeKeepingCentre(22, 22).toFloat();
        if (snap_) { g.setColour(kAccent); g.fillRoundedRectangle(box, 5.0f);
            juce::Path t; t.startNewSubPath(box.getX() + 5, box.getCentreY()); t.lineTo(box.getX() + 9, box.getBottom() - 6); t.lineTo(box.getRight() - 5, box.getY() + 6);
            g.setColour(kBg); g.strokePath(t, juce::PathStrokeType(2.2f)); }
        else { g.setColour(kBorder2); g.drawRoundedRectangle(box, 5.0f, 1.5f); }
    }
    panel(g, autoBtn_, 12.0f, kSurface, kAccent);
    g.setFont(font(14.0f, true)); g.setColour(kAccent);
    g.drawText("Auto-slice: move every cut to the quietest point", autoBtn_, juce::Justification::centred, true);
}

// ---------------------------------------------------------------------------
// Presses only start the cut drag; every button acts on release (G26).
void EditSlicesView::mouseDown(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    grabKeyboardFocus();
    dragging_ = false;
    if (clip_ && zoom_.contains(p)) { dragging_ = true; dragStartX_ = static_cast<float>(p.x); dragStartSample_ = cutSample(sel_); }
}

void EditSlicesView::tap_(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    if (cancel_.contains(p)) { close(false); return; }
    if (done_.contains(p))   { close(true);  return; }
    if (!clip_) return;
    if (zoomIn_.contains(p))  { zoomSec_ = std::max(0.05f, zoomSec_ * 0.6f); repaint(); return; }
    if (zoomOut_.contains(p)) { zoomSec_ = std::min(3.0f, zoomSec_ / 0.6f); repaint(); return; }
    if (overview_.contains(p)) {
        const auto at = static_cast<double>(p.x - overview_.getX()) / overview_.getWidth() * static_cast<double>(clip_->samples.size());
        int best = 1; double bestD = 1e18;
        for (int k = 1; k <= numCuts(); ++k) { const double d = std::abs(static_cast<double>(cutSample(k)) - at); if (d < bestD) { bestD = d; best = k; } }
        select(best); return;
    }
    if (chips_.contains(p)) {
        for (const auto& [r, k] : chipHits_)
            if (r.contains(p)) {
                if (k > 0) select(k);
                else { const int slice = -k - 1; processor_.previewSamples(clip_, segs()[static_cast<std::size_t>(slice)].a, segs()[static_cast<std::size_t>(slice)].b); }
                return;
            }
        return;
    }
    if (prev_.contains(p))   { select(sel_ - 1); return; }
    if (next_.contains(p))   { select(sel_ + 1); return; }
    if (hearL_.contains(p))  { hear(false); return; }
    if (hearR_.contains(p))  { hear(true); return; }
    if (add_.contains(p))    { addCut(); return; }
    if (remove_.contains(p)) { removeCut(); return; }
    if (snapBox_.contains(p)) { snap_ = !snap_; repaint(); return; }
    if (autoBtn_.contains(p)) { autoSlice(); return; }
}

void EditSlicesView::mouseDrag(const juce::MouseEvent& e) {
    if (!dragging_ || !clip_) return;
    // The audio slides under the fixed cut: dragging right moves the cut earlier.
    const double spp = 2.0 * zoomSec_ * clip_->sampleRate / std::max(1, zoom_.getWidth());
    const double to = static_cast<double>(dragStartSample_) - (e.position.x - dragStartX_) * spp;
    moveCut(sel_, static_cast<std::size_t>(std::max(0.0, to)));
}

void EditSlicesView::mouseUp(const juce::MouseEvent& e) {
    if (!dragging_) { if (tap::isTap(e)) tap_(tap::atPress(e)); return; }
    dragging_ = false;
    moveCut(sel_, snapped(cutSample(sel_)));
    hear(true);   // play the slice after the cut on release
}

void EditSlicesView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (!clip_ || !zoom_.contains(e.getPosition())) return;
    // Trackpad: horizontal scroll nudges the cut, vertical zooms.
    if (std::abs(w.deltaX) > std::abs(w.deltaY)) {
        const double spp = 2.0 * zoomSec_ * clip_->sampleRate / std::max(1, zoom_.getWidth());
        const double to = static_cast<double>(cutSample(sel_)) - w.deltaX * 120.0 * spp;
        moveCut(sel_, static_cast<std::size_t>(std::max(0.0, to)));
    } else {
        zoomSec_ = juce::jlimit(0.05f, 3.0f, zoomSec_ * (w.deltaY > 0 ? 0.85f : 1.0f / 0.85f));
        repaint();
    }
}

void EditSlicesView::mouseMagnify(const juce::MouseEvent&, float scale) {
    zoomSec_ = juce::jlimit(0.05f, 3.0f, zoomSec_ / std::max(0.2f, scale));
    repaint();
}

bool EditSlicesView::keyPressed(const juce::KeyPress& k) {
    if (!clip_) return false;
    const auto mods = k.getModifiers();
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
        const int dir = code == juce::KeyPress::leftKey ? -1 : 1;
        if (mods.isShiftDown()) {
            const double ms = mods.isAltDown() ? 1.0 : 5.0;
            const double to = static_cast<double>(cutSample(sel_)) + dir * ms * 0.001 * clip_->sampleRate;
            moveCut(sel_, static_cast<std::size_t>(std::max(0.0, to)));
        } else {
            select(sel_ + dir);
        }
        return true;
    }
    if (code == juce::KeyPress::spaceKey) { hear(true); return true; }
    if (code == juce::KeyPress::returnKey) { addCut(); return true; }
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) { removeCut(); return true; }
    if (code == juce::KeyPress::escapeKey) { close(false); return true; }
    return false;
}

} // namespace guitar_dsp::app
