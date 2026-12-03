#include "UiRate.h"
#include "WaveformView.h"

#include "PluginProcessor.h"
#include "audio/AudioFileDecoder.h"
#include "audio/GspeakBundle.h"
#include "audio/Syllabifier.h"
#include "audio/V1BoundaryEdits.h"
#include "audio/WordAligner.h"
#include "AssetLocator.h"

#include <algorithm>
#include <cmath>
#include <thread>

namespace guitar_dsp {

namespace {
constexpr int kTimerHz = 30;

// Dark base (matches Oscilloscope) so the waveform sits inside the same
// visual family as the rest of the bottom panel.
const juce::Colour kBackground   = juce::Colour::fromRGB(14, 16, 22);
const juce::Colour kAxisLine     = juce::Colour::fromRGB(40, 44, 52);
const juce::Colour kWaveformFill = juce::Colour::fromRGB(120, 220, 180);  // teal
const juce::Colour kBoundary     = juce::Colour::fromRGBA(220, 230, 240, 110);
const juce::Colour kActiveBand   = juce::Colour::fromRGBA(255, 170, 80, 50);
const juce::Colour kActiveBorder = juce::Colour::fromRGB(255, 170, 80);
const juce::Colour kPlayhead     = juce::Colour::fromRGB(255, 235, 90);
const juce::Colour kLabel        = juce::Colour::fromRGB(120, 130, 150);
}  // namespace

WaveformView::WaveformView(PluginProcessor& p) : processor_(p) {
    setOpaque(true);
    startTimerHz(gspeak::ui::refreshHz(kTimerHz));

    saveButton_.onClick   = [this] { onSavePressed_(); };
    loadButton_.onClick   = [this] { onLoadPressed_(); };
    importButton_.onClick = [this] { onImportPressed_(); };
    autoSliceButton_.onClick = [this] { onAutoSlicePressed_(); };
    snapButton_.onClick   = [this] { onSnapPressed_(); };
    addAndMakeVisible(saveButton_);
    addAndMakeVisible(loadButton_);
    addAndMakeVisible(importButton_);
    addAndMakeVisible(autoSliceButton_);
    addAndMakeVisible(snapButton_);
}

WaveformView::~WaveformView() { stopTimer(); }

void WaveformView::resized() {
    auto top = getLocalBounds().removeFromTop(20).reduced(4, 2);
    saveButton_.setBounds(top.removeFromRight(56));
    top.removeFromRight(4);
    loadButton_.setBounds(top.removeFromRight(56));
    top.removeFromRight(4);
    snapButton_.setBounds(top.removeFromRight(56));
    top.removeFromRight(4);
    autoSliceButton_.setBounds(top.removeFromRight(80));
    top.removeFromRight(4);
    importButton_.setBounds(top.removeFromRight(64));
}

void WaveformView::timerCallback() {
    bool changed = false;

    audio::TTSClipPtr newClip = processor_.activeSceneIsPhoneme()
        ? processor_.lastPhonemeClip()
        : processor_.lastV1Clip();
    if (newClip != clip_) { clip_ = std::move(newClip); changed = true; }

    const int newSyl = processor_.activeSceneIsPhoneme()
        ? processor_.currentSyllableIndex()
        : processor_.currentSpokenWordIndex();
    if (newSyl != activeSylIdx_) { activeSylIdx_ = newSyl; changed = true; }

    const int newPlay = processor_.currentPhonemePlaySample();
    if (newPlay != playSample_) { playSample_ = newPlay; changed = true; }

    if (changed) repaint();

    const bool haveClip = clip_ && !clip_->samples.empty();
    const bool havePath = processor_.activeSceneGspeakPath().isNotEmpty();
    const bool haveText = processor_.currentSayText().isNotEmpty();
    saveButton_.setEnabled(haveClip && havePath);
    loadButton_.setEnabled(havePath);
    importButton_.setEnabled(!importInFlight_.load());
    autoSliceButton_.setEnabled(haveClip && haveText);
    // Snap only matters when there is at least one interior boundary to
    // nudge — either in v1 syllables or v1 words.
    const bool haveBoundary = haveClip
        && (clip_->syllables.size() >= 2 || clip_->words.size() >= 2);
    snapButton_.setEnabled(haveBoundary);
}

void WaveformView::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds();
    g.fillAll(kBackground);

    // Label.
    g.setColour(kLabel);
    g.setFont(juce::Font{juce::FontOptions{}.withHeight(11.0f)});
    g.drawText("Waveform + slice boundaries", bounds.reduced(8, 4),
               juce::Justification::topLeft);

    const auto plot = bounds.reduced(8, 18).toFloat();

    // Center axis line — visible even when there's no clip yet.
    g.setColour(kAxisLine);
    g.drawHorizontalLine(static_cast<int>(plot.getCentreY()),
                         plot.getX(), plot.getRight());

    if (!clip_ || clip_->samples.empty()) {
        g.setColour(kLabel);
        g.drawText("(no clip loaded)", plot.toNearestInt(),
                   juce::Justification::centred);
        return;
    }

    const auto&  samples    = clip_->samples;
    const auto&  syls       = clip_->sylsV2;   // may be empty for v1 clips
    const float  totalSamps = static_cast<float>(samples.size());

    // Lambdas that present a uniform interface over v2 syllables, v1
    // syllables (hyphenated text), and v1 words — in priority order.
    const bool useV2Syls   = !syls.empty();
    const bool useV1Syls   = !useV2Syls && !clip_->syllables.empty();
    const bool useV1Words  = !useV2Syls && !useV1Syls && !clip_->words.empty();

    auto numBoundaries = [&]() -> std::size_t {
        if (useV2Syls)  return syls.size();
        if (useV1Syls)  return clip_->syllables.size();
        if (useV1Words) return clip_->words.size();
        return 0;
    };
    auto startSampleAt = [&](std::size_t i) -> std::size_t {
        if (useV2Syls)  return syls[i].startSample;
        if (useV1Syls)  return clip_->syllables[i].startSample;
        return clip_->words[i].startSample;
    };
    auto endSampleAt = [&](std::size_t i) -> std::size_t {
        if (useV2Syls)  return syls[i].endSample;
        if (useV1Syls)  return clip_->syllables[i].endSample;
        return clip_->words[i].endSample;
    };
    const float  yMid       = plot.getCentreY();
    const float  yScale     = plot.getHeight() * 0.45f;
    const int    pxLeft     = static_cast<int>(plot.getX());
    const int    pxRight    = static_cast<int>(plot.getRight());
    const int    pxWidth    = std::max(1, pxRight - pxLeft);

    // Cache geometry for mouse handlers.
    plotGeom_.xLeft      = plot.getX();
    plotGeom_.xRight     = plot.getRight();
    plotGeom_.totalSamps = totalSamps;
    plotGeom_.valid      = true;

    // 1. Active-segment highlight band (under the waveform).
    //    Uses the same priority-ordered accessors so v1 and v2 clips both work.
    if (activeSylIdx_ >= 0 &&
        activeSylIdx_ < static_cast<int>(numBoundaries())) {
        const auto idx = static_cast<std::size_t>(activeSylIdx_);
        const float x0 = plot.getX()
                       + (static_cast<float>(startSampleAt(idx)) / totalSamps)
                             * plot.getWidth();
        const float x1 = plot.getX()
                       + (static_cast<float>(endSampleAt(idx)) / totalSamps)
                             * plot.getWidth();
        g.setColour(kActiveBand);
        g.fillRect(juce::Rectangle<float>(x0, plot.getY(),
                                          x1 - x0, plot.getHeight()));
        g.setColour(kActiveBorder);
        g.drawRect(juce::Rectangle<float>(x0, plot.getY(),
                                          x1 - x0, plot.getHeight()), 1.0f);
    }

    // 2. Waveform — peak-per-pixel-column from the clip samples.
    //    Mirrored above + below center to draw a symmetric envelope shape.
    g.setColour(kWaveformFill);
    juce::Path waveform;
    waveform.preallocateSpace(pxWidth * 4 + 16);
    waveform.startNewSubPath(plot.getX(), yMid);
    for (int px = 0; px < pxWidth; ++px) {
        const std::size_t s0 = static_cast<std::size_t>(
            (px       / static_cast<float>(pxWidth)) * totalSamps);
        const std::size_t s1 = static_cast<std::size_t>(
            ((px + 1) / static_cast<float>(pxWidth)) * totalSamps);
        const std::size_t end = std::min(s1, samples.size());
        float peak = 0.0f;
        for (std::size_t s = s0; s < end; ++s)
            peak = std::max(peak, std::fabs(samples[s]));
        const float x = plot.getX() + static_cast<float>(px);
        waveform.lineTo(x, yMid - peak * yScale);
    }
    // Close the top half, then walk back along the bottom to mirror.
    for (int px = pxWidth - 1; px >= 0; --px) {
        const std::size_t s0 = static_cast<std::size_t>(
            (px       / static_cast<float>(pxWidth)) * totalSamps);
        const std::size_t s1 = static_cast<std::size_t>(
            ((px + 1) / static_cast<float>(pxWidth)) * totalSamps);
        const std::size_t end = std::min(s1, samples.size());
        float peak = 0.0f;
        for (std::size_t s = s0; s < end; ++s)
            peak = std::max(peak, std::fabs(samples[s]));
        const float x = plot.getX() + static_cast<float>(px);
        waveform.lineTo(x, yMid + peak * yScale);
    }
    waveform.closeSubPath();
    g.fillPath(waveform);

    // 3. Segment boundary lines — full height, ~55% alpha.
    //    Draws for v2 syllables, v1 syllables, and v1 words in priority order.
    g.setColour(kBoundary);
    for (std::size_t i = 0; i < numBoundaries(); ++i) {
        const float x = plot.getX()
                      + (static_cast<float>(startSampleAt(i)) / totalSamps)
                            * plot.getWidth();
        g.drawVerticalLine(static_cast<int>(x),
                           plot.getY(), plot.getBottom());
    }

    // 4. Playhead — 2 px bright vertical, only when something is playing.
    if (playSample_ >= 0 && playSample_ < static_cast<int>(samples.size())) {
        const float x = plot.getX()
                      + (static_cast<float>(playSample_) / totalSamps)
                            * plot.getWidth();
        g.setColour(kPlayhead);
        g.fillRect(juce::Rectangle<float>(x - 1.0f, plot.getY(),
                                          2.0f, plot.getHeight()));
    }
}

// ---------------------------------------------------------------------------
// Coordinate helpers
// ---------------------------------------------------------------------------

float WaveformView::boundaryToPx(std::size_t sampleIdx) const {
    if (!plotGeom_.valid || plotGeom_.totalSamps <= 0.0f) return -1.0f;
    return plotGeom_.xLeft +
        (plotGeom_.xRight - plotGeom_.xLeft) *
        static_cast<float>(sampleIdx) / plotGeom_.totalSamps;
}

std::size_t WaveformView::pxToSample(float px) const {
    if (!plotGeom_.valid || plotGeom_.xRight <= plotGeom_.xLeft) return 0;
    const float t       = (px - plotGeom_.xLeft) /
                          (plotGeom_.xRight - plotGeom_.xLeft);
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    return static_cast<std::size_t>(clamped * plotGeom_.totalSamps);
}

// ---------------------------------------------------------------------------
// ClipKind helper — v2 > v1Syl priority.
// ---------------------------------------------------------------------------

WaveformView::ClipKind WaveformView::activeClipKind_() const {
    if (!clip_ || clip_->samples.empty()) return ClipKind::None;
    if (!clip_->sylsV2.empty())            return ClipKind::V2;
    if (!clip_->syllables.empty())         return ClipKind::V1Syl;
    return ClipKind::None;
}

// ---------------------------------------------------------------------------
// Hit test — returns interior boundary index 1..syls.size()-1, or -1.
// ---------------------------------------------------------------------------

int WaveformView::hitBoundary_(float px) const {
    int   bestIdx  = -1;
    float bestDist = (float) kBoundaryHitPx + 1.0f;
    const auto kind = activeClipKind_();
    if (kind == ClipKind::None) return -1;

    auto check = [&](std::size_t startSample, int i) {
        const float bx   = boundaryToPx(startSample);
        const float dist = std::fabs(px - bx);
        if (dist <= (float) kBoundaryHitPx && dist < bestDist) {
            bestDist = dist; bestIdx = i;
        }
    };

    if (kind == ClipKind::V2) {
        const auto& syls = clip_->sylsV2;
        if (syls.size() < 2) return -1;
        for (std::size_t i = 1; i < syls.size(); ++i)
            check(syls[i].startSample, (int) i);
    } else {
        const auto& segs = clip_->syllables;
        if (segs.size() < 2) return -1;
        for (std::size_t i = 1; i < segs.size(); ++i)
            check(segs[i].startSample, (int) i);
    }
    return bestIdx;
}

// ---------------------------------------------------------------------------
// Mouse handlers
// ---------------------------------------------------------------------------

void WaveformView::mouseMove(const juce::MouseEvent& e) {
    if (activeClipKind_() == ClipKind::None) {
        setMouseCursor(juce::MouseCursor::NormalCursor);
        return;
    }
    if (hitBoundary_(e.position.x) >= 0)
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    else
        setMouseCursor(juce::MouseCursor::NormalCursor);
}

void WaveformView::mouseDown(const juce::MouseEvent& e) {
    if (activeClipKind_() == ClipKind::None) return;
    const int idx = hitBoundary_(e.position.x);

    if (e.mods.isRightButtonDown()) {
        if (idx >= 1) {
            juce::PopupMenu menu;
            menu.addItem(1, "Delete this boundary");
            menu.showMenuAsync(juce::PopupMenu::Options{},
                [this, idx](int chosen) {
                    if (chosen == 1)
                        deleteBoundary_(static_cast<std::size_t>(idx));
                });
        }
        return;
    }

    dragBoundaryIndex_ = idx;  // -1 if not on a boundary
}

void WaveformView::mouseDrag(const juce::MouseEvent& e) {
    if (dragBoundaryIndex_ < 1) return;
    if (!clip_) return;
    const std::size_t newSample = pxToSample(e.position.x);
    moveBoundary_(static_cast<std::size_t>(dragBoundaryIndex_), newSample);
}

void WaveformView::mouseUp(const juce::MouseEvent&) {
    dragBoundaryIndex_ = -1;
}

void WaveformView::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto kind = activeClipKind_();
    if (kind == ClipKind::None) return;
    const std::size_t at = pxToSample(e.position.x);
    auto edited = std::make_shared<audio::TTSClip>(*clip_);
    if (kind == ClipKind::V2) {
        if (audio::addBoundary(edited->sylsV2, at, edited->samples,
                                edited->sampleRate))
            processor_.installEditedPhonemeClip(edited);
    } else {
        if (audio::addBoundaryV1(edited->syllables, at))
            processor_.installEditedV1Clip(edited);
    }
}

// ---------------------------------------------------------------------------
// Edit helpers
// ---------------------------------------------------------------------------

void WaveformView::moveBoundary_(std::size_t idx, std::size_t newSample) {
    if (!clip_) return;
    auto edited = std::make_shared<audio::TTSClip>(*clip_);
    if (activeClipKind_() == ClipKind::V2) {
        audio::moveBoundary(edited->sylsV2, idx, newSample,
                            edited->samples, edited->sampleRate);
        processor_.installEditedPhonemeClip(edited);
    } else {
        audio::moveBoundaryV1(edited->syllables, idx, newSample);
        processor_.installEditedV1Clip(edited);
    }
}

void WaveformView::deleteBoundary_(std::size_t idx) {
    if (!clip_) return;
    auto edited = std::make_shared<audio::TTSClip>(*clip_);
    if (activeClipKind_() == ClipKind::V2) {
        if (audio::removeBoundary(edited->sylsV2, idx,
                                  edited->samples, edited->sampleRate))
            processor_.installEditedPhonemeClip(edited);
    } else {
        if (audio::removeBoundaryV1(edited->syllables, idx))
            processor_.installEditedV1Clip(edited);
    }
}

// ---------------------------------------------------------------------------
// Save / Load handlers
// ---------------------------------------------------------------------------

void WaveformView::onSavePressed_() {
    if (!clip_ || clip_->samples.empty()) return;
    const auto rel = processor_.activeSceneGspeakPath();
    if (rel.isEmpty()) return;
    // Prefer the source assets dir (so saves persist across rebuilds) when
    // running from a dev build; fall back to the runtime-resolved path (the
    // bundle's Resources/assets) for installed/AU runs in hosts like Logic.
    auto resolved = AssetLocator::resolveSourceRelativePath(rel.toStdString());
    if (resolved.empty())
        resolved = AssetLocator::resolveRelativePath(rel.toStdString());
    if (resolved.empty()) {
        processor_.flashStatusMessage("Save failed: can't resolve " + rel, 3000);
        return;
    }
    juce::File outFile(resolved);
    outFile.getParentDirectory().createDirectory();
    const auto text = processor_.currentSayText().toStdString();
    if (audio::GspeakBundle::write(outFile, *clip_, text))
        processor_.flashStatusMessage("Saved " + rel, 1500);
    else
        processor_.flashStatusMessage("Save failed: " + rel, 3000);
}

void WaveformView::onLoadPressed_() {
    const auto rel = processor_.activeSceneGspeakPath();
    if (rel.isEmpty()) return;
    const auto resolved = AssetLocator::resolveForRead(rel.toStdString());
    if (resolved.empty()) {
        processor_.flashStatusMessage("Load failed: can't resolve " + rel, 3000);
        return;
    }
    juce::File inFile(resolved);
    auto loaded = audio::GspeakBundle::read(inFile, processor_.currentSampleRate());
    if (!loaded.has_value()) {
        processor_.flashStatusMessage("Load failed: " + rel, 3000);
        return;
    }
    if (loaded->isV2) {
        processor_.installEditedPhonemeClip(loaded->clip);
        processor_.setPitchSinging(true);
        processor_.setSinging(true);
    } else {
        processor_.installEditedV1Clip(loaded->clip);
    }
    processor_.setSayPanelText(juce::String(loaded->text));
    processor_.flashStatusMessage("Loaded " + rel, 1500);
}

void WaveformView::onAutoSlicePressed_() {
    if (!clip_ || clip_->samples.empty()) return;
    const auto text = processor_.currentSayText();
    if (text.isEmpty()) {
        processor_.flashStatusMessage("Auto-slice failed: no text", 3000);
        return;
    }

    const auto parsed = parseTranscript_(text);
    if (parsed.words.empty()) {
        processor_.flashStatusMessage("Auto-slice failed: no words", 3000);
        return;
    }

    auto syls = audio::WordAligner::alignSyllables(
        clip_->samples, parsed.words, parsed.hyphenatedWords, clip_->sampleRate);
    if (syls.empty()) {
        processor_.flashStatusMessage(
            "Auto-slice failed: aligner returned empty", 3000);
        return;
    }

    auto fresh = std::make_shared<audio::TTSClip>();
    fresh->name       = clip_->name;
    fresh->sampleRate = clip_->sampleRate;
    fresh->samples    = clip_->samples;
    fresh->syllables  = syls;

    // Build per-word spans by consuming N syllables per word, where N is
    // hyphen-bounded fragment count (= hyphens + 1) — matches
    // WordAligner::alignSyllables's emission order.
    std::size_t sylCursor = 0;
    for (std::size_t w = 0; w < parsed.words.size(); ++w) {
        const auto& hw = parsed.hyphenatedWords[w];
        const std::size_t fragments =
            (std::size_t) std::count(hw.begin(), hw.end(), '-') + 1;
        if (sylCursor + fragments > syls.size()) break;
        const auto start = syls[sylCursor].startSample;
        const auto end   = syls[sylCursor + fragments - 1].endSample;
        fresh->words.push_back({parsed.words[w], start, end});
        sylCursor += fragments;
    }

    processor_.installImportedClip(fresh);
    processor_.flashStatusMessage(
        juce::String("Auto-sliced ") + juce::String((int) parsed.words.size())
            + " words / " + juce::String((int) syls.size()) + " syls",
        1500);
}

WaveformView::ParsedTranscript
WaveformView::parseTranscript_(const juce::String& text) {
    ParsedTranscript out;
    const auto raw = text.toStdString();
    std::string cur;
    auto flush = [&] {
        if (cur.empty()) return;
        // Strip leading + trailing ASCII punctuation (but preserve interior).
        std::size_t a = 0, b = cur.size();
        auto isPunct = [](char c) {
            return c == '.' || c == ',' || c == '!' || c == '?' || c == ';'
                || c == ':' || c == '"' || c == '\'' || c == '(' || c == ')';
        };
        while (a < b && isPunct(cur[a])) ++a;
        while (b > a && isPunct(cur[b - 1])) --b;
        if (b > a) {
            std::string hyphenated = cur.substr(a, b - a);
            std::string unhyphenated;
            unhyphenated.reserve(hyphenated.size());
            for (char c : hyphenated) if (c != '-') unhyphenated.push_back(c);
            out.hyphenatedWords.push_back(std::move(hyphenated));
            out.words.push_back(std::move(unhyphenated));
        }
        cur.clear();
    };
    for (char c : raw) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') flush();
        else cur += c;
    }
    flush();
    return out;
}

void WaveformView::onImportPressed_() {
    if (importInFlight_.load()) return;

    auto chooser = std::make_shared<juce::FileChooser>(
        "Import audio file",
        juce::File{},
        "*.mp3;*.wav;*.aif;*.aiff;*.flac");

    importInFlight_.store(true);
    importButton_.setEnabled(false);

    juce::Component::SafePointer<WaveformView> safeThis(this);
    const auto sr = processor_.currentSampleRate();

    chooser->launchAsync(
        juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectFiles,
        [safeThis, chooser, sr](const juce::FileChooser& fc) {
            // chooser shared_ptr kept alive by capture-by-value.
            if (!safeThis) return;  // editor closed while sheet was open
            const auto results = fc.getResults();
            if (results.isEmpty()) {
                safeThis->importInFlight_.store(false);
                return;
            }
            const auto picked = results.getReference(0);

            std::thread([safeThis, picked, sr]() {
                std::optional<audio::AudioFileDecoder::Result> decoded;
                try {
                    decoded = audio::AudioFileDecoder::decodeMono(picked, sr);
                } catch (...) {
                    // Defensive: decodeMono shouldn't throw, but a stuck flag
                    // would disable Import for the rest of the session.
                    decoded.reset();
                }
                juce::MessageManager::callAsync(
                    [safeThis, picked, decoded = std::move(decoded)]() mutable {
                        if (!safeThis) return;  // editor closed during decode
                        safeThis->importInFlight_.store(false);
                        if (!decoded.has_value()) {
                            safeThis->processor_.flashStatusMessage(
                                "Import failed: " + picked.getFileName(), 3000);
                            return;
                        }
                        auto clip = std::make_shared<audio::TTSClip>();
                        clip->name = picked.getFileNameWithoutExtension().toStdString();
                        clip->sampleRate = decoded->sampleRate;
                        clip->samples = std::move(decoded->samples);
                        const audio::WordSegment full{
                            "imported", 0, clip->samples.size()};
                        clip->words.push_back(full);
                        clip->syllables.push_back(full);
                        safeThis->processor_.installImportedClip(clip);
                        safeThis->processor_.flashStatusMessage(
                            "Imported " + picked.getFileName(), 1500);
                    });
            }).detach();
        });
}

void WaveformView::onSnapPressed_() {
    if (!clip_ || clip_->samples.empty()) return;
    const bool hasSyls  = clip_->syllables.size() >= 2;
    const bool hasWords = clip_->words.size()     >= 2;
    if (!hasSyls && !hasWords) {
        processor_.flashStatusMessage("Snap: no interior boundary to nudge",
                                      3000);
        return;
    }

    auto fresh = std::make_shared<audio::TTSClip>();
    fresh->name       = clip_->name;
    fresh->sampleRate = clip_->sampleRate;
    fresh->samples    = clip_->samples;
    fresh->words      = clip_->words;
    fresh->syllables  = clip_->syllables;

    if (hasSyls)
        audio::snapBoundariesToEnergyValleysV1(
            fresh->syllables, fresh->samples, fresh->sampleRate);
    if (hasWords)
        audio::snapBoundariesToEnergyValleysV1(
            fresh->words, fresh->samples, fresh->sampleRate);

    processor_.installImportedClip(fresh);
    processor_.flashStatusMessage("Snapped boundaries to RMS valleys", 1500);
}

} // namespace guitar_dsp
