#include "SimpleView.h"
#include "TapGuard.h"
#include "KitInbox.h"

#include "UiRate.h"
#include "KitUi.h"
#include "SfzImport.h"
#include "AssetLocator.h"
#include "KitPreview.h"
#include "FeedbackSafety.h"
#include "SafetyBanner.h"
#include "SoundGroups.h"
#include "TalkComposerLayout.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::app {

using P = SimpleView::Palette;

namespace {

juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

juce::String noteName(int midi) {
    if (midi < 0) return juce::String::fromUTF8("\xe2\x80\x93");
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return juce::String(names[midi % 12]) + juce::String(midi / 12 - 1);
}

float gainToMeter(float g) {   // -60..0 dBFS -> 0..1
    const float db = juce::Decibels::gainToDecibels(g, -60.0f);
    return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

void roundedPanel(juce::Graphics& g, juce::Rectangle<int> r, float radius,
                  juce::Colour fill, juce::Colour stroke) {
    g.setColour(fill);
    g.fillRoundedRectangle(r.toFloat(), radius);
    g.setColour(stroke);
    g.drawRoundedRectangle(r.toFloat().reduced(0.5f), radius, 1.0f);
}

// "sung_ah" -> "Ah"
juce::String vowelLabel(const std::string& key, int index) {
    static const char* fallback[5] = {"Ah", "Eh", "Ee", "Oh", "Oo"};
    juce::String k(key);
    if (k.startsWith("sung_")) k = k.fromFirstOccurrenceOf("sung_", false, false);
    if (k.isEmpty()) return index >= 0 && index < 5 ? fallback[index] : juce::String(index + 1);
    return k.substring(0, 1).toUpperCase() + k.substring(1);
}

// Split a word into n display chunks at vowel-group boundaries ("everybody", 4
// -> ev / ery / bod / y). Only for labels; the audio cuts come from the clip.
std::vector<juce::String> splitWord(const juce::String& word, int n) {
    std::vector<juce::String> out;
    if (n <= 1 || word.length() <= 1) { out.push_back(word); return out; }
    auto isVowel = [](juce::juce_wchar c) { return juce::String("aeiouyAEIOUY").containsChar(c); };
    std::vector<int> cuts;
    for (int i = 1; i < word.length() - 1; ++i)
        if (!isVowel(word[i]) && isVowel(word[i - 1]) && isVowel(word[i + 1]) == false && i + 1 < word.length())
            cuts.push_back(i + 1);
        else if (!isVowel(word[i - 1]) && isVowel(word[i]) && i > 1 && !isVowel(word[i - 2]))
            cuts.push_back(i - 1);
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    while (static_cast<int>(cuts.size()) > n - 1) cuts.pop_back();
    int start = 0;
    for (int c : cuts) { out.push_back(word.substring(start, c)); start = c; }
    out.push_back(word.substring(start));
    while (static_cast<int>(out.size()) < n) out.push_back(juce::String::fromUTF8("\xc2\xb7"));
    return out;
}

// K01: the full draft content licence, shipped as assets/legal/content-licence.md
// in the standalone, AU and iPhone bundles. Opened from About and the kit menu.
void showContentLicenceText() {
    const auto path = AssetLocator::resolveForRead("legal/content-licence.md");
    const auto text = path.empty() ? juce::String("The content licence is unavailable in this build.")
                                   : juce::File(path).loadFileAsString();
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                           "Guitar Speech content licence", text);
}

class SliderLook : public juce::LookAndFeel_V4 {
public:
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                          juce::Slider::SliderStyle, juce::Slider& s) override {
        const auto accent = s.findColour(juce::Slider::thumbColourId);
        const float cy = static_cast<float>(y) + static_cast<float>(h) * 0.5f;
        juce::Rectangle<float> track(static_cast<float>(x), cy - 3.0f, static_cast<float>(w), 6.0f);
        g.setColour(juce::Colour(0xff2a2e37));
        g.fillRoundedRectangle(track, 3.0f);
        g.setColour(accent);
        g.fillRoundedRectangle(track.withRight(pos), 3.0f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(pos - 9.0f, cy - 9.0f, 18.0f, 18.0f);
    }
};

} // namespace

namespace {
// Grains grouped by vowel key in first-appearance order (the order the
// ClipBankPlayer uses for the enabled-vowels mask bits).
struct VowelGroups {
    std::vector<std::string> keys;
    std::vector<audio::TTSClipPtr> firstGrain;
    int keyOf(const audio::TTSClipPtr& c) const {
        if (!c) return -1;
        for (std::size_t i = 0; i < keys.size(); ++i) if (keys[i] == c->bankKey) return static_cast<int>(i);
        return -1;
    }
};
VowelGroups groupVowels(const std::vector<audio::TTSClipPtr>& bank) {
    VowelGroups g;
    for (const auto& c : bank) {
        if (!c) continue;
        if (std::find(g.keys.begin(), g.keys.end(), c->bankKey) == g.keys.end()) {
            g.keys.push_back(c->bankKey);
            g.firstGrain.push_back(c);
        }
    }
    return g;
}
int currentVowelKey(const PluginProcessor& p, const VowelGroups& g) {
    const int cur = p.currentSungGrainIndex();
    const auto& bank = p.sungBankForUi();
    if (cur < 0 || cur >= static_cast<int>(bank.size())) return -1;
    return g.keyOf(bank[static_cast<std::size_t>(cur)]);
}
} // namespace

// ---------------------------------------------------------------------------
// LabeledSlider: label + value on one line, slider underneath.
class SimpleView::LabeledSlider : public juce::Component {
public:
    LabeledSlider(juce::String label, double lo, double hi, double step,
                  std::function<juce::String(double)> fmt)
        : label_(std::move(label)), fmt_(std::move(fmt)) {
        slider_.setSliderStyle(juce::Slider::LinearHorizontal);
        slider_.setViewportIgnoreDragFlag(true);
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider_.setRange(lo, hi, step);
        slider_.onValueChange = [this] { repaint(); if (onChange) onChange(slider_.getValue()); };
        slider_.onDragEnd = [this] { if (onRelease) onRelease(); };
        addAndMakeVisible(slider_);
    }
    void setAccent(juce::Colour c) { slider_.setColour(juce::Slider::thumbColourId, c); repaint(); }
    void setLabel(const juce::String& l) { if (l != label_) { label_ = l; repaint(); } }
    void setValueQuietly(double v) {
        if (!slider_.isMouseButtonDown() && std::abs(slider_.getValue() - v) > 1e-4) {
            slider_.setValue(v, juce::dontSendNotification);
            repaint();   // the value text lives in this component
        }
    }
    void setLookAndFeelFor(juce::LookAndFeel* l) { slider_.setLookAndFeel(l); }
    // Live level under the slider, in the slider's own units (Sensitivity:
    // dBFS, so the handle is the trigger point), a peak tick, and a light
    // beside the label: solid on a trigger, faint on a near miss (G26).
    void setMeter(float level, float hold, float led, bool solid) {
        if (!meterOn_ || std::abs(level - meterLevel_) > 0.2f || std::abs(hold - meterHold_) > 0.2f
            || std::abs(led - led_) > 0.02f || solid != ledSolid_) {
            meterOn_ = true; meterLevel_ = level; meterHold_ = hold; led_ = led; ledSolid_ = solid;
            repaint();
        }
    }
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().removeFromTop(18);
        g.setFont(font(13.0f));
        g.setColour(P::text2());
        g.drawText(label_, r, juce::Justification::centredLeft);
        if (meterOn_) {   // trigger light right after the label
            const float lw = juce::GlyphArrangement::getStringWidth(font(13.0f), label_);
            const auto dot = juce::Rectangle<float>(static_cast<float>(r.getX()) + lw + 8.0f,
                                                    static_cast<float>(r.getCentreY()) - 4.5f, 9.0f, 9.0f);
            g.setColour(P::border2()); g.drawEllipse(dot, 1.0f);
            if (led_ > 0.01f) {
                g.setColour(P::meter().withAlpha(juce::jlimit(0.0f, 1.0f, ledSolid_ ? led_ : 0.35f * led_)));
                g.fillEllipse(dot.reduced(0.5f));
            }
        }
        g.setColour(P::muted());
        g.drawText(fmt_(slider_.getValue()), r, juce::Justification::centredRight);
    }
    void paintOverChildren(juce::Graphics& g) override {
        if (!meterOn_) return;
        const auto sb = slider_.getBounds();
        const float lo = static_cast<float>(slider_.getMinimum()), hi = static_cast<float>(slider_.getMaximum());
        auto xOf = [&](float v) {
            return static_cast<float>(sb.getX()) + static_cast<float>(slider_.getPositionOfValue(juce::jlimit(lo, hi, v)));
        };
        const float x0 = xOf(lo), y = static_cast<float>(sb.getBottom()) - 3.0f;
        g.setColour(juce::Colour(0xff2a2e37)); g.fillRoundedRectangle(x0, y - 1.5f, xOf(hi) - x0, 3.0f, 1.5f);
        if (meterLevel_ > lo) {
            const bool over = meterLevel_ >= static_cast<float>(slider_.getValue());
            g.setColour((over ? P::meter() : P::meter().withAlpha(0.45f)));
            g.fillRoundedRectangle(x0, y - 1.5f, xOf(meterLevel_) - x0, 3.0f, 1.5f);
        }
        if (meterHold_ > lo) { g.setColour(juce::Colour(0xffc9f3d6)); g.fillRect(xOf(meterHold_) - 1.0f, y - 3.0f, 2.0f, 6.0f); }
    }
    void resized() override { slider_.setBounds(getLocalBounds().withTrimmedTop(18)); }
    std::function<void(double)> onChange;
    std::function<void()> onRelease;
    juce::Slider slider_;
private:
    bool meterOn_ = false, ledSolid_ = false;
    float meterLevel_ = -100.0f, meterHold_ = -100.0f, led_ = 0.0f;
    juce::String label_;
    std::function<juce::String(double)> fmt_;
};

// ---------------------------------------------------------------------------
// Speaker outline (+ waves, or a cross when muted). Used by the round volume
// button and the volume slider in its drop-down.
namespace {
// Five-point star filling r (favourites).
juce::Path starPath(juce::Rectangle<float> r) {
    juce::Path p;
    p.addStar(r.getCentre().translated(0.0f, r.getHeight() * 0.04f), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f);
    return p;
}

// A heart filling r (favourites).
juce::Path heartPath(juce::Rectangle<float> r) {
    r = r.withSizeKeepingCentre(std::min(r.getWidth(), r.getHeight()), std::min(r.getWidth(), r.getHeight()));
    const float x = r.getX(), y = r.getY(), s = r.getWidth();
    juce::Path p;
    p.startNewSubPath(x + s * 0.5f, y + s * 0.92f);
    p.cubicTo(x + s * 0.12f, y + s * 0.64f, x - s * 0.02f, y + s * 0.38f, x + s * 0.10f, y + s * 0.20f);
    p.cubicTo(x + s * 0.22f, y + s * 0.02f, x + s * 0.44f, y + s * 0.06f, x + s * 0.5f, y + s * 0.26f);
    p.cubicTo(x + s * 0.56f, y + s * 0.06f, x + s * 0.78f, y + s * 0.02f, x + s * 0.90f, y + s * 0.20f);
    p.cubicTo(x + s * 1.02f, y + s * 0.38f, x + s * 0.88f, y + s * 0.64f, x + s * 0.5f, y + s * 0.92f);
    p.closeSubPath();
    return p;
}

// The Talking Pick (brand book T01 Refined Classic, the app icon), fitted in r.
// Same shapes as assets/brand/app-icon/pick-mark.svg (its 96 x 104 box at 12, 6).
void drawTalkingPick(juce::Graphics& g, juce::Rectangle<float> r) {
    const auto box = juce::Rectangle<float>(12.0f, 6.0f, 96.0f, 104.0f);
    const auto fit = juce::RectanglePlacement(juce::RectanglePlacement::centred).getTransformToFit(box, r);
    juce::Path body;
    body.startNewSubPath(60, 13);
    body.cubicTo(79, 13, 95, 19, 99, 31);  body.cubicTo(102, 40, 100, 50, 94, 60);
    body.cubicTo(86, 74, 76, 89, 67, 100); body.cubicTo(63, 105, 57, 105, 53, 100);
    body.cubicTo(44, 89, 34, 74, 26, 60);  body.cubicTo(20, 50, 18, 40, 21, 31);
    body.cubicTo(25, 19, 41, 13, 60, 13);  body.closeSubPath();
    g.setColour(juce::Colour(0xff2fd3b5)); g.fillPath(body, fit);
    juce::Path eyes, pupils, mouth, tongue;
    eyes.addEllipse(36.5f, 34.5f, 19, 19);  eyes.addEllipse(64.5f, 34.5f, 19, 19);
    pupils.addEllipse(44.5f, 40.5f, 9, 9);  pupils.addEllipse(72.5f, 40.5f, 9, 9);
    mouth.startNewSubPath(44, 63); mouth.quadraticTo(60, 66, 76, 63); mouth.quadraticTo(74, 84, 60, 84);
    mouth.quadraticTo(46, 84, 44, 63); mouth.closeSubPath();
    tongue.addEllipse(52, 74, 16, 8);
    g.setColour(juce::Colour(0xfff2f3f5)); g.fillPath(eyes, fit);
    g.setColour(juce::Colour(0xff0e0f12)); g.fillPath(pupils, fit); g.fillPath(mouth, fit);
    g.setColour(juce::Colour(0xffff9a3c)); g.fillPath(tongue, fit);
}

// The header's logo: brand book T07 Tilted Talker, the Talking Pick tilted
// -12 degrees with two voice arcs (assets/brand/app-icon/header-tilted-talker.svg).
// The app icon itself stays T01 (drawTalkingPick above, kept).
void drawTiltedTalker(juce::Graphics& g, juce::Rectangle<float> r) {
    const auto box = juce::Rectangle<float>(16.0f, 12.0f, 96.0f, 96.0f);   // in the 120-unit tile
    const auto fit = juce::RectanglePlacement(juce::RectanglePlacement::centred).getTransformToFit(box, r);
    const auto pick = juce::AffineTransform::translation(-60.0f, -60.0f).scaled(0.76f)
                          .rotated(juce::degreesToRadians(-12.0f)).translated(56.0f, 62.0f).followedBy(fit);
    juce::Path body;
    body.startNewSubPath(60, 13);
    body.cubicTo(79, 13, 95, 19, 99, 31);  body.cubicTo(102, 40, 100, 50, 94, 60);
    body.cubicTo(86, 74, 76, 89, 67, 100); body.cubicTo(63, 105, 57, 105, 53, 100);
    body.cubicTo(44, 89, 34, 74, 26, 60);  body.cubicTo(20, 50, 18, 40, 21, 31);
    body.cubicTo(25, 19, 41, 13, 60, 13);  body.closeSubPath();
    g.setColour(juce::Colour(0xff2fd3b5)); g.fillPath(body, pick);
    juce::Path eyes, pupils, mouth, tongue;
    eyes.addEllipse(36.5f, 34.5f, 19, 19);  eyes.addEllipse(64.5f, 34.5f, 19, 19);
    pupils.addEllipse(44.5f, 40.5f, 9, 9);  pupils.addEllipse(72.5f, 40.5f, 9, 9);
    mouth.startNewSubPath(44, 63); mouth.quadraticTo(60, 66, 76, 63); mouth.quadraticTo(74, 84, 60, 84);
    mouth.quadraticTo(46, 84, 44, 63); mouth.closeSubPath();
    tongue.addEllipse(52, 74, 16, 8);
    g.setColour(juce::Colour(0xfff2f3f5)); g.fillPath(eyes, pick);
    g.setColour(juce::Colour(0xff0e0f12)); g.fillPath(pupils, pick); g.fillPath(mouth, pick);
    g.setColour(juce::Colour(0xffff9a3c)); g.fillPath(tongue, pick);
    // Voice arcs (tile coordinates).
    const float sw = 5.0f * fit.getScaleFactor();
    juce::Path inner, outer;
    inner.startNewSubPath(90, 48); inner.quadraticTo(97, 58, 90, 68);
    outer.startNewSubPath(98, 38); outer.quadraticTo(109, 58, 98, 78);
    const juce::PathStrokeType stroke(sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour(juce::Colour(0xff3eafff)); g.strokePath(inner, stroke, fit);
    g.setColour(juce::Colour(0xffff9a3c)); g.strokePath(outer, stroke, fit);
}

void drawSpeakerIcon(juce::Graphics& g, juce::Rectangle<float> r, bool muted) {
    juce::Path body;
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    body.startNewSubPath(x, y + h * 0.35f);
    body.lineTo(x + w * 0.25f, y + h * 0.35f);
    body.lineTo(x + w * 0.5f, y + h * 0.1f);
    body.lineTo(x + w * 0.5f, y + h * 0.9f);
    body.lineTo(x + w * 0.25f, y + h * 0.65f);
    body.lineTo(x, y + h * 0.65f);
    body.closeSubPath();
    g.setColour(muted ? P::muted() : P::meter());
    g.strokePath(body, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (muted) {
        g.drawLine(x + w * 0.65f, y + h * 0.35f, x + w, y + h * 0.65f, 1.6f);
        g.drawLine(x + w, y + h * 0.35f, x + w * 0.65f, y + h * 0.65f, 1.6f);
    } else {
        juce::Path waves;
        waves.addCentredArc(x + w * 0.5f, y + h * 0.5f, w * 0.25f, h * 0.25f, 0.0f, 0.6f, 2.5f, true);
        waves.addCentredArc(x + w * 0.5f, y + h * 0.5f, w * 0.48f, h * 0.45f, 0.0f, 0.6f, 2.5f, true);
        g.strokePath(waves, juce::PathStrokeType(1.6f));
    }
}
}

// ---------------------------------------------------------------------------
// BypassPill: round power button next to the volume (like a Logic plugin's
// power button): green = effect on; grey with an amber outline = bypassed. On = the raw guitar straight to the output (volume
// still applies).
class SimpleView::BypassPill : public juce::Component {
public:
    explicit BypassPill(PluginProcessor& p) : p_(p) {
        setTitle("Dry");
        setDescription("Dry guitar: send the raw guitar straight to the output");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setMouseClickGrabsKeyboardFocus(false);
    }
    void refresh() { if (p_.isBypassed() != shown_) repaint(); }
    void paint(juce::Graphics& g) override {
        shown_ = p_.isBypassed();
        const auto amber = P::synth();
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(shown_ ? amber.withAlpha(0.10f) : P::surface());
        g.fillEllipse(r);
        g.setColour(shown_ ? amber : P::border2());
        g.drawEllipse(r, shown_ ? 1.5f : 1.0f);

        // "Dry": the raw guitar straight out. Lit amber while on, so it never
        // reads as a mute (G26; was a power symbol next to the speaker).
        g.setFont(font(12.0f, true));
        g.setColour(shown_ ? amber : P::muted());
        g.drawText("Dry", r, juce::Justification::centred);
    }
    void mouseUp(const juce::MouseEvent& e) override { if (tap::isTap(e) && getLocalBounds().contains(e.getPosition())) toggle_(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::toggleButton,
            juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press, [this] { toggle_(); }));
    }
    void toggle_() { p_.setBypassed(!p_.isBypassed()); repaint(); }

private:
    PluginProcessor& p_;
    bool shown_ = false;
};

// ---------------------------------------------------------------------------
// VolumeButton: round speaker button whose ring is the live output meter
// (green, amber when hot, red near clipping - red holds for a second).
// Tap opens the volume drop-down.
class SimpleView::VolumeButton : public juce::Component {
public:
    explicit VolumeButton(PluginProcessor& p) : p_(p) {
        setTitle("Mute");
        setDescription("Tap to mute or unmute. Hold for the volume.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setMouseClickGrabsKeyboardFocus(false);
    }
    std::function<void()> onTap;    // mute / unmute
    std::function<void()> onHold;   // volume slider (press and hold, or right-click)
    void setLevel(float meter01, float peakGain) {
        const auto now = juce::Time::getMillisecondCounter();
        if (juce::Decibels::gainToDecibels(peakGain, -100.0f) > -1.0f) clipUntil_ = now + 1000;
        const bool clip = now < clipUntil_;
        if (std::abs(meter01 - level_) > 0.004f || clip != clipShown_ || p_.isOutputSilenced() != mutedShown_) {
            level_ = meter01; clipShown_ = clip; repaint();
        }
    }
    void paint(juce::Graphics& g) override {
        mutedShown_ = p_.isOutputSilenced();
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(P::surface()); g.fillEllipse(r);
        g.setColour(P::border2()); g.drawEllipse(r, 1.0f);

        // Ring: track + level arc from the top, clockwise.
        const auto ring = r.reduced(3.5f);
        const float rad = ring.getWidth() * 0.5f;
        juce::Path track; track.addCentredArc(ring.getCentreX(), ring.getCentreY(), rad, rad, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
        g.setColour(juce::Colour(0xff2a2e37));
        g.strokePath(track, juce::PathStrokeType(3.0f));
        const float lv = mutedShown_ ? 0.0f : (clipShown_ ? 1.0f : level_);
        if (lv > 0.01f) {
            // Meter is -60..0 dBFS: amber from -6 dB (0.9), red at the top / when clipping.
            const auto col = clipShown_ ? P::danger() : lv > 0.9f ? P::synth() : P::meter();
            juce::Path arc; arc.addCentredArc(ring.getCentreX(), ring.getCentreY(), rad, rad, 0.0f, 0.0f, juce::MathConstants<float>::twoPi * lv, true);
            g.setColour(col);
            g.strokePath(arc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        drawSpeakerIcon(g, r.reduced(r.getWidth() * 0.31f), mutedShown_);
        // Small notch, bottom right: hold for the volume.
        g.setColour(P::dim());
        juce::Path notch;
        const float nx = r.getRight() - r.getWidth() * 0.2f, ny = r.getBottom() - r.getHeight() * 0.2f;
        notch.addTriangle(nx - 3.5f, ny - 1.5f, nx + 3.5f, ny - 1.5f, nx, ny + 2.5f);
        g.fillPath(notch);
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::button,
            juce::AccessibilityActions()
                .addAction(juce::AccessibilityActionType::press, [this] { if (onTap) onTap(); })
                .addAction(juce::AccessibilityActionType::showMenu, [this] { if (onHold) onHold(); }));
    }
    void mouseDown(const juce::MouseEvent& e) override {
        held_ = false;
        if (e.mods.isPopupMenu()) { held_ = true; if (onHold) onHold(); return; }
        const auto token = ++pressToken_;
        juce::Component::SafePointer<VolumeButton> self(this);
        juce::Timer::callAfterDelay(400, [self, token] {
            if (self == nullptr || self->pressToken_ != token || !self->isMouseButtonDown()) return;
            self->held_ = true;
            if (self->onHold) self->onHold();
        });
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        // Any movement cancels the hold (a slow scroll mustn't open the volume pop-up);
        // past the slop it's a scroll, so no tap either.
        if (e.getScreenPosition().getDistanceFrom(e.getMouseDownScreenPosition()) > 3) ++pressToken_;
        if (!tap::stayedPut(e)) held_ = true;
    }
    void mouseUp(const juce::MouseEvent& e) override {
        ++pressToken_;
        if (!held_ && tap::isTap(e) && getLocalBounds().contains(e.getPosition()) && onTap) onTap();
        held_ = false;
    }

private:
    int pressToken_ = 0;
    bool held_ = false;
    PluginProcessor& p_;
    float level_ = 0.0f;
    juce::uint32 clipUntil_ = 0;
    bool clipShown_ = false, mutedShown_ = false;
};

// ---------------------------------------------------------------------------
// NavButton: ‹ or › beside the sound's name; steps to the previous / next
// sound in the same family, like patch down / up on a pedal (G26).
class SimpleView::NavButton : public juce::Component {
public:
    explicit NavButton(int dir) : dir_(dir) {
        setTitle(dir < 0 ? "Previous sound" : "Next sound");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setMouseClickGrabsKeyboardFocus(false);
    }
    std::function<void(int)> onStep;
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(isMouseButtonDown() ? P::border2() : P::surface()); g.fillRoundedRectangle(r, 12.0f);
        g.setColour(P::border2()); g.drawRoundedRectangle(r, 12.0f, 1.0f);
        const auto c = r.getCentre();
        juce::Path p;
        const float w = 4.5f * static_cast<float>(dir_), h = 7.0f;
        p.startNewSubPath(c.x - w, c.y - h); p.lineTo(c.x + w, c.y); p.lineTo(c.x - w, c.y + h);
        g.setColour(P::text());
        g.strokePath(p, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void mouseDown(const juce::MouseEvent&) override { repaint(); }
    void mouseUp(const juce::MouseEvent& e) override { repaint(); if (tap::isTap(e) && onStep) onStep(dir_); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::button,
            juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press, [this] { if (onStep) onStep(dir_); }));
    }
private:
    int dir_;
};

// ---------------------------------------------------------------------------
// VolumeDrop: the volume slider in a small panel under the header. Covers the
// whole screen while open so a tap anywhere else closes it.
class SimpleView::VolumeDrop : public juce::Component {
public:
    explicit VolumeDrop(juce::Component& slider) : slider_(slider) {
        addAndMakeVisible(slider_);
        setInterceptsMouseClicks(true, true);
        setMouseClickGrabsKeyboardFocus(false);
    }
    void place(juce::Rectangle<int> panel) { panel_ = panel; slider_.setBounds(panel.reduced(10)); repaint(); }
    void paint(juce::Graphics& g) override {
        g.setColour(juce::Colours::black.withAlpha(0.25f));
        g.fillAll();
        juce::DropShadow(juce::Colours::black.withAlpha(0.6f), 16, {0, 4}).drawForRectangle(g, panel_);
        g.setColour(P::surface()); g.fillRoundedRectangle(panel_.toFloat(), 16.0f);
        g.setColour(P::border2()); g.drawRoundedRectangle(panel_.toFloat().reduced(0.5f), 16.0f, 1.0f);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (tap::isTap(e) && !panel_.contains(e.getMouseDownPosition())) setVisible(false);
    }

private:
    juce::Component& slider_;
    juce::Rectangle<int> panel_;
};

// ---------------------------------------------------------------------------
// VolumePill: speaker (tap = mute) + volume bar that is also the live output
// meter + the set level in dB. Muted: crossed speaker, greyed value.
class SimpleView::VolumePill : public juce::Component {
public:
    explicit VolumePill(PluginProcessor& p) : p_(p) {
        setMouseClickGrabsKeyboardFocus(false);
        setViewportIgnoreDragFlag(true);
    }
    void setLevel(float meter01, float peak01) {
        if (std::abs(meter01 - level_) > 0.004f || std::abs(peak01 - peak_) > 0.004f || p_.isOutputSilenced() != mutedShown_) {
            level_ = meter01; peak_ = peak01; mutedShown_ = p_.isOutputSilenced(); repaint();
        }
    }
    void paint(juce::Graphics& g) override {
        const bool muted = p_.isOutputSilenced();
        mutedShown_ = muted;
        auto r = getLocalBounds();
        g.setColour(P::surface()); g.fillRoundedRectangle(r.toFloat(), r.getHeight() * 0.5f);
        g.setColour(P::border2()); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), r.getHeight() * 0.5f, 1.0f);

        auto icon = r.removeFromLeft(r.getHeight()).reduced(4);
        g.setColour(muted ? juce::Colour(0xff2a2e37) : juce::Colour(0xff1f2a22));
        g.fillEllipse(icon.toFloat());
        drawSpeaker(g, icon.toFloat().reduced(8.0f), muted);

        auto text = r.removeFromRight(46);
        auto bar = r.reduced(6, 0).withSizeKeepingCentre(r.getWidth() - 12, 8).toFloat();
        bar_ = bar.toNearestInt();
        g.setColour(juce::Colour(0xff2a2e37)); g.fillRoundedRectangle(bar, 4.0f);
        if (!muted) {
            g.setColour(P::meter().withAlpha(0.85f));
            g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * level_), 4.0f);
            g.setColour(juce::Colour(0xffc9f3d6));
            g.fillRect(bar.getX() + bar.getWidth() * peak_, bar.getY(), 2.0f, bar.getHeight());
        }
        const float pos = volumeToPos(p_.outputVolumeDb());
        const float tx = bar.getX() + bar.getWidth() * pos;
        g.setColour(P::surface()); g.fillRoundedRectangle(tx - 5.0f, bar.getCentreY() - 12.0f, 10.0f, 24.0f, 4.0f);
        g.setColour(muted ? P::dim() : P::text());
        g.fillRoundedRectangle(tx - 3.0f, bar.getCentreY() - 10.0f, 6.0f, 20.0f, 3.0f);

        g.setFont(font(12.0f));
        g.setColour(muted ? P::dim() : P::text2());
        const auto db = p_.outputVolumeDb();
        const juce::String s = (db > 0 ? "+" : "") + juce::String(db, 0) + " dB";
        g.drawText(s, text.withTrimmedRight(10), juce::Justification::centredRight);
        if (muted) {
            g.setColour(P::dim());
            const float w = juce::GlyphArrangement::getStringWidth(font(12.0f), s);
            g.drawLine(static_cast<float>(text.getRight() - 10) - w, static_cast<float>(text.getCentreY()),
                       static_cast<float>(text.getRight() - 10), static_cast<float>(text.getCentreY()), 1.0f);
        }
    }
    // The bar follows a sideways drag; a tap sets it on release; the speaker
    // toggles on a tap's release. A press alone changes nothing (G26).
    void mouseDown(const juce::MouseEvent& e) override { dragging_ = e.x >= getHeight(); }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging_ && !tap::stayedPut(e) && std::abs(e.getDistanceFromDragStartX()) >= std::abs(e.getDistanceFromDragStartY()))
            setFromX(e.x);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        const bool wasBar = dragging_;
        dragging_ = false;
        if (!tap::isTap(e)) return;
        if (!wasBar) {
            // Muted by feedback safety: tapping the speaker plays through it anyway (G25a).
            if (p_.isSafetyMuted() && !p_.isOutputMuted() && p_.feedbackSafety() != nullptr) p_.feedbackSafety()->overrideSpeaker();
            else p_.setOutputMuted(!p_.isOutputMuted());
            repaint();
        } else {
            setFromX(e.getMouseDownX());
        }
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.x >= getHeight()) { p_.setOutputVolumeDb(0.0f); repaint(); }
    }

private:
    // Volume -60..+6 dB mapped so 0 dB sits at ~82% (more room for fine control near unity).
    static float volumeToPos(float db) { return juce::jlimit(0.0f, 1.0f, std::pow((db + 60.0f) / 66.0f, 2.0f)); }
    static float posToVolume(float pos) { return std::sqrt(juce::jlimit(0.0f, 1.0f, pos)) * 66.0f - 60.0f; }
    void setFromX(int x) {
        if (bar_.getWidth() <= 0) return;
        const float pos = (static_cast<float>(x) - static_cast<float>(bar_.getX())) / static_cast<float>(bar_.getWidth());
        p_.setOutputVolumeDb(std::round(posToVolume(pos) * 2.0f) / 2.0f);
        repaint();
    }
    static void drawSpeaker(juce::Graphics& g, juce::Rectangle<float> r, bool muted) { drawSpeakerIcon(g, r, muted); }
    PluginProcessor& p_;
    float level_ = 0.0f, peak_ = 0.0f;
    bool mutedShown_ = false;
    bool dragging_ = false;
    juce::Rectangle<int> bar_;
};

// ---------------------------------------------------------------------------
// Settings overlay (the sliders button, top right).
class SimpleView::SettingsOverlay : public juce::Component {
public:
    SettingsOverlay(PluginProcessor& p, std::function<void()> openClassic, std::function<void()> close)
        : p_(p), openClassic_(std::move(openClassic)), close_(std::move(close)) {
        setWantsKeyboardFocus(true);
        content_.addChildComponent(welcomeBtn_);   // the cards are for the standalone app
        welcomeBtn_.setVisible(p_.wrapperType == juce::AudioProcessor::wrapperType_Standalone);
        welcomeBtn_.onClick = [this] { if (onShowWelcome) onShowWelcome(); };
        addToggle(limiter_, "Ear-safe limiter", p_.limiterEnabled(),
                  [this](bool on) { p_.setLimiterEnabled(on); });
        addToggle(midi_, "Use a MIDI foot controller (after restart)", p_.appPreferences().midiEnabled(),
                  [this](bool on) { p_.appPreferences().setMidiEnabled(on); });
        // Feedback safety (G25a), developer setting: standalone app only.
        addToggle(autoMute_, "Auto-mute on speaker (when the mic can hear it)", true, [this](bool on) {
            if (auto* fs = p_.feedbackSafety()) fs->setAutoMuteEnabled(on);
        });
#if JUCE_IOS
        addToggle(keepAwake_, "Keep the screen on while the app is open", p_.appPreferences().keepScreenOn(), [this](bool on) {
            p_.appPreferences().setKeepScreenOn(on);
            juce::Desktop::getInstance().setScreenSaverEnabled(!on);
        });
#endif
        addToggle(adaptive_, "Auto trigger: catch soft plucks (follows how hard you play)",
                  p_.appPreferences().adaptiveTrigger(), [this](bool on) {
            p_.appPreferences().setAdaptiveTrigger(on);
            p_.graph().setOnsetAdaptive(on);
        });
        addToggle(syllables_, "Split words into syllables", p_.appPreferences().talkSyllables(),
                  [this](bool on) { p_.appPreferences().setTalkSyllables(on); });
        addToggle(oneWord_, "Speak one word at a time", p_.appPreferences().talkOneWordAtATime(),
                  [this](bool on) { p_.appPreferences().setTalkOneWordAtATime(on); });
#if !JUCE_IOS
        addToggle(piper_, "Use the older Piper voice (phoneme slicing)", p_.appPreferences().talkUsePiper(),
                  [this](bool on) { p_.appPreferences().setTalkUsePiper(on); });
#endif
        // Ask the AI: which AI answers first, then which others to try.
        auto& prefs = p_.appPreferences();
        styleBox(first_);
        first_.addItem("Apple Intelligence (on this device)", 1);
        first_.addItem("Claude (online)", 2);
        first_.addItem("Ollama (local app)", 3);
        first_.setSelectedId(prefs.aiFirst() == "claude" ? 2 : prefs.aiFirst() == "ollama" ? 3 : 1, juce::dontSendNotification);
        first_.onChange = [this] {
            p_.appPreferences().setAiFirst(first_.getSelectedId() == 2 ? "claude" : first_.getSelectedId() == 3 ? "ollama" : "apple");
            aiChanged();
        };
        addToggle(useApple_, "Apple Intelligence", prefs.aiUse("apple"), [this](bool on) { p_.appPreferences().setAiUse("apple", on); aiChanged(); });
        addToggle(useClaude_, "Claude", prefs.aiUse("claude"), [this](bool on) { p_.appPreferences().setAiUse("claude", on); aiChanged(); });
        addToggle(useOllama_, "Ollama", prefs.aiUse("ollama"), [this](bool on) { p_.appPreferences().setAiUse("ollama", on); aiChanged(); });
        styleBox(claudeModel_);
        claudeModel_.addItem("Claude Opus 5.5 (smartest)", 1);
        claudeModel_.addItem("Claude Sonnet 5.5 (fast)", 2);
        claudeModel_.addItem("Claude Haiku 5.5 (fastest, cheapest)", 3);
        const auto cm = prefs.claudeModel();
        claudeModel_.setSelectedId(cm == "claude-sonnet-5-5" ? 2 : cm == "claude-haiku-5-5" ? 3 : 1, juce::dontSendNotification);
        claudeModel_.onChange = [this] {
            static const char* ids[] = {"claude-opus-5-5", "claude-sonnet-5-5", "claude-haiku-5-5"};
            p_.appPreferences().setClaudeModel(ids[juce::jlimit(1, 3, claudeModel_.getSelectedId()) - 1]);
            aiChanged();
        };
        claudeKey_.setPasswordCharacter(static_cast<juce::juce_wchar>(0x2022));
        claudeKey_.setTextToShowWhenEmpty("Claude API key (sk-ant-...)", P::dim());
        claudeKey_.setFont(font(14.0f));
        claudeKey_.setIndents(10, 10);
        claudeKey_.setColour(juce::TextEditor::backgroundColourId, P::surface());
        claudeKey_.setColour(juce::TextEditor::outlineColourId, P::border2());
        claudeKey_.setColour(juce::TextEditor::textColourId, P::text());
        claudeKey_.setText(juce::String(prefs.anthropicApiKey()), false);
        auto saveKey = [this] {
            const auto k = claudeKey_.getText().trim().toStdString();
            if (k != p_.appPreferences().anthropicApiKey()) { p_.appPreferences().setAnthropicApiKey(k); aiChanged(); }
        };
        claudeKey_.onReturnKey = saveKey;
        claudeKey_.onFocusLost = saveKey;
        styleBox(ollamaModel_);
        ollamaModel_.onChange = [this] {
            const int id = ollamaModel_.getSelectedId();
            p_.appPreferences().setOllamaModel(id <= 1 ? std::string() : ollamaModels_[static_cast<std::size_t>(id - 2)]);
            aiChanged();
        };
        for (auto* c : std::initializer_list<juce::Component*>{&first_, &claudeModel_, &claudeKey_, &ollamaModel_})
            content_.addAndMakeVisible(*c);

        content_.addAndMakeVisible(classic_);
        content_.addAndMakeVisible(export_);
        export_.onClick = [this] { exportRatings(); };
        classic_.onClick = [this] { if (openClassic_) openClassic_(); };
        content_.addAndMakeVisible(licence_);
        licence_.onClick = [] { showContentLicenceText(); };
        done_.onClick = [this] { if (close_) close_(); };
        addAndMakeVisible(done_);
        content_.paintFn = [this](juce::Graphics& g) { paintContent(g); };
        viewport_.setViewedComponent(&content_, false);
        viewport_.setScrollBarsShown(true, false);
        viewport_.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::nonHover);
        addAndMakeVisible(viewport_);
    }

    // Each time Settings opens: fresh status, installed Ollama models.
    void visibilityChanged() override {
        if (!isVisible()) return;
        ratedCount_ = static_cast<int>(p_.appPreferences().soundRatings().size());
        const auto* fs = p_.feedbackSafety();
        autoMute_.setVisible(fs != nullptr);
        if (fs != nullptr) autoMute_.setToggleState(fs->autoMuteEnabled(), juce::dontSendNotification);
        resized();
        refreshOllamaModels();
        refreshStatus();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(P::bg());
        g.setColour(P::text()); g.setFont(font(22.0f, true));
        g.drawText("Settings", getLocalBounds().reduced(16, 8).removeFromTop(44), juce::Justification::centredLeft);
    }
    void resized() override {
        auto top = getLocalBounds().reduced(16, 8).removeFromTop(44);
        done_.setBounds(top.removeFromRight(70));
        viewport_.setBounds(getLocalBounds().withTrimmedTop(60));
        const int w = viewport_.getWidth() - 8;
        auto r = juce::Rectangle<int>(16, 0, w - 32, 4000);
        const int y0 = r.getY();
        ratingsLabel_ = r.removeFromTop(20);
        export_.setBounds(r.removeFromTop(44).removeFromLeft(200).reduced(0, 4));
        ratingsNote_ = r.removeFromTop(20);
        r.removeFromTop(18);
        if (welcomeBtn_.isVisible()) {
            helpLabel_ = r.removeFromTop(20);
            welcomeBtn_.setBounds(r.removeFromTop(44).removeFromLeft(240).reduced(0, 4));
            r.removeFromTop(18);
        } else helpLabel_ = {};
        sectionLabel_ = r.removeFromTop(20);
        limiter_.setBounds(r.removeFromTop(44));
        midi_.setBounds(r.removeFromTop(44));
        r.removeFromTop(18);
        aiLabel_ = r.removeFromTop(20);
        aiNote_ = r.removeFromTop(36);
        firstLabel_ = r.removeFromTop(20);
        first_.setBounds(r.removeFromTop(38));
        r.removeFromTop(8);
        alsoLabel_ = r.removeFromTop(20);
        auto statusRow = [&](juce::ToggleButton& b, juce::Rectangle<int>& status) {
            b.setBounds(r.removeFromTop(36));
            status = r.removeFromTop(18).withTrimmedLeft(30);
        };
        statusRow(useApple_, appleStatus_);
        r.removeFromTop(4);
        statusRow(useClaude_, claudeStatus_);
        r.removeFromTop(4);
        claudeModel_.setBounds(r.removeFromTop(36).withTrimmedLeft(30));
        r.removeFromTop(6);
        claudeKey_.setBounds(r.removeFromTop(36).withTrimmedLeft(30));
        r.removeFromTop(8);
        statusRow(useOllama_, ollamaStatus_);
        r.removeFromTop(4);
        ollamaModel_.setBounds(r.removeFromTop(36).withTrimmedLeft(30));
        r.removeFromTop(18);
        talkLabel_ = r.removeFromTop(20);
        syllables_.setBounds(r.removeFromTop(44));
        oneWord_.setBounds(r.removeFromTop(44));
        if (piper_.isVisible()) piper_.setBounds(r.removeFromTop(44));
        r.removeFromTop(18);
        advancedLabel_ = r.removeFromTop(20);
        if (autoMute_.isVisible()) autoMute_.setBounds(r.removeFromTop(44));
        adaptive_.setBounds(r.removeFromTop(44));
        if (keepAwake_.isVisible()) keepAwake_.setBounds(r.removeFromTop(44));
        classic_.setBounds(r.removeFromTop(44));
        classicNote_ = r.removeFromTop(34).withTrimmedTop(4);
        aboutLabel_ = r.removeFromTop(24);
        licenceLabel_ = r.removeFromTop(42).withTrimmedTop(2);
        licence_.setBounds(r.removeFromTop(44));
        content_.setSize(w, r.getY() - y0 + 24);
    }

private:
    struct Content : juce::Component {
        std::function<void(juce::Graphics&)> paintFn;
        void paint(juce::Graphics& g) override { if (paintFn) paintFn(g); }
    };
    void paintContent(juce::Graphics& g) {
        g.setFont(font(12.0f, true)); g.setColour(P::muted());
        g.drawText("YOUR RATINGS", ratingsLabel_, juce::Justification::centredLeft);
        g.drawText("HELP", helpLabel_, juce::Justification::centredLeft);
        g.drawText("OUTPUT AND PEDAL", sectionLabel_, juce::Justification::centredLeft);
        {
            const int n = ratedCount_;
            g.setFont(font(12.5f)); g.setColour(P::dim());
            g.drawText(n == 0 ? juce::String("Rate a sound from its ") + juce::String::fromUTF8("\xe2\x80\xa6") + " menu."
                              : juce::String(n) + (n == 1 ? " sound rated." : " sounds rated.") + " Export sends them as one file.",
                       ratingsNote_, juce::Justification::centredLeft, true);
            g.setFont(font(12.0f, true)); g.setColour(P::muted());
        }
        g.drawText("ASK THE AI", aiLabel_, juce::Justification::centredLeft);
        g.drawText("TALK (NEXT PHRASE)", talkLabel_, juce::Justification::centredLeft);
        g.drawText("ADVANCED", advancedLabel_, juce::Justification::centredLeft);
        g.setFont(font(12.5f)); g.setColour(P::dim());
        g.drawFittedText("The AI's reply becomes the words you pluck. If the first choice can't answer, "
                         "the others switched on below are tried in order.", aiNote_, juce::Justification::topLeft, 2);
        g.setColour(P::text2()); g.setFont(font(13.0f));
        g.drawText("Ask first", firstLabel_, juce::Justification::centredLeft);
        g.drawText("If it can't answer, also try", alsoLabel_, juce::Justification::centredLeft);
        auto status = [&](juce::Rectangle<int> r, const StatusLine& s) {
            g.setColour(s.ok ? P::meter() : P::muted()); g.setFont(font(12.0f));
            g.drawText(s.text, r, juce::Justification::centredLeft, true);
        };
        status(appleStatus_, apple_);
        status(claudeStatus_, claude_);
        status(ollamaStatus_, ollama_);
        g.setFont(font(12.0f)); g.setColour(P::dim());
        g.drawFittedText("The original screen with all 15 scenes, for the presentation.",
                         classicNote_, juce::Justification::topLeft, 2);
        g.drawText("Guitar Speech " + juce::String(JucePlugin_VersionString), aboutLabel_,
                   juce::Justification::centredLeft);
        g.setFont(font(11.5f)); g.setColour(P::dim());
        g.drawFittedText("Shipped sounds are licensed for your music. You may not redistribute the kits or source recordings. Read the full draft licence below or from any kit's menu.", licenceLabel_, juce::Justification::topLeft, 2);
    }
    void aiChanged() { p_.applyAiSettings(); refreshStatus(); }
    void refreshStatus() {
        const auto a = ai::AppleLlmClient::availability();
        apple_ = {juce::String(ai::AppleLlmClient::availabilityText(a)), a == ai::AppleLlmClient::Available};
        const bool key = !p_.appPreferences().anthropicApiKey().empty();
        claude_ = {key ? juce::String("Key set (answers need the internet)") : juce::String("Needs an API key from console.anthropic.com"), key};
        ollama_ = ollamaModels_.empty() ? StatusLine{"Not running, or no models installed (ollama.com)", false}
                                        : StatusLine{juce::String(static_cast<int>(ollamaModels_.size())) + " models installed", true};
        content_.repaint();
    }
    void refreshOllamaModels() {
        ollamaModels_ = ai::OllamaClient::listInstalledModels(p_.httpTransport(), p_.appPreferences().ollamaEndpoint());
        ollamaModel_.clear(juce::dontSendNotification);
        ollamaModel_.addItem("Pick automatically", 1);
        const auto want = p_.appPreferences().ollamaModel();
        int sel = 1;
        for (std::size_t i = 0; i < ollamaModels_.size(); ++i) {
            ollamaModel_.addItem(juce::String(ollamaModels_[i]), static_cast<int>(i) + 2);
            if (ollamaModels_[i] == want) sel = static_cast<int>(i) + 2;
        }
        ollamaModel_.setSelectedId(sel, juce::dontSendNotification);
    }
    void addToggle(juce::ToggleButton& b, const juce::String& text, bool on, std::function<void(bool)> f) {
        b.setButtonText(text);
        b.setToggleState(on, juce::dontSendNotification);
        b.setColour(juce::ToggleButton::textColourId, P::text());
        b.setColour(juce::ToggleButton::tickColourId, P::meter());
        b.onClick = [&b, f] { f(b.getToggleState()); };
        content_.addAndMakeVisible(b);
    }
    static void styleBox(juce::ComboBox& c) {
        c.setColour(juce::ComboBox::backgroundColourId, P::surface());
        c.setColour(juce::ComboBox::outlineColourId, P::border2());
        c.setColour(juce::ComboBox::textColourId, P::text());
        c.setColour(juce::ComboBox::arrowColourId, P::text2());
    }
    struct StatusLine { juce::String text; bool ok = false; };

    // One JSON file with every rating, this install's random id and the app
    // version; shared (iPhone: Messages, Mail, AirDrop) or saved (Mac).
    void exportRatings() {
        auto& prefs = p_.appPreferences();
        const auto ratings = prefs.soundRatings();
        if (ratings.empty()) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "No ratings yet",
                juce::String("Rate a sound from its ") + juce::String::fromUTF8("\xe2\x80\xa6") + " menu first.");
            return;
        }
        juce::Array<juce::var> list;
        for (const auto& r : ratings) {
            auto* o = new juce::DynamicObject();
            o->setProperty("key", r.key); o->setProperty("name", r.name); o->setProperty("kind", r.kind);
            o->setProperty("stars", r.stars); o->setProperty("note", r.note); o->setProperty("at", r.at);
            list.add(juce::var(o));
        }
        auto* root = new juce::DynamicObject();
        root->setProperty("format", "guitar-speak-ratings/1");
        root->setProperty("app", juce::String(JucePlugin_Name) + " " + JucePlugin_VersionString);
#if JUCE_IOS
        root->setProperty("platform", "iPhone");
#else
        root->setProperty("platform", "Mac");
#endif
        root->setProperty("installId", prefs.installId());
        root->setProperty("exportedAt", juce::Time::getCurrentTime().toISO8601(true));
        root->setProperty("ratings", list);
        const auto json = juce::JSON::toString(juce::var(root), false);
        const auto fileName = "Guitar Speech ratings " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H%M") + ".json";
#if JUCE_IOS || JUCE_ANDROID
        auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(fileName);
        if (!f.replaceWithText(json)) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Couldn't export", "The ratings file couldn't be written.");
            return;
        }
        shareBox_ = juce::ContentSharer::shareFilesScoped({ juce::URL(f) }, [](bool, const juce::String&) {}, this);
#else
        chooser_ = std::make_unique<juce::FileChooser>("Save your ratings",
            juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(fileName), "*.json");
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [json](const juce::FileChooser& fc) {
            const auto out = fc.getResult();
            if (out != juce::File() && !out.replaceWithText(json))
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Couldn't export",
                                                       "The ratings file couldn't be saved there.");
        });
#endif
    }

    PluginProcessor& p_;
    std::function<void()> openClassic_, close_;
    juce::Viewport viewport_;
    Content content_;
    juce::ToggleButton limiter_, midi_, syllables_, oneWord_, piper_, autoMute_, adaptive_, keepAwake_;
    juce::ToggleButton useApple_, useClaude_, useOllama_;
    juce::ComboBox first_, claudeModel_, ollamaModel_;
    tap::TextBox claudeKey_;
    std::vector<std::string> ollamaModels_;
    StatusLine apple_, claude_, ollama_;
    juce::TextButton classic_ {"Full plugin screen"}, licence_ {"Read content licence"}, done_ {"Done"};
    juce::TextButton export_ {juce::String::fromUTF8("Export ratings\xe2\x80\xa6")};
    juce::TextButton welcomeBtn_ {"Show the welcome cards"};
    juce::Rectangle<int> helpLabel_;
public:
    std::function<void()> onShowWelcome;
private:
    juce::ScopedMessageBox shareBox_;
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::Rectangle<int> ratingsLabel_, ratingsNote_;
    int ratedCount_ = 0;
    juce::Rectangle<int> sectionLabel_, talkLabel_, advancedLabel_, classicNote_, aboutLabel_, licenceLabel_;
    juce::Rectangle<int> aiLabel_, aiNote_, firstLabel_, alsoLabel_, appleStatus_, claudeStatus_, ollamaStatus_;
};

// Families of sounds (G26): a colour and a small icon each.
juce::Colour familyColour(SoundGroup g) {
    switch (g) {
        case SoundGroup::Instruments: return SimpleView::Palette::instrument();
        case SoundGroup::Voices:      return SimpleView::Palette::voice();
        case SoundGroup::Effects:     return SimpleView::Palette::effect();
        case SoundGroup::None:        break;
    }
    return SimpleView::Palette::muted();
}
// Instruments: a quaver. Voices: a speech bubble. Effects: a sparkle.
void drawFamilyIcon(juce::Graphics& g, juce::Rectangle<float> b, SoundGroup grp, juce::Colour c) {
    if (grp == SoundGroup::None) return;
    b = b.withSizeKeepingCentre(std::min(b.getWidth(), b.getHeight()), std::min(b.getWidth(), b.getHeight()));
    const float s = b.getWidth();
    g.setColour(c);
    if (grp == SoundGroup::Instruments) {
        const auto head = juce::Rectangle<float>(b.getX() + s * 0.12f, b.getY() + s * 0.62f, s * 0.42f, s * 0.32f);
        g.fillEllipse(head);
        const float sx = head.getRight() - s * 0.07f;
        g.fillRect(sx, b.getY() + s * 0.08f, s * 0.09f, s * 0.70f);
        juce::Path flag;
        flag.startNewSubPath(sx, b.getY() + s * 0.08f);
        flag.quadraticTo(sx + s * 0.40f, b.getY() + s * 0.20f, sx + s * 0.30f, b.getY() + s * 0.48f);
        g.strokePath(flag, juce::PathStrokeType(s * 0.09f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    } else if (grp == SoundGroup::Voices) {
        const auto bub = juce::Rectangle<float>(b.getX() + s * 0.06f, b.getY() + s * 0.10f, s * 0.88f, s * 0.62f);
        juce::Path pth;
        pth.addRoundedRectangle(bub, s * 0.20f);
        pth.startNewSubPath(bub.getX() + s * 0.22f, bub.getBottom() - 1.0f);
        pth.lineTo(bub.getX() + s * 0.16f, b.getBottom() - s * 0.04f);
        pth.lineTo(bub.getX() + s * 0.46f, bub.getBottom() - 1.0f);
        pth.closeSubPath();
        g.fillPath(pth);
    } else {
        const auto ctr = b.getCentre();
        juce::Path star;
        const float r1 = s * 0.48f, r0 = s * 0.12f;
        for (int i = 0; i < 8; ++i) {
            const float a = juce::MathConstants<float>::pi * 0.25f * static_cast<float>(i) - juce::MathConstants<float>::halfPi;
            const float rr = (i % 2 == 0) ? r1 : r0;
            const auto pt = juce::Point<float>(ctr.x + rr * std::cos(a), ctr.y + rr * std::sin(a));
            if (i == 0) star.startNewSubPath(pt); else star.lineTo(pt);
        }
        star.closeSubPath();
        g.fillPath(star);
    }
}

// What a kit is, on its badge: Drums, Instrument, or Sounds (effects, voices).
// v2 kits say (kitType); older ones count: mostly pitched sounds = an instrument.
juce::String kitBadgeOf(const Pack& p) {
    const auto t = p.kitType();
    if (t == "drums") return "Drums";
    if (t == "melodic") return "Instrument";
    std::size_t pitched = 0;
    for (const auto& k : p.sounds) if (k.followPitch) ++pitched;
    return !p.sounds.empty() && pitched * 2 > p.sounds.size() ? "Instrument" : "Sounds";
}

// Kits that ship with the app: assets/kits and its folders (Drums,
// Instruments: the Speak Kits v2 set), sorted by name. Manifests only.
namespace {
std::vector<Pack> builtInKits() {
    std::vector<Pack> out;
    const auto dir = AssetLocator::kitsDirectory();
    if (dir.empty() || !juce::File(dir).isDirectory()) return out;
    juce::Array<juce::File> folders { juce::File(dir) };
    for (const auto& sub : juce::File(dir).findChildFiles(juce::File::findDirectories, false))
        folders.add(sub);
    for (const auto& f : folders) {
        auto kits = PackStore(f).list(Pack::Mode::Kit);
        std::move(kits.begin(), kits.end(), std::back_inserter(out));
    }
    std::sort(out.begin(), out.end(), [](const Pack& a, const Pack& b) {
        return juce::String(a.name).compareNatural(juce::String(b.name)) < 0;
    });
    return out;
}
} // namespace

// Talk box mouth pad (G12a): across = vowel (EE EH AH OH OO), up = mouth open.
// Touching it takes the mouth over (manual); "Auto" hands it back to picking.
// Its own component so a drag here moves the mouth, never the iPhone page.
class SimpleView::TalkPad : public juce::Component, private juce::Timer {
public:
    explicit TalkPad(PluginProcessor& p) : p_(p) {
        setViewportIgnoreDragFlag(true);
        setTitle("Talk box mouth");
        setDescription("Drag across for the vowel, up to open the mouth");
    }
    void visibilityChanged() override { if (isVisible()) startTimerHz(30); else stopTimer(); }
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff15171c)); g.fillRoundedRectangle(r, 10.0f);
        g.setColour(P::border()); g.drawRoundedRectangle(r.reduced(0.5f), 10.0f, 1.0f);
        const auto pad = padArea_();
        static const char* vowels[5] = {"EE", "EH", "AH", "OH", "OO"};
        g.setFont(font(11.0f));
        for (int i = 0; i < 5; ++i) {
            const float x = pad.getX() + pad.getWidth() * static_cast<float>(i) / 4.0f;
            g.setColour(juce::Colour(0xff2a2e37));
            g.drawVerticalLine(juce::roundToInt(x), pad.getY(), pad.getBottom());
            g.setColour(P::muted());
            g.drawText(vowels[i], juce::Rectangle<float>(x - 16.0f, pad.getBottom() + 2.0f, 32.0f, 14.0f), juce::Justification::centred);
        }
        g.setColour(P::dim());
        g.drawText("open", juce::Rectangle<float>(pad.getX() + 4.0f, pad.getY(), 60.0f, 14.0f), juce::Justification::centredLeft);
        g.drawText("closed", juce::Rectangle<float>(pad.getX() + 4.0f, pad.getBottom() - 14.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
        // Auto chip.
        const bool autoOn = !p_.talkMouthManual();
        const auto chip = autoChip_();
        g.setColour(autoOn ? P::synth() : P::surface()); g.fillRoundedRectangle(chip, 8.0f);
        g.setColour(autoOn ? P::synth() : P::border2()); g.drawRoundedRectangle(chip, 8.0f, 1.2f);
        g.setColour(autoOn ? P::bg() : P::text2()); g.setFont(font(12.0f, autoOn));
        g.drawText(autoOn ? "Auto: picking" : "Auto", chip, juce::Justification::centred);
        // The mouth now.
        const float v = p_.talkVowelNow(), o = p_.talkOpenNow();
        const juce::Point<float> c(pad.getX() + pad.getWidth() * v, pad.getBottom() - pad.getHeight() * o);
        g.setColour(P::synth().withAlpha(0.25f)); g.fillEllipse(juce::Rectangle<float>(28.0f, 28.0f).withCentre(c));
        g.setColour(P::synth()); g.fillEllipse(juce::Rectangle<float>(14.0f, 14.0f).withCentre(c));
    }
    void mouseDown(const juce::MouseEvent& e) override {
        onChip_ = autoChip_().expanded(4.0f).contains(e.position);
        if (!onChip_) { p_.beginTalkMouthGesture(); move_(e.position); }
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (!onChip_) move_(e.position); }
    void mouseUp(const juce::MouseEvent& e) override {
        if (onChip_ && tap::isTap(e) && autoChip_().expanded(4.0f).contains(e.position))
            p_.setTalkMouth(p_.talkVowelNow(), p_.talkOpenNow(), false);
        else if (!onChip_) p_.endTalkMouthGesture();
        onChip_ = false;
        repaint();
    }
private:
    juce::Rectangle<float> padArea_() const { return getLocalBounds().toFloat().reduced(14.0f, 10.0f).withTrimmedBottom(14.0f); }
    juce::Rectangle<float> autoChip_() const {
        const auto b = getLocalBounds().toFloat();
        if (getHeight() < 100)   // short pad: the chip sits on the label row, clear of the drag area
            return { b.getRight() - 96.0f, b.getBottom() - 22.0f, 88.0f, 18.0f };
        return { b.getRight() - 118.0f, b.getY() + 8.0f, 110.0f, 24.0f };
    }
    void move_(juce::Point<float> pt) {
        const auto pad = padArea_();
        const float v = juce::jlimit(0.0f, 1.0f, (pt.x - pad.getX()) / std::max(1.0f, pad.getWidth()));
        const float o = juce::jlimit(0.0f, 1.0f, (pad.getBottom() - pt.y) / std::max(1.0f, pad.getHeight()));
        p_.setTalkMouth(v, o, true);
        repaint();
    }
    void timerCallback() override { repaint(); }
    PluginProcessor& p_;
    bool onChip_ = false;
};

// First run (G25b), cut to the bone: three cards, one line each, Skip any time.
// 1 headphones in, 2 plug in, 3 pluck (a live meter; turns to "Got it").
class SimpleView::WelcomeOverlay : public juce::Component, private juce::Timer {
public:
    WelcomeOverlay(PluginProcessor& p, std::function<void()> done) : p_(p), done_(std::move(done)) {
        setWantsKeyboardFocus(true);
        setTitle("Welcome");
    }
    void start() { card_ = 0; heard_ = false; level_ = 0.0f; startTimerHz(30); setVisible(true); toFront(true); repaint(); }
    void paint(juce::Graphics& g) override {
        g.fillAll(P::bg().withAlpha(0.94f));
        const auto panel = panel_();
        roundedPanel(g, panel, 20.0f, P::surface(), P::border());
        auto r = panel.reduced(24, 22);
        auto dots = r.removeFromTop(10).withSizeKeepingCentre(54, 10);   // which card
        for (int i = 0; i < 3; ++i) {
            g.setColour(i == card_ ? P::talk() : P::border2());
            g.fillEllipse(static_cast<float>(dots.getX() + i * 22), static_cast<float>(dots.getY()), 10.0f, 10.0f);
        }
        r.removeFromTop(16);
        drawIcon_(g, r.removeFromTop(110).toFloat().withSizeKeepingCentre(110.0f, 110.0f));
        r.removeFromTop(14);
        static const char* titles[3] = {"Headphones in", "Plug in your guitar", "Pluck a string"};
        juce::String title = titles[card_], line;
        if (card_ == 0) line = "Or the speaker will howl.";
        else if (card_ == 1) line = "Through an audio interface or adapter.";
        else line = heard_ ? juce::String("You're set.") : juce::String("Watch the meter move.");
        if (card_ == 2 && heard_) title = "Got it";
        g.setColour(P::text()); g.setFont(font(26.0f, true));
        g.drawFittedText(title, r.removeFromTop(36), juce::Justification::centred, 1);
        g.setColour(P::text2()); g.setFont(font(15.0f));
        g.drawFittedText(line, r.removeFromTop(24), juce::Justification::centred, 1, 0.85f);
        const auto [skip, next] = buttons_();
        g.setColour(P::muted()); g.setFont(font(15.0f));
        if (card_ < 2) g.drawText("Skip", skip, juce::Justification::centred);
        roundedPanel(g, next, 12.0f, P::talk(), P::talk());
        g.setColour(P::bg()); g.setFont(font(16.0f, true));
        g.drawText(card_ < 2 ? "Next" : "Start playing", next, juce::Justification::centred);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!tap::isTap(e)) return;
        const auto [skip, next] = buttons_();
        if (next.contains(e.getPosition())) advance_();
        else if (card_ < 2 && skip.contains(e.getPosition())) finish_();
    }
    bool keyPressed(const juce::KeyPress& k) override {
        if (k == juce::KeyPress::escapeKey) { finish_(); return true; }
        if (k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey) { advance_(); return true; }
        return false;
    }
private:
    juce::Rectangle<int> panel_() const {
        const int w = std::max(0, std::min(340, getWidth() - 32)), h = std::max(0, std::min(380, getHeight() - 32));
        return getLocalBounds().withSizeKeepingCentre(w, h);
    }
    std::pair<juce::Rectangle<int>, juce::Rectangle<int>> buttons_() const {
        auto row = panel_().reduced(24, 22).removeFromBottom(48);
        auto skip = row.removeFromLeft(90);
        return {skip, row.withTrimmedLeft(10)};
    }
    void advance_() { if (card_ < 2) { ++card_; repaint(); } else finish_(); }
    void finish_() { stopTimer(); setVisible(false); if (done_) done_(); }
    void timerCallback() override {
        if (card_ != 2) return;
        const float pk = p_.getInputPeak();
        level_ = std::max(pk, level_ * 0.85f);
        if (juce::Decibels::gainToDecibels(pk, -100.0f) > -40.0f) heard_ = true;
        repaint();
    }
    void drawIcon_(juce::Graphics& g, juce::Rectangle<float> b) {
        g.setColour(P::talk());
        const juce::PathStrokeType stroke(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        const float cx = b.getCentreX(), cy = b.getCentreY();
        if (card_ == 0) {   // headphones
            juce::Path band;
            band.addCentredArc(cx, cy + 8.0f, 40.0f, 40.0f, 0.0f,
                               -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath(band, stroke);
            g.fillRoundedRectangle(cx - 50.0f, cy + 4.0f, 18.0f, 34.0f, 6.0f);
            g.fillRoundedRectangle(cx + 32.0f, cy + 4.0f, 18.0f, 34.0f, 6.0f);
        } else if (card_ == 1) {   // a jack plug and its cable
            g.fillRoundedRectangle(cx - 12.0f, cy - 6.0f, 24.0f, 40.0f, 5.0f);
            g.fillRect(cx - 4.0f, cy - 34.0f, 8.0f, 28.0f);
            g.fillEllipse(cx - 5.0f, cy - 44.0f, 10.0f, 12.0f);
            juce::Path cable; cable.startNewSubPath(cx, cy + 34.0f);
            cable.cubicTo(cx, cy + 54.0f, cx - 40.0f, cy + 40.0f, cx - 48.0f, cy + 56.0f);
            g.strokePath(cable, stroke);
        } else {   // a string that wobbles with the input, and the input meter
            const float y = cy - 14.0f, wob = 14.0f * std::min(1.0f, level_ * 8.0f);
            juce::Path s; s.startNewSubPath(b.getX(), y);
            s.quadraticTo(cx, y + wob * 2.0f, b.getRight(), y);
            g.strokePath(s, juce::PathStrokeType(3.0f));
            auto m = juce::Rectangle<float>(b.getX(), cy + 26.0f, b.getWidth(), 10.0f);
            g.setColour(juce::Colour(0xff2a2e37)); g.fillRoundedRectangle(m, 5.0f);
            const float db = juce::Decibels::gainToDecibels(level_, -60.0f);
            g.setColour(heard_ ? P::meter() : P::talk());
            g.fillRoundedRectangle(m.withWidth(m.getWidth() * juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f)), 5.0f);
        }
    }
    PluginProcessor& p_;
    std::function<void()> done_;
    int card_ = 0;
    bool heard_ = false;
    float level_ = 0.0f;
};

void SimpleView::showWelcome_() {
    if (welcome_ == nullptr) {
        welcome_ = std::make_unique<WelcomeOverlay>(processor_, [this] {
            processor_.appPreferences().setWelcomeSeen(true);
            resized();
        });
        addChildComponent(*welcome_);
    }
    if (settings_ != nullptr) settings_->setVisible(false);
    welcome_->start();
    resized();
    welcome_->grabKeyboardFocus();
}

bool SimpleView::talkBoxShown_() const {
    return currentMode() == Mode::Synth
        && processor_.synthSettingsFromParams().sound == audio::GuitarSynth::Sound::TalkBox;
}

// Rate the current sound (G26 batch 5, ratings phase 1): five stars and a
// private note, saved on this device. Tap a star to set it, the same star
// again to clear; Done or a tap outside saves and closes.
class SimpleView::RateOverlay : public juce::Component {
public:
    explicit RateOverlay(std::function<void(int, const juce::String&)> save) : save_(std::move(save)) {
        note_.setMultiLine(true, true);
        note_.setReturnKeyStartsNewLine(true);
        note_.setFont(font(15.0f));
        note_.setTextToShowWhenEmpty("Notes (only you see these)", P::dim());
        note_.setColour(juce::TextEditor::backgroundColourId, P::bg());
        note_.setColour(juce::TextEditor::outlineColourId, P::border2());
        note_.setColour(juce::TextEditor::textColourId, P::text());
        note_.onEscapeKey = [this] { finish(); };
        addAndMakeVisible(note_);
        done_.setColour(juce::TextButton::buttonColourId, P::talk());
        done_.setColour(juce::TextButton::textColourOffId, P::bg());
        done_.onClick = [this] { finish(); };
        addAndMakeVisible(done_);
    }
    void open(const juce::String& name, int stars, const juce::String& note) {
        name_ = name; stars_ = juce::jlimit(0, 5, stars);
        note_.setText(note, false);
        setVisible(true); toFront(true);
        resized(); repaint();
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black.withAlpha(0.55f));
        g.setColour(P::surface()); g.fillRoundedRectangle(panel_.toFloat(), 16.0f);
        g.setColour(P::border2()); g.drawRoundedRectangle(panel_.toFloat().reduced(0.5f), 16.0f, 1.0f);
        g.setColour(P::text()); g.setFont(font(17.0f, true));
        g.drawText(name_, title_, juce::Justification::centredLeft, true);
        for (int i = 0; i < 5; ++i) {
            const auto path = starPath(starRect(i).toFloat().reduced(3.0f));
            if (i < stars_) { g.setColour(P::star()); g.fillPath(path); }
            else { g.setColour(P::dim()); g.strokePath(path, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved)); }
        }
    }
    void resized() override {
        const int w = std::min(380, getWidth() - 32);
        const int h = std::min(250, getHeight() - 16);           // landscape with the keyboard up
        const int y = juce::jlimit(8, 70, getHeight() - h - 8);
        panel_ = juce::Rectangle<int>((getWidth() - w) / 2, y, w, h);
        auto r = panel_.reduced(18, 14);
        title_ = r.removeFromTop(30);
        r.removeFromTop(6);
        stars_r_ = r.removeFromTop(48);
        r.removeFromTop(10);
        done_.setBounds(r.removeFromBottom(40).removeFromRight(100));
        r.removeFromBottom(10);
        note_.setBounds(r);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!tap::isTap(e)) return;
        const auto p = e.getMouseDownPosition();
        for (int i = 0; i < 5; ++i)
            if (starRect(i).contains(p)) { stars_ = stars_ == i + 1 ? 0 : i + 1; repaint(); return; }
        if (!panel_.contains(p)) finish();
    }
    bool keyPressed(const juce::KeyPress& k) override {
        if (k == juce::KeyPress::escapeKey) { finish(); return true; }
        return false;
    }
private:
    juce::Rectangle<int> starRect(int i) const {
        const int s = stars_r_.getHeight();
        return { stars_r_.getX() + i * (s + 6), stars_r_.getY(), s, s };
    }
    void finish() {
        setVisible(false);
        if (save_) save_(stars_, note_.getText());
    }
    std::function<void(int, const juce::String&)> save_;
    juce::String name_;
    int stars_ = 0;
    juce::Rectangle<int> panel_, title_, stars_r_;
    tap::TextBox note_;
    juce::TextButton done_ {"Done"};
};

// ---------------------------------------------------------------------------
// KitBrowser: every sound in one scrolling list (Sing voices, Talk words and
// Speak Kits, Synth presets, yours), with search and filter chips. Rows carry
// a family icon. Picking one switches to it and closes the list.
class SimpleView::KitBrowser : public juce::Component, private juce::ListBoxModel, private juce::Timer {
public:
    using Entry = SoundEntry;
    std::function<void()> onClose;
    std::function<bool(const juce::String&)> onToggleFavourite;   // returns the new state
    std::function<void(const Entry&)> onPreview;                  // ▶︎ / ■ tapped on a kit row
    std::function<juce::String()> previewKey;                     // key of the preview loading/playing

    KitBrowser() {
        search_.setTextToShowWhenEmpty("Search sounds", P::dim());
        search_.setFont(font(16.0f));
        search_.setIndents(14, 12);
        search_.setColour(juce::TextEditor::backgroundColourId, P::surface());
        search_.setColour(juce::TextEditor::outlineColourId, P::border2());
        search_.setColour(juce::TextEditor::focusedOutlineColourId, P::talk());
        search_.setColour(juce::TextEditor::textColourId, P::text());
        search_.setColour(juce::CaretComponent::caretColourId, P::text());
        search_.onTextChange = [this] { refilter(); };
        search_.onEscapeKey = [this] { close(); };
#if JUCE_IOS
        search_.onReturnKey = [this] { search_.giveAwayKeyboardFocus(); };
#else
        search_.onReturnKey = [this] { if (!shown_.empty()) choose(0); };
#endif
        addAndMakeVisible(search_);

        list_.setModel(this);
        list_.setRowHeight(58);
        list_.setOutlineThickness(0);
        list_.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(list_);

        done_.onClick = [this] { close(); };
        addAndMakeVisible(done_);
        setWantsKeyboardFocus(true);
    }

    void open(std::vector<Entry> entries, juce::StringArray recent = {}) {
        recent_ = std::move(recent);
        all_ = std::move(entries);
        base_ = all_.size();
        for (auto grp : {SoundGroup::Instruments, SoundGroup::Voices, SoundGroup::Effects}) {   // section headers
            Entry h; h.name = soundGroupName(grp); h.group = grp; h.colour = familyColour(grp); h.header = true;
            all_.push_back(std::move(h));
        }
        search_.clear();
        chip_ = 0;
        refilter();
        setVisible(true);
        toFront(true);
        startTimerHz(10);
        for (int i = 0; i < static_cast<int>(shown_.size()); ++i)
            if (all_[shown_[static_cast<std::size_t>(i)]].current) { list_.scrollToEnsureRowIsOnscreen(i); break; }
#if ! JUCE_IOS
        search_.grabKeyboardFocus();   // type to search straight away (not on iPhone: the keyboard would cover the list)
#endif
    }
    void close() { setVisible(false); stopTimer(); if (onClose) onClose(); }
    void setSearchAndChip(const juce::String& text, int chip) { search_.setText(text, false); chip_ = chip; refilter(); }   // QA demo

    void paint(juce::Graphics& g) override {
        g.fillAll(P::bg());
        g.setColour(P::text()); g.setFont(font(22.0f, true));
        g.drawText("Sounds", title_, juce::Justification::centredLeft);
        // Filter chips.
        for (std::size_t i = 0; i < chipRects_.size(); ++i) {
            const auto r = chipRects_[i].toFloat();
            if (r.isEmpty()) continue;
            const bool on = static_cast<int>(i) == chip_;
            const auto col = chipColour(static_cast<int>(i));
            g.setColour(on ? col : P::surface()); g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
            g.setColour(on ? col : P::border2()); g.drawRoundedRectangle(r.reduced(0.5f), r.getHeight() * 0.5f, 1.0f);
            g.setColour(on ? P::bg() : P::text2()); g.setFont(font(14.0f, on));
            if (i == 1) {   // heart + "Favs", laid out like the family chips
                const auto name = chipName(1);
                const float tw = juce::GlyphArrangement::getStringWidth(font(14.0f, on), name);
                auto row = r.withSizeKeepingCentre(std::min(r.getWidth() - 8.0f, tw + 21.0f), 16.0f);
                g.setColour(on ? P::bg() : P::heart());
                g.fillPath(heartPath(row.removeFromLeft(15.0f).withSizeKeepingCentre(15.0f, 15.0f)));
                row.removeFromLeft(6.0f);
                g.setColour(on ? P::bg() : P::text2());
                g.drawFittedText(name, row.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            } else if (const auto grp = chipGroup(static_cast<int>(i)); grp != SoundGroup::None) {
                const auto name = chipName(static_cast<int>(i));
                const float tw = juce::GlyphArrangement::getStringWidth(font(14.0f, on), name);
                auto row = chipRects_[i].toFloat().withSizeKeepingCentre(std::min(r.getWidth() - 8.0f, tw + 19.0f), 16.0f);
                drawFamilyIcon(g, row.removeFromLeft(13.0f), grp, on ? P::bg() : col);
                row.removeFromLeft(6.0f);
                g.setColour(on ? P::bg() : P::text2());
                g.drawFittedText(name, row.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            } else {
                g.drawText(chipName(static_cast<int>(i)), chipRects_[i], juce::Justification::centred);
            }
        }
        if (shown_.empty()) {
            g.setColour(P::muted()); g.setFont(font(15.0f));
            if (chip_ == 1 && search_.isEmpty()) {
                g.drawFittedText("No favourites yet. Tap the heart on any sound.",
                                 list_.getBounds().withHeight(80).reduced(16, 0), juce::Justification::centred, 2);
                return;
            }
            const bool noneSaved = chip_ == 5 && search_.isEmpty();
            g.drawFittedText(noneSaved ? juce::String::fromUTF8("Nothing saved yet. Use \xe2\x8b\xaf \xe2\x80\xba Save as your own to keep a sound here.")
                                       : juce::String("No sounds match"),
                             list_.getBounds().withHeight(80).reduced(16, 0), juce::Justification::centred, 2);
        }
    }
    void resized() override {
        auto all = getLocalBounds();
        auto r = all.withSizeKeepingCentre(juce::jlimit(0, 560, all.getWidth() - 32), std::max(0, all.getHeight() - 16));
        const bool compact = r.getHeight() < 210;
        auto top = r.removeFromTop(compact ? 36 : 48);
        done_.setBounds(top.removeFromRight(70));
        title_ = top;
        r.removeFromTop(6);
        search_.setBounds(r.removeFromTop(44));
        chipRects_.fill({});
        if (!compact) {
            r.removeFromTop(10);
            const int n = static_cast<int>(chipRects_.size());
            const int columns = r.getWidth() < 600 ? 3 : n;
            const int gap = 5;
            const int width = (r.getWidth() - gap * (columns - 1)) / columns;
            const int rows = (n + columns - 1) / columns;
            auto chips = r.removeFromTop(rows * 36 + (rows - 1) * gap);
            for (int i = 0; i < static_cast<int>(chipRects_.size()); ++i)
                chipRects_[static_cast<std::size_t>(i)] = {chips.getX() + (i % columns) * (width + gap),
                    chips.getY() + (i / columns) * (36 + gap), width, 36};
        }
        r.removeFromTop(8);
        list_.setBounds(r);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!tap::isTap(e)) return;
        for (std::size_t i = 0; i < chipRects_.size(); ++i)
            if (chipRects_[i].contains(e.getMouseDownPosition())) { chip_ = static_cast<int>(i); refilter(); return; }
    }
    bool keyPressed(const juce::KeyPress& k) override {
        if (k == juce::KeyPress::escapeKey) { close(); return true; }
        return false;
    }

private:
    // ▶︎ / ■ on a kit row: a real button (touch, mouse, keyboard, VoiceOver).
    // 44 pt square, drawn as a round play/stop symbol.
    class PreviewButton : public juce::Button {
    public:
        PreviewButton() : juce::Button("Preview") { setWantsKeyboardFocus(true); }
        void set(const juce::String& name, bool playing, bool loading) {
            if (name == name_ && playing == playing_ && loading == loading_) return;
            name_ = name; playing_ = playing; loading_ = loading;
            setTitle((playing ? "Stop preview of " : "Play preview of ") + name);
            setDescription("Listen to a short demo of this kit");
            repaint();
        }
        void paintButton(juce::Graphics& g, bool over, bool down) override {
            auto r = getLocalBounds().toFloat().withSizeKeepingCentre(30.0f, 30.0f);
            g.setColour(playing_ ? P::talk().withAlpha(0.22f) : (over || down ? P::border2() : P::border()));
            g.fillEllipse(r);
            g.setColour(playing_ ? P::talk() : P::text2());
            if (loading_) {   // three dots while it decodes
                for (int i = 0; i < 3; ++i) g.fillEllipse(r.getCentreX() - 8.0f + 6.0f * static_cast<float>(i), r.getCentreY() - 1.5f, 3.0f, 3.0f);
            } else if (playing_) {
                g.fillRoundedRectangle(r.withSizeKeepingCentre(10.0f, 10.0f), 1.5f);
            } else {
                juce::Path t;
                const auto c = r.getCentre();
                t.addTriangle(c.x - 3.5f, c.y - 6.0f, c.x - 3.5f, c.y + 6.0f, c.x + 6.5f, c.y);
                g.fillPath(t);
            }
        }
    private:
        juce::String name_;
        bool playing_ = false, loading_ = false;
    };
    // Sits over a row; only the button takes clicks, the rest go to the list.
    class RowOverlay : public juce::Component {
    public:
        explicit RowOverlay(KitBrowser& b) : owner_(b) {
            setInterceptsMouseClicks(false, true);
            button_.onClick = [this] { owner_.previewTapped(row_); };
            addChildComponent(button_);
        }
        void update(int row) {
            row_ = row;
            const auto* e = owner_.entryAt(row);
            const bool show = e != nullptr && e->previewFile != juce::File() && e->pick;
            button_.setVisible(show);
            if (show) {
                const auto active = owner_.previewKey ? owner_.previewKey() : juce::String();
                const bool mine = active.isNotEmpty() && active == e->key;
                button_.set(e->name, mine && !owner_.previewLoading_, mine && owner_.previewLoading_);
            }
            resized();
        }
        void resized() override {
            const auto* e = owner_.entryAt(row_);
            const int right = getWidth() - 12 - (e != nullptr && e->canFavourite ? 40 : 0);
            button_.setBounds(right - 44, (getHeight() - 44) / 2, 44, 44);
        }
    private:
        KitBrowser& owner_;
        PreviewButton button_;
        int row_ = -1;
    };
    const Entry* entryAt(int row) const {
        return row >= 0 && row < static_cast<int>(shown_.size()) ? &all_[shown_[static_cast<std::size_t>(row)]] : nullptr;
    }
    void previewTapped(int row) {
        if (const auto* e = entryAt(row); e != nullptr && onPreview) onPreview(*e);
        timerCallback();
    }
    juce::Component* refreshComponentForRow(int row, bool, juce::Component* existing) override {
        auto* o = dynamic_cast<RowOverlay*>(existing);
        if (o == nullptr) { delete existing; o = new RowOverlay(*this); }
        o->update(row);
        return o;
    }
    void timerCallback() override {
        // Keep the ▶︎ / ■ in step with the player (it stops on its own at the end,
        // when the guitar is played, or when muted).
        const auto k = previewKey ? previewKey() : juce::String();
        const bool loading = k.isNotEmpty() && previewLoadingNow ? previewLoadingNow() : false;
        if (k != shownPreview_ || loading != previewLoading_) {
            shownPreview_ = k; previewLoading_ = loading;
            list_.updateContent();
            list_.repaint();
        }
    }
public:
    std::function<bool()> previewLoadingNow;
private:
    juce::String shownPreview_;
    bool previewLoading_ = false;

    // Chips: 0 All, 1 favourites (heart), 2 Instruments, 3 Voices, 4 Effects, 5 Mine.
    static juce::String chipName(int i) { static const char* n[] = {"All", "Favs", "Instruments", "Voices", "Effects", "Mine"}; return n[i]; }
    static SoundGroup chipGroup(int i) {
        return i == 2 ? SoundGroup::Instruments : i == 3 ? SoundGroup::Voices : i == 4 ? SoundGroup::Effects : SoundGroup::None;
    }
    static juce::Colour chipColour(int i) {
        if (i == 1) return P::heart();
        const auto g = chipGroup(i);
        return g != SoundGroup::None ? familyColour(g) : P::text2();
    }
    bool matches(const Entry& e) const {
        if (!e.pick) return false;                           // the "no match" note
        if (chip_ == 1 && !e.favourite) return false;
        if (chip_ == 5 && !e.mine) return false;
        if (chip_ >= 2 && chip_ <= 4 && e.group != chipGroup(chip_)) return false;
        if (e.kind.isEmpty() && chip_ != 0 && !(chip_ == 1 && e.favourite)) return false;   // actions under All
        const auto hay = (e.name + " " + e.kind + " " + e.badge + " " + e.detail + " " + e.search).toLowerCase();
        for (const auto& word : juce::StringArray::fromTokens(search_.getText().toLowerCase(), true))
            if (word.isNotEmpty() && !hay.contains(word)) return false;
        return true;
    }
    // No search: the actions (type new words, ask the AI, new kit, open a
    // file...) come first, then the sounds. A search lists matching sounds
    // (then matching actions); when no sound matches, a note and all the
    // actions instead, so "open from a file" is always one tap away.
    void refilter() {
        shown_.clear();
        std::vector<std::size_t> sounds, actions;
        for (std::size_t i = 0; i < all_.size(); ++i)
            if (matches(all_[i])) (all_[i].kind.isEmpty() ? actions : sounds).push_back(i);
        const bool searching = search_.getText().trim().isNotEmpty();
        shownRecent_.clear();
        if (!searching) {
            shown_ = actions;
            if (chip_ == 0)   // recently used sounds next (they also stay in their place below)
                for (const auto& k : recent_)
                    for (std::size_t i : sounds)
                        if (all_[i].key == k) { shownRecent_.push_back(shown_.size()); shown_.push_back(i); break; }
            // Sounds by family, each under its header (G26).
            for (std::size_t h = 0; h < kHeaders; ++h) {
                const auto grp = all_[base_ + h].group;
                bool any = false;
                for (std::size_t i : sounds)
                    if (all_[i].group == grp) {
                        if (!any) { shown_.push_back(base_ + h); any = true; }
                        shown_.push_back(i);
                    }
            }
            for (std::size_t i : sounds)   // anything without a family, last
                if (all_[i].group == SoundGroup::None) shown_.push_back(i);
        } else if (!sounds.empty()) {
            shown_ = sounds; shown_.insert(shown_.end(), actions.begin(), actions.end());
        } else {
            all_.resize(base_ + kHeaders);   // drop an earlier note
            all_.push_back({juce::String::fromUTF8("No sounds match \xe2\x80\x9c") + search_.getText().trim()
                                + juce::String::fromUTF8("\xe2\x80\x9d"),
                            {}, "Try another word, or:", P::muted(), false, false, nullptr});
            shown_.push_back(all_.size() - 1);
            for (std::size_t i = 0; i < base_; ++i) if (all_[i].kind.isEmpty()) shown_.push_back(i);
        }
        list_.updateContent();
        list_.repaint();
        repaint();
    }
    void choose(int row) {
        if (row < 0 || row >= static_cast<int>(shown_.size())) return;
        auto pick = all_[shown_[static_cast<std::size_t>(row)]].pick;
        if (!pick) return;   // the "no match" note
        close();
        if (pick) pick();
    }

    int getNumRows() override { return static_cast<int>(shown_.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool) override {
        if (row < 0 || row >= static_cast<int>(shown_.size())) return;
        const auto& e = all_[shown_[static_cast<std::size_t>(row)]];
        if (e.header) {   // section header: icon + family name, sitting on the rows below
            auto hr = juce::Rectangle<int>(4, h - 30, w - 8, 24);
            drawFamilyIcon(g, hr.removeFromLeft(16).toFloat(), e.group, e.colour);
            hr.removeFromLeft(8);
            g.setColour(e.colour); g.setFont(font(13.0f, true));
            g.drawText(e.name.toUpperCase(), hr, juce::Justification::centredLeft, true);
            return;
        }
        if (!e.pick) {
            g.setColour(P::text2()); g.setFont(font(15.0f, true));
            g.drawText(e.name, 4, 8, w - 8, h / 2 - 4, juce::Justification::bottomLeft, true);
            g.setColour(P::muted()); g.setFont(font(13.0f));
            g.drawText(e.detail, 4, h / 2 + 2, w - 8, h / 2 - 8, juce::Justification::topLeft, true);
            return;
        }
        auto r = juce::Rectangle<int>(0, 0, w, h).reduced(0, 3);
        g.setColour(e.current ? e.colour.withAlpha(0.12f) : P::surface());
        g.fillRoundedRectangle(r.toFloat(), 12.0f);
        g.setColour(e.current ? e.colour : P::border());
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 12.0f, 1.0f);
        r.reduce(12, 0);
        // Family icon alone (the subtitle names the type), so long names get the room.
        auto badge = r.removeFromLeft(28).withSizeKeepingCentre(28, 28);
        if (e.kind.isNotEmpty()) {
            drawFamilyIcon(g, badge.toFloat().withSizeKeepingCentre(20.0f, 20.0f), e.group, e.colour);
        } else {
            g.setColour(P::muted()); g.setFont(font(20.0f));
            g.drawText("+", badge, juce::Justification::centred);
        }
        r.removeFromLeft(12);
        if (e.canFavourite) {
            auto st = r.removeFromRight(40).toFloat().withSizeKeepingCentre(20.0f, 20.0f);
            const auto path = heartPath(st);
            if (e.favourite) { g.setColour(P::heart()); g.fillPath(path); }
            else { g.setColour(P::dim()); g.strokePath(path, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved)); }
        }
        if (e.previewFile != juce::File()) r.removeFromRight(44);   // the ▶︎ button (RowOverlay)
        if (e.current) {
            auto tick = r.removeFromRight(20).toFloat().withSizeKeepingCentre(14.0f, 10.0f);
            juce::Path t; t.startNewSubPath(tick.getX(), tick.getCentreY()); t.lineTo(tick.getX() + 5.0f, tick.getBottom());
            t.lineTo(tick.getRight(), tick.getY());
            g.setColour(e.colour); g.strokePath(t, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(P::text()); g.setFont(font(15.0f, true));
        if (e.detail.isEmpty()) { g.drawText(e.name, r, juce::Justification::centredLeft, true); return; }
        g.drawText(e.name, r.withTrimmedBottom(r.getHeight() / 2 - 2).withTrimmedTop(6), juce::Justification::bottomLeft, true);
        g.setColour(P::muted()); g.setFont(font(12.0f));
        const bool recentRow = std::find(shownRecent_.begin(), shownRecent_.end(), static_cast<std::size_t>(row)) != shownRecent_.end();
        const auto rated = e.stars > 0 ? juce::String::fromUTF8("\xe2\x98\x85") + juce::String(e.stars) + juce::String::fromUTF8(" \xc2\xb7 ")
                                       : juce::String();
        g.drawText(rated + (recentRow ? juce::String::fromUTF8("Recently used \xc2\xb7 ") + e.detail : e.detail),
                   r.withTrimmedTop(r.getHeight() / 2 + 2).withTrimmedBottom(6), juce::Justification::topLeft, true);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override {
        if (!tap::isTap(e)) return;   // the list was scrolled, not tapped (touch rows already select on release)
        if (row >= 0 && row < static_cast<int>(shown_.size())) {
            auto& en = all_[shown_[static_cast<std::size_t>(row)]];
            if (en.canFavourite && e.x > list_.getVisibleRowWidth() - 52 && onToggleFavourite) {
                const bool now = onToggleFavourite(en.key);
                for (auto& other : all_) if (other.key == en.key) other.favourite = now;
                if (chip_ == 1) refilter(); else list_.repaint();
                return;
            }
        }
        choose(row);
    }
    void returnKeyPressed(int row) override { choose(row); }

    tap::TextBox search_;
    juce::ListBox list_ {"Sounds"};
    juce::TextButton done_ {"Done"};
    juce::Rectangle<int> title_;
    std::array<juce::Rectangle<int>, 6> chipRects_;
    int chip_ = 0;
    std::vector<Entry> all_;
    std::size_t base_ = 0;           // all_ beyond this: 3 section headers, then the "no match" note
    static constexpr std::size_t kHeaders = 3;
    std::vector<std::size_t> shown_;
    std::vector<std::size_t> shownRecent_;   // rows (in shown_) that are the "recently used" copies
    juce::StringArray recent_;
};

// ===========================================================================
SimpleView::SimpleView(PluginProcessor& p, std::function<void()> onOpenClassic)
    : processor_(p), onOpenClassic_(std::move(onOpenClassic)) {
    setOpaque(true);
    // JUCE sends clicks on painted controls through the parent's default focus
    // traversal. Typing controls request focus themselves when selected.
    setMouseClickGrabsKeyboardFocus(false);
    lnf_ = std::make_unique<SliderLook>();
    talkPad_ = std::make_unique<TalkPad>(p);
    addChildComponent(*talkPad_);

    volume_ = std::make_unique<VolumePill>(processor_);
    volumeDrop_ = std::make_unique<VolumeDrop>(*volume_);
    addChildComponent(*volumeDrop_);
    volumeBtn_ = std::make_unique<VolumeButton>(processor_);
    volumeBtn_->onTap = [this] {
        // One tap mutes or unmutes (G26). Muted by feedback safety: the tap is
        // the "play anyway" override (G25a).
        if (processor_.isSafetyMuted() && !processor_.isOutputMuted() && processor_.feedbackSafety() != nullptr)
            overrideSafety_();
        else
            processor_.setOutputMuted(!processor_.isOutputMuted());
        volumeBtn_->repaint();
    };
    volumeBtn_->onHold = [this] {
        volumeDrop_->setVisible(!volumeDrop_->isVisible());
        if (volumeDrop_->isVisible()) volumeDrop_->toFront(false);
    };
    addAndMakeVisible(*volumeBtn_);
    safetyBanner_ = std::make_unique<SafetyBanner>();
    safetyBanner_->onOverride = [this] { overrideSafety_(); };
    safetyBanner_->onMute = [this] {
        if (auto* fs = processor_.feedbackSafety()) fs->endOverride();
        refreshSafety_();
    };
    safetyBanner_->onDismiss = [this] {
        if (auto* fs = processor_.feedbackSafety()) fs->dismissBanner();
        refreshSafety_();
    };
    addChildComponent(*safetyBanner_);
    prevSound_ = std::make_unique<NavButton>(-1);
    nextSound_ = std::make_unique<NavButton>(+1);
    for (auto* b : {prevSound_.get(), nextSound_.get()}) {
        b->onStep = [this](int dir) { stepSound_(dir); };
        addAndMakeVisible(*b);
    }
    bypass_ = std::make_unique<BypassPill>(processor_);
    addAndMakeVisible(*bypass_);
    kitBrowser_ = std::make_unique<KitBrowser>();
    addChildComponent(*kitBrowser_);
    kitBrowser_->onToggleFavourite = [this](const juce::String& key) { return toggleFavourite_(key); };
    kitPreview_ = std::make_unique<KitPreview>(processor_);
    // Kit demos: one at a time; closing the list (or picking a sound) stops it.
    kitBrowser_->onClose = [this] { kitPreview_->stop(); refreshSounds_(); };
    kitBrowser_->onPreview = [this](const SoundEntry& e) {
        if (kitPreview_->activeKey() == e.key) kitPreview_->stop();
        else kitPreview_->play(e.previewFile, e.key);
    };
    kitBrowser_->previewKey = [this] { return kitPreview_->activeKey(); };
    kitBrowser_->previewLoadingNow = [this] { return kitPreview_->isLoading(); };

    sensitivity_ = std::make_unique<LabeledSlider>("Sensitivity", -60.0, 0.0, 1.0,
        [](double v) { return juce::String(static_cast<int>(v)) + " dB"; });
    sensitivity_->onChange = [this](double v) { processor_.setSensitivityDb(static_cast<float>(v)); };
    mix_ = std::make_unique<LabeledSlider>("Voice mix", 0.0, 1.0, 0.01,
        [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + "%"; });
    mix_->onChange = [this](double v) { processor_.setMixWet(static_cast<float>(v)); };
    for (auto* s : {sensitivity_.get(), mix_.get()}) { s->setLookAndFeelFor(lnf_.get()); addAndMakeVisible(*s); }

    static const char* synthNames[7] = {"Tone", "Drive", "Glide", "Space", "Wah", "Talk", "Sub-octave"};
    for (std::size_t i = 0; i < synthSliders_.size(); ++i) {
        auto fmt = [i](double v) {
            if (i == 2) return juce::String(juce::roundToInt(v * 250.0)) + " ms";
            return juce::String(juce::roundToInt(v * 100.0)) + "%";
        };
        synthSliders_[i] = std::make_unique<LabeledSlider>(synthNames[i], 0.0, 1.0, 0.01, fmt);
        synthSliders_[i]->setLookAndFeelFor(lnf_.get());
        synthSliders_[i]->setAccent(P::synth());
        synthSliders_[i]->onRelease = [this] { if (replayOnChange_) processor_.requestReplay(); };
        synthSliders_[i]->onChange = [this, i](double v) {
            auto s = processor_.synthSettingsFromParams();
            float* f[7] = {&s.tone, &s.drive, &s.glide, &s.space, &s.wah, &s.talk, &s.sub};
            *f[i] = static_cast<float>(v);
            processor_.setSynthSettings(s);
        };
        addChildComponent(*synthSliders_[i]);
    }

    auto styleEditor = [](juce::TextEditor& e, const juce::String& hint) {
        e.setMultiLine(true, true);
        e.setReturnKeyStartsNewLine(true);
        e.setFont(font(16.0f));
        e.setTextToShowWhenEmpty(hint, P::dim());
        e.setColour(juce::TextEditor::backgroundColourId, P::bg());
        e.setColour(juce::TextEditor::textColourId, P::text());
        e.setColour(juce::TextEditor::outlineColourId, P::border2());
        e.setColour(juce::TextEditor::focusedOutlineColourId, P::talk());
        e.setIndents(10, 8);
    };
    styleEditor(sayText_, "Type what the guitar should say");
    styleEditor(askText_, "Ask anything");
#if JUCE_IOS
    addChildComponent(composerBackdrop_);
    addChildComponent(dockBackdrop_);
    for (auto* editor : {&sayText_, &askText_}) {
        editor->setViewportIgnoreDragFlag(true);
        editor->onEscapeKey = [this] { dismissComposerKeyboard(); };
    }
#endif
    sayText_.setText(processor_.activeSceneTtsText(), false);
    for (auto* b : {&sayButton_, &startOverButton_, &sendButton_}) {
        b->setColour(juce::TextButton::buttonColourId, P::surface());
        b->setColour(juce::TextButton::textColourOffId, P::text());
#if JUCE_IOS
        b->setMouseClickGrabsKeyboardFocus(false);
#endif
    }
    sayButton_.setColour(juce::TextButton::buttonColourId, P::talk());
    sayButton_.setColour(juce::TextButton::textColourOffId, P::bg());
    sendButton_.setColour(juce::TextButton::buttonColourId, P::talk());
    sendButton_.setColour(juce::TextButton::textColourOffId, P::bg());
    sayButton_.onClick = [this] { sayTypedText(); };
    sendButton_.onClick = [this] { askAi(); };
    startOverButton_.onClick = [this] {
#if JUCE_IOS
        if (composingOnPhone_) { dismissComposerKeyboard(); return; }
#endif
        processor_.rewindSpoken();
    };
    for (juce::Component* c : {(juce::Component*) &sayText_, (juce::Component*) &askText_,
                               (juce::Component*) &sayButton_, (juce::Component*) &startOverButton_,
                               (juce::Component*) &sendButton_})
        addChildComponent(c);

    settings_ = std::make_unique<SettingsOverlay>(processor_,
        [this] { settings_->setVisible(false); if (onOpenClassic_) onOpenClassic_(); },
        [this] { settings_->setVisible(false); });
    settings_->onShowWelcome = [this] { showWelcome_(); };
    addChildComponent(*settings_);

    editSlices_ = std::make_unique<EditSlicesView>(processor_, [this] { editSlices_->setVisible(false); repaint(); });
    addChildComponent(*editSlices_);

    for (auto* b : {&editKitButton_, &wordsButton_}) {
        b->setColour(juce::TextButton::buttonColourId, P::surface());
        b->setColour(juce::TextButton::textColourOffId, P::text());
        addChildComponent(b);
    }
    editKitButton_.setColour(juce::TextButton::buttonColourId, P::talk());
    editKitButton_.setColour(juce::TextButton::textColourOffId, P::bg());
    editKitButton_.onClick = [this] { openKitEditor_(false); };
    wordsButton_.onClick = [this] { setMode(Mode::Talk); };
    kitTone_ = std::make_unique<LabeledSlider>("Tone", 0.0, 1.0, 0.01,
        [](double v) { return v >= 0.98 ? juce::String("Open") : juce::String(juce::roundToInt(v * 100.0)) + "%"; });
    kitTone_->onChange = [this](double v) { kit_.tone = static_cast<float>(v); installKit_(); };
    kitWah_ = std::make_unique<LabeledSlider>("Wah", 0.0, 1.0, 0.01,
        [](double v) { return v < 0.01 ? juce::String("Off") : juce::String(juce::roundToInt(v * 100.0)) + "%"; });
    kitWah_->onChange = [this](double v) { kit_.wah = static_cast<float>(v); installKit_(); };
    for (auto* sl : {kitTone_.get(), kitWah_.get()}) {
        sl->setLookAndFeelFor(lnf_.get());
        sl->setAccent(P::talk());
        addChildComponent(*sl);
    }
    glideButton_.setClickingTogglesState(true);
    glideButton_.setColour(juce::TextButton::buttonColourId, P::surface());
    glideButton_.setColour(juce::TextButton::buttonOnColourId, P::talk());
    glideButton_.setColour(juce::TextButton::textColourOffId, P::text2());
    glideButton_.setColour(juce::TextButton::textColourOnId, P::bg());
    glideButton_.onClick = [this] { kit_.glide = glideButton_.getToggleState(); installKit_(); };
    addChildComponent(glideButton_);
    ringButton_.setClickingTogglesState(true);
    ringButton_.setColour(juce::TextButton::buttonColourId, P::surface());
    ringButton_.setColour(juce::TextButton::buttonOnColourId, P::talk());
    ringButton_.setColour(juce::TextButton::textColourOffId, P::text2());
    ringButton_.setColour(juce::TextButton::textColourOnId, P::bg());
    ringButton_.onClick = [this] { kit_.letRing = ringButton_.getToggleState(); installKit_(); };
    addChildComponent(ringButton_);
    kitEditor_ = std::make_unique<KitEditorView>(processor_,
        [this](const Pack& k) {
            kit_.sounds = k.sounds; kit_.unmapped = k.unmapped; kit_.tone = k.tone; kit_.wah = k.wah; kit_.glide = k.glide; kit_.glideMs = k.glideMs; kit_.legato = k.legato; kit_.followLevel = k.followLevel; kit_.letRing = k.letRing; kit_.extra = k.extra;
            installKit_();
            repaint();
        },
        [this] { updateModeVisibility(); });
    addChildComponent(*kitEditor_);
#if JUCE_IOS
    for (auto* overlay : std::array<juce::Component*, 4>{settings_.get(), kitBrowser_.get(), editSlices_.get(), kitEditor_.get()})
        overlay->setViewportIgnoreDragFlag(true);
#endif

    updateModeVisibility();
    capture_ = std::make_unique<CaptureBar>(processor_);
    capture_->accent = [this] { return accent(); };
    capture_->describeSound = [this]() -> juce::String {   // what a take was recorded with
        const auto m = currentMode();
        if (m == Mode::Other) return {};
        const juce::String mode = kitScene() ? "Kit" : m == Mode::Sing ? "Sing" : m == Mode::Talk ? "Talk" : "Synth";
        const juce::String name(currentPack().name);
        return name.isNotEmpty() ? name + " (" + mode + ")" : mode;
    };
    addAndMakeVisible(*capture_);
    if (!getLocalBounds().isEmpty()) resized();
    startTimerHz(refreshHzForUi());
}

SimpleView::~SimpleView() {
    stopTimer();
    for (auto* s : {sensitivity_.get(), mix_.get(), kitTone_.get(), kitWah_.get()}) s->setLookAndFeelFor(nullptr);
    for (auto& s : synthSliders_) s->setLookAndFeelFor(nullptr);
}

int SimpleView::refreshHzForUi() { return gspeak::ui::refreshHz(30); }

SimpleView::Mode SimpleView::currentMode() const {
    const int id = processor_.activeSceneId();
    if (id == PluginProcessor::kSceneSynth) return Mode::Synth;
    if (id == PluginProcessor::kSceneSing || id == 11) return Mode::Sing;
    if (id == PluginProcessor::kSceneTalk || id == 4 || id == PluginProcessor::kSceneKit) return Mode::Talk;
    return Mode::Other;
}

juce::Colour SimpleView::accent() const {
    switch (currentMode()) {
        case Mode::Sing:  return P::sing();
        case Mode::Talk:
            if (kitScene()) return familyColour(soundGroupOf("Kits", kitBadgeOf(const_cast<SimpleView*>(this)->currentPack()), {}));
            return P::talk();
        case Mode::Synth: return P::synth();
        default:          return P::muted();
    }
}

void SimpleView::setMode(Mode m) {
    const int id = m == Mode::Sing ? PluginProcessor::kSceneSing
                 : m == Mode::Talk ? PluginProcessor::kSceneTalk
                                   : PluginProcessor::kSceneSynth;
    processor_.sceneEngine().activateScene(id);
    processor_.setSceneFromUi(id);
}

void SimpleView::updateModeVisibility() {
    const Mode m = currentMode();
    for (std::size_t i = 0; i < synthSliders_.size(); ++i)   // talk box: no Glide / Sub-octave (see resized)
        synthSliders_[i]->setVisible(m == Mode::Synth && !(talkBoxShown_() && (i == 2 || i == 6)));
    const bool kit = kitScene();
    const bool words = m == Mode::Talk && !kit;
    sayText_.setVisible(words && !askTab_);
    sayButton_.setVisible(words && !askTab_);
    startOverButton_.setVisible(words);
    askText_.setVisible(words && askTab_);
    sendButton_.setVisible(words && askTab_);
    editKitButton_.setVisible(kit);
    wordsButton_.setVisible(kit);
    kitTone_->setVisible(kit);
    kitWah_->setVisible(kit);
    glideButton_.setVisible(kit);
    ringButton_.setVisible(kit);
    const auto a = accent();
    mix_->setLabel(m == Mode::Synth ? "Synth mix" : "Voice mix");
    sensitivity_->setAccent(a);
    mix_->setAccent(a);
    resized();
    repaint();
}

// ---------------------------------------------------------------------------
void SimpleView::timerCallback() {
    for (const auto& f : KitInbox::takeAll()) {   // opened from Finder / AirDrop / Files (D23.2)
        importFile(f, true);
        KitInbox::doneWith(f);
    }
    if (!soundsLoaded_) { soundsLoaded_ = true; refreshSounds_(); }   // favourite tiles
    if (!welcomeChecked_ && isShowing()) {   // first run (G25b): the welcome cards, never inside a host
        welcomeChecked_ = true;
        if (processor_.wrapperType == juce::AudioProcessor::wrapperType_Standalone
            && !processor_.appPreferences().welcomeSeen())
            showWelcome_();
    }
    {   // The synth sound changed (tap, pack, host): the talk box pad comes or goes.
        const int ss = static_cast<int>(processor_.synthSettingsFromParams().sound);
        if (ss != lastSynthSound_) { lastSynthSound_ = ss; resized(); }
    }
    refreshSafety_();
#if JUCE_IOS
    {   // An overlay opened or closed: re-lay out, so the pinned dock steps aside or comes back (G26).
        const bool open = anyOverlayOpen_();
        if (open != overlayWasOpen_) { overlayWasOpen_ = open; resized(); }
    }
#endif
    // Kit changed (or none now): the per-fret labels need a different height.
    {
        const bool kitShown = currentMode() == Mode::Talk && kitScene();
        const int want = kitShown && !wave_.isEmpty() ? std::max(60, kitListLayout_(wave_.withHeight(2000)).height) : 0;
        if (want != kitListH_) resized();
    }
    const int sceneId = processor_.activeSceneId();
    if (lastSceneId_ == -2 && sceneId == 13) {   // fresh start on Bypass: open on Sing
        lastSceneId_ = -1;
        setMode(Mode::Sing);
        return;
    }
    if (sceneId != lastSceneId_) {
        lastSceneId_ = sceneId;
        resetPeakHold_();   // new patch: start the peak readouts fresh
        settleUntil_ = juce::Time::currentTimeMillis() + 1200;   // mix/voice settle after a mode switch
        if (kitScene()) {
            if (auto& slot = current_[static_cast<std::size_t>(Pack::Mode::Kit)]; slot && kit_.sounds.empty()) {
                kit_.sounds = slot->sounds; kit_.unmapped = slot->unmapped; kit_.tone = slot->tone; kit_.wah = slot->wah; kit_.glide = slot->glide; kit_.glideMs = slot->glideMs; kit_.legato = slot->legato; kit_.followLevel = slot->followLevel; kit_.letRing = slot->letRing; kit_.extra = slot->extra;
            }
            installKit_();
        }
        if (currentMode() == Mode::Talk && sayText_.getText().isEmpty())
            sayText_.setText(processor_.activeSceneTtsText(), false);
        updateModeVisibility();
    }

    // While a mode switch settles, keep the built-in description in step with
    // what's actually loaded so it doesn't show as "unsaved".
    if (juce::Time::currentTimeMillis() < settleUntil_ && currentMode() != Mode::Other) {
        auto& slot = current_[static_cast<std::size_t>(packMode())];
        if (slot && slot->builtIn && !slot->sameSettings(stateAsPack())) {
            Pack p = stateAsPack();
            p.builtIn = true; p.name = slot->name; p.id = slot->id;
            p.author = slot->author; p.licence = slot->licence; p.sourceUrl = slot->sourceUrl; p.file = slot->file;
            slot = p;
        }
    }

    inLevel_  = 0.8f * inLevel_  + 0.2f * gainToMeter(processor_.getInputPeak());
    {   // Peak hold: the loudest level since the last reset (patch change or click).
        const float inDb  = juce::Decibels::gainToDecibels(processor_.takeInputPeakMax(),  -100.0f);
        const float outDb = juce::Decibels::gainToDecibels(processor_.takeOutputPeakMax(), -100.0f);
        if (inDb > inPeakHoldDb_ + 0.05f || outDb > outPeakHoldDb_ + 0.05f) {
            inPeakHoldDb_  = std::max(inPeakHoldDb_, inDb);
            outPeakHoldDb_ = std::max(outPeakHoldDb_, outDb);
            repaint(card_);
        }
    }
    const float out = gainToMeter(processor_.getOutputPeak());
    outLevel_ = out > outLevel_ ? out : 0.85f * outLevel_ + 0.15f * out;
    if (volumeDrop_->isVisible()) volume_->setLevel(outLevel_, std::max(outLevel_, out));
    volumeBtn_->setLevel(outLevel_, processor_.getOutputPeak());
    bypass_->refresh();   // host bypass can change it too

    const int midi = processor_.detectedNoteMidi();
    if (midi >= 0) lastNoteMidi_ = midi;

    sensitivity_->setValueQuietly(processor_.sensitivityDbParam());
    {   // Trigger meter + light on Sensitivity (G26).
        const auto now = juce::Time::getMillisecondCounter();
        const float peakDb = juce::Decibels::gainToDecibels(processor_.graph().takeTriggerPeak(), -100.0f);
        const auto count = processor_.graph().triggerCount();
        const float thr = processor_.sensitivityDbParam();
        if (count != triggerSeen_) { triggerSeen_ = count; triggerHitAt_ = now; }
        else if (peakDb > thr - 6.0f && peakDb < thr) nearMissAt_ = now;
        trigLevelDb_ = peakDb > trigLevelDb_ ? peakDb : std::max(peakDb, trigLevelDb_ - 1.5f);
        if (peakDb >= trigHoldDb_ || now - trigHoldAt_ > 1500) { trigHoldDb_ = peakDb; trigHoldAt_ = now; }
        auto fade = [now](juce::uint32 at) { return at == 0 ? 0.0f : juce::jmax(0.0f, 1.0f - static_cast<float>(now - at) / 450.0f); };
        const float hit = fade(triggerHitAt_), near = fade(nearMissAt_);
        sensitivity_->setMeter(trigLevelDb_, trigHoldDb_, hit > 0.0f ? hit : near, hit > 0.0f);
    }
    if (kitScene()) {
        kitTone_->setValueQuietly(kit_.tone); kitWah_->setValueQuietly(kit_.wah);
        glideButton_.setToggleState(kit_.glide, juce::dontSendNotification);
        ringButton_.setToggleState(kit_.letRing, juce::dontSendNotification);
    }
    mix_->setValueQuietly(processor_.mixWet());
    if (currentMode() == Mode::Synth) {
        const auto s = processor_.synthSettingsFromParams();
        const float v[7] = {s.tone, s.drive, s.glide, s.space, s.wah, s.talk, s.sub};
        for (std::size_t i = 0; i < 7; ++i) synthSliders_[i]->setValueQuietly(v[i]);
        scope_.resize(512);
        processor_.snapshotRecentSamples(scope_.data(), static_cast<int>(scope_.size()));
    }

    // Talk: when a one-shot phrase is done, make Start over stand out.
    {
        const auto& player = processor_.graph().noteSteppedPlayer();
        const bool done = currentMode() == Mode::Talk && !kitScene() && processor_.lastV1Clip() != nullptr
                          && player.phraseFinished();
        if (done != phraseDoneShown_) {
            phraseDoneShown_ = done;
            startOverButton_.setColour(juce::TextButton::textColourOffId, done ? P::talk() : P::text());
            if (done) startOverButton_.setColour(juce::ComboBox::outlineColourId, P::talk());
            else      startOverButton_.removeColour(juce::ComboBox::outlineColourId);
            repaint();
        }
    }

    // Talk: finish a pending "Say it", and pick up AI replies.
    if (!pendingSay_.empty()) {
        const int r = processor_.tryInstallSayText(pendingSay_);
        const bool timedOut = r == 0 && juce::Time::currentTimeMillis() > pendingSayExpiry_;
        if (r != 0 || timedOut) {
            if (r < 0 || timedOut) {
                sayError_ = timedOut ? "The voice took too long. Try Say it again."
                                     : "Couldn't make the voice. Try Say it again.";
                sayErrorUntil_ = juce::Time::currentTimeMillis() + 4000;
            }
            pendingSay_.clear();
            sayButton_.setEnabled(true);
            sayButton_.setButtonText("Say it");
        }
    }
    if (currentMode() == Mode::Talk && pendingSay_.empty()) {
        const auto reply = processor_.takePendingAutoSay();
        if (!reply.empty()) {
            lastReply_ = juce::String(reply);
            pendingSay_ = reply;
            pendingSayExpiry_ = juce::Time::currentTimeMillis() + 15000;
            pendingSayStarted_ = juce::Time::currentTimeMillis();
            processor_.enqueueSayText(reply);
        }
    }

    repaint(card_);
    repaint(packBar_);
    if (!askStatus_.isEmpty()) repaint(askStatus_);
}

// ---------------------------------------------------------------------------
#if JUCE_IOS
int SimpleView::preferredPhoneHeight(int width) const {
    const int cw = juce::jlimit(0, 560, width - 32);
    const int banner = safetyBanner_->isVisible() ? 12 + safetyBanner_->preferredHeight(cw) : 0;
    const int chrome = 24 + 44 + banner + 12 + (width < 440 ? 112 : 52) + 12 + 40 + 12;
    const int footer = 70 + 12 + CaptureBar::kPreferredHeight + 12;
    switch (currentMode()) {
        case Mode::Sing: return chrome + 288 + footer;
        case Mode::Talk: return chrome + (kitScene() ? 408 : 468) + footer;
        case Mode::Synth: return chrome + 420 + (talkBoxShown_() ? 104 : 0) + footer;
        case Mode::Other: return chrome + 160 + footer;
    }
    return chrome + footer;
}

void SimpleView::setPhoneVisibleArea(juce::Rectangle<int> area, bool keyboardVisible) {
    const auto& editor = askTab_ ? askText_ : sayText_;
    const bool composing = keyboardVisible && editor.isShowing() && editor.hasKeyboardFocus(true);
    if (phoneVisibleArea_ == area && composingOnPhone_ == composing) return;
    phoneVisibleArea_ = area;
    composingOnPhone_ = composing;
    composerBackdrop_.setVisible(composing);
    startOverButton_.setButtonText(composing ? "Done" : "Start over");
    resized();
    repaint();
}
#endif

void SimpleView::layoutComposer(juce::Rectangle<int> area, bool typing) {
    const auto layout = layoutTalkComposer(area, askTab_, typing);
    talkTabs_ = layout.tabs;
    askStatus_ = layout.status;
    (askTab_ ? askText_ : sayText_).setBounds(layout.editor);
    auto buttons = layout.actions;
    auto& submit = askTab_ ? sendButton_ : sayButton_;
    const int half = std::max(0, (buttons.getWidth() - 8) / 2);
    submit.setBounds(askTab_ ? buttons.removeFromRight(half) : buttons.removeFromLeft(half));
    if (askTab_) buttons.removeFromRight(8); else buttons.removeFromLeft(8);
    startOverButton_.setBounds(buttons);
}

void SimpleView::dismissComposerKeyboard() {
#if JUCE_IOS
    (askTab_ ? askText_ : sayText_).giveAwayKeyboardFocus();
#endif
}

#if JUCE_IOS
void SimpleView::DockBackdrop::paint(juce::Graphics& g) {
    g.fillAll(P::bg());
    g.setColour(P::border()); g.fillRect(0, 0, getWidth(), 1);   // a hairline: the page scrolls under here
    roundedPanel(g, card, 18.0f, P::surface(), P::border());
}
#endif

void SimpleView::stepSound_(int dir) {
    refreshSounds_();
    std::vector<SoundGroup> groups;
    groups.reserve(sounds_.size());
    for (const auto& e : sounds_)
        // Sounds only: the action rows (Type it, Ask the AI...) open a text box, not a sound.
        groups.push_back(e.key.isEmpty() || !e.pick || e.kind.isEmpty() ? SoundGroup::None : soundGroupOf(e.kind, e.badge, e.tileKind));
    const auto cur = currentSoundKey_();
    int current = -1;
    for (std::size_t i = 0; i < sounds_.size(); ++i)
        if (sounds_[i].key == cur) { current = static_cast<int>(i); break; }
    const Mode m = currentMode();
    const auto fallback = m == Mode::Synth ? SoundGroup::Instruments
                        : (m == Mode::Sing || m == Mode::Talk) ? SoundGroup::Voices : SoundGroup::None;
    const int next = stepSound(groups, current, dir, fallback);
    if (next < 0) return;
    if (auto pick = sounds_[static_cast<std::size_t>(next)].pick) pick();
    repaint();
}

void SimpleView::overrideSafety_() {
    if (auto* fs = processor_.feedbackSafety()) fs->overrideSpeaker();
    refreshSafety_();
}

void SimpleView::refreshSafety_() {
    const auto* fs = processor_.feedbackSafety();
    const auto banner = fs != nullptr ? fs->decision().banner : audio::Banner::None;
#if JUCE_MAC
    constexpr bool mac = true;
#else
    constexpr bool mac = false;
#endif
    if (banner == safetyBanner_->banner()) return;
    safetyBanner_->show(banner, mac);
    resized();
    if (banner != audio::Banner::None) safetyBanner_->toFront(false);
        if (welcome_ != nullptr && welcome_->isVisible()) welcome_->toFront(false);   // the cards stay on top
    volumeBtn_->repaint();
}

void SimpleView::resized() {
    const auto all = getLocalBounds();
    auto visible = all;
#if JUCE_IOS
    if (!phoneVisibleArea_.isEmpty()) visible = phoneVisibleArea_.getIntersection(all);
#endif
    if (settings_ != nullptr) settings_->setBounds(visible);
    if (rate_ != nullptr) rate_->setBounds(visible);
    if (welcome_ != nullptr) welcome_->setBounds(visible);
    if (kitBrowser_ != nullptr) kitBrowser_->setBounds(visible);
    if (editSlices_ != nullptr) editSlices_->setBounds(visible);
    if (kitEditor_ != nullptr) kitEditor_->setBounds(visible);

    const int cw = juce::jlimit(0, 560, all.getWidth() - 32);
    content_ = all.withSizeKeepingCentre(cw, std::max(0, all.getHeight() - 24));
    auto r = content_;

    header_ = r.removeFromTop(44);
    {
        auto h = header_;
        settingsBtn_ = h.removeFromRight(44);
        h.removeFromRight(8);
        volumeBtn_->setBounds(h.removeFromRight(44));
        h.removeFromRight(8);
        bypass_->setBounds(h.removeFromRight(44));
        title_ = h;
    }
    // Volume drop-down: under the header, right edge lined up with the volume button.
    volumeDrop_->setBounds(all);
    {
        const int w = std::min(300, content_.getWidth());
        const int right = volumeBtn_->getRight();
        volumeDrop_->place({right - w, header_.getBottom() + 8, w, 64});
    }
    // Feedback-safety banner: in the page flow under the header, so it pushes
    // the content down and scrolls with it instead of covering controls.
    if (safetyBanner_->isVisible()) {
        r.removeFromTop(12);
        safetyBanner_->setBounds(r.removeFromTop(safetyBanner_->preferredHeight(r.getWidth())));
    } else {
        safetyBanner_->setBounds({});
    }
    r.removeFromTop(12);
    modeSwitch_ = r.removeFromTop(cw < 408 ? 112 : 52);
    r.removeFromTop(12);
    packBar_ = r.removeFromTop(40);
    {
        auto b = packBar_;
        moreBtn_ = b.removeFromRight(44);
        b.removeFromRight(8);
        nextSound_->setBounds(b.removeFromRight(40));
        b.removeFromRight(6);
        prevSound_->setBounds(b.removeFromLeft(40));
        b.removeFromLeft(6);
        packName_ = b;
    }
    r.removeFromTop(12);

    // Bottom card (per-pack controls).
    bottom_ = r.removeFromBottom(70);
    {
        auto b = bottom_.reduced(16, 12);
        const int half = (b.getWidth() - 16) / 2;
        sensitivity_->setBounds(b.removeFromLeft(half));
        b.removeFromLeft(16);
        mix_->setBounds(b);
    }
    r.removeFromBottom(12);
    if (capture_ != nullptr) {   // Capture row, just above the bottom card
        capture_->setBounds(r.removeFromBottom(CaptureBar::kPreferredHeight));
        r.removeFromBottom(12);
    }

    const Mode m = currentMode();
    const bool words = m == Mode::Talk && !kitScene();
#if JUCE_IOS
    // The text controls come before the readout on a phone so they are easy to find.
    if (words) {
        layoutComposer(r.removeFromTop(askTab_ ? 232 : 192), false);
        r.removeFromTop(12);
    }
#endif
    // Readout card.
    int cardH = 16 + 10 + 64 + 10;
    // Kit: the per-fret labels take what they need at this width.
    const int kitNeed = (m == Mode::Talk && kitScene())
        ? std::max(60, kitListLayout_(r.reduced(16, 0).withHeight(2000)).height) : 0;
    kitListH_ = kitNeed;
    // Room left once the kit controls below have theirs (2 button rows + sliders + gaps);
    // a longer list scrolls inside the card.
    const int kitH = kitNeed == 0 ? 0
        : juce::jlimit(80, std::max(80, kitNeed), r.getHeight() - (16 + 10 + 64 + 10 + 36 + 6 + 28) - (12 + 44 + 12 + 44 + 10 + 40));
    if (m == Mode::Sing)  cardH += 36 + 6 + 56 + 6 + 40;
    if (m == Mode::Talk)  cardH += 36 + 6 + (kitScene() ? kitH : 74);
    // The talk box pad wants room for a finger, but never pushes the synth
    // controls (sound row + 3 slider rows: Glide and Sub hide) under the recorder when the window can't grow.
    const int synthWaveH = talkBoxShown_()
        ? juce::jlimit(56, 160, r.getHeight() - (16 + 10 + 64 + 10 + 36 + 6 + 28) - 12 - (44 + 10 + 3 * 48))
        : 56;
    if (m == Mode::Synth) cardH += 36 + 6 + synthWaveH;
    card_ = r.removeFromTop(std::min(cardH + 28, r.getHeight()));
    {
        auto c = card_.reduced(16, 14);
        c.removeFromTop(16 + 10);
        readout_ = c.removeFromTop(64);
        c.removeFromTop(10);
        auto top = c.removeFromTop(36);
        editSlicesBtn_ = (m == Mode::Synth) ? juce::Rectangle<int>() : top.removeFromRight(110);
        replayBtn_ = (m == Mode::Synth) ? top.removeFromLeft(120) : juce::Rectangle<int>();
        replayToggle_ = (m == Mode::Synth) ? top.withTrimmedLeft(8) : juce::Rectangle<int>();
        c.removeFromTop(6);
        wave_ = c.removeFromTop(m == Mode::Talk ? (kitScene() ? kitH : 74) : m == Mode::Synth ? synthWaveH : 56);
        if (talkPad_ != nullptr) {
            talkPad_->setVisible(talkBoxShown_());
            talkPad_->setBounds(wave_);
        }
        vowelRow_ = (m == Mode::Sing) ? c.withTrimmedTop(6).removeFromTop(40) : juce::Rectangle<int>();
    }
    r.removeFromTop(12);

    // Mode panel.
    panel_ = r;
    if (m == Mode::Talk && kitScene()) {
        auto t = panel_;
        talkTabs_ = {};                       // kit summary: now the fret list's caption says it
        auto buttons = t.removeFromTop(44);
        editKitButton_.setBounds(buttons.removeFromLeft(buttons.getWidth() / 2 - 4));
        buttons.removeFromLeft(8);
        wordsButton_.setBounds(buttons);
        t.removeFromTop(12);
        auto sliders = t.removeFromTop(44);
        kitTone_->setBounds(sliders.removeFromLeft((sliders.getWidth() - 16) / 2));
        sliders.removeFromLeft(16);
        kitWah_->setBounds(sliders);
        t.removeFromTop(10);
        auto toggles = t.removeFromTop(40);
        glideButton_.setBounds(toggles.removeFromLeft(toggles.getWidth() / 2 - 4));
        toggles.removeFromLeft(8);
        ringButton_.setBounds(toggles);
#if !JUCE_IOS
    } else if (words) {
        layoutComposer(panel_, false);
#endif
    } else if (m == Mode::Synth) {
        auto t = panel_;
        synthSounds_ = t.removeFromTop(44);
        t.removeFromTop(10);
        const int colW = (t.getWidth() - 16) / 2;
        // Talk box: no oscillator, so Glide (2) and Sub-octave (6) do nothing; hide them.
        const bool tb = talkBoxShown_();
        int slot = 0;
        for (std::size_t i = 0; i < synthSliders_.size(); ++i) {
            const bool show = !(tb && (i == 2 || i == 6));
            synthSliders_[i]->setVisible(show);
            if (!show) continue;
            const int row = slot / 2, col = slot % 2;
            synthSliders_[i]->setBounds(t.getX() + col * (colW + 16), t.getY() + row * 48, colW, 44);
            ++slot;
        }
    }
#if JUCE_IOS
    // Recorder + Sensitivity dock (G26): when the page is taller than the
    // screen, pin them to the bottom edge so they never scroll away.
    dockBackdrop_.setVisible(false);
    const bool overlayOpen = anyOverlayOpen_();
    if (capture_ != nullptr && !composingOnPhone_ && !overlayOpen && !phoneVisibleArea_.isEmpty()) {
        const int pinnedBottom = phoneVisibleArea_.getBottom();
        const int dy = pinnedBottom - (bottom_.getBottom() + 12);   // < 0: the dock sits below the screen
        if (dy < 0) {
            capture_->setBounds(capture_->getBounds().translated(0, dy));
            bottom_ = bottom_.translated(0, dy);
            sensitivity_->setBounds(sensitivity_->getBounds().translated(0, dy));
            mix_->setBounds(mix_->getBounds().translated(0, dy));
            const int top = capture_->getY() - 10;
            dockBackdrop_.setBounds(all.getX(), top, all.getWidth(), pinnedBottom - top);
            dockBackdrop_.card = bottom_.translated(-dockBackdrop_.getX(), -top);
            dockBackdrop_.setVisible(true);
            dockBackdrop_.toFront(false);
            capture_->toFront(false);
            sensitivity_->toFront(false);
            mix_->toFront(false);
        }
    }
    if (words && composingOnPhone_) {
        composerBackdrop_.setBounds(visible);
        composerBackdrop_.toFront(false);
        auto composer = visible.reduced(16, 8);
        composer = composer.withSizeKeepingCentre(std::min(composer.getWidth(), 560), composer.getHeight());
        layoutComposer(composer, true);
        (askTab_ ? askText_ : sayText_).toFront(false);
        (askTab_ ? sendButton_ : sayButton_).toFront(false);
        startOverButton_.toFront(false);
    }
#endif
}

// ---------------------------------------------------------------------------
void SimpleView::paint(juce::Graphics& g) {
    g.fillAll(P::bg());
    paintHeader(g);
    paintFavourites_(g);   // replaces the Sing/Talk/Synth tabs (paintModeSwitch kept, unused)
    paintPackBar(g);
    paintCard(g);

    const Mode m = currentMode();
    if (m == Mode::Talk && kitScene() && !talkTabs_.isEmpty()) {   // older kit summary (the fret list replaced it)
        roundedPanel(g, talkTabs_, 12.0f, P::surface(), P::border());
        auto t = talkTabs_.reduced(14, 10);
        const int n = static_cast<int>(kit_.sounds.size());
        g.setFont(font(15.0f, true)); g.setColour(P::text());
        g.drawText(n == 0 ? juce::String("No sounds yet")
                          : juce::String(n) + (n == 1 ? " sound on notes" : " sounds on notes"),
                   t.removeFromTop(t.getHeight() / 2), juce::Justification::centredLeft);
        g.setFont(font(12.0f)); g.setColour(P::muted());
        g.drawText(n == 0 ? juce::String("Open Edit kit to record or import sounds")
                          : juce::String("Other notes: ") + kitui::unmappedLabel(kit_.unmapped),
                   t, juce::Justification::centredLeft);
    } else if (m == Mode::Talk && !talkTabs_.isEmpty()) {
        auto tabs = talkTabs_;
        roundedPanel(g, tabs, 12.0f, P::surface(), P::border());
        auto inner = tabs.reduced(4);
        auto left = inner.removeFromLeft(inner.getWidth() / 2);
        auto sel = askTab_ ? inner : left;
        g.setColour(juce::Colour(0xff2a3442)); g.fillRoundedRectangle(sel.toFloat(), 9.0f);
        g.setFont(font(14.0f, true));
        g.setColour(!askTab_ ? P::text() : P::text2()); g.drawText("Type it", left, juce::Justification::centred);
        g.setColour(askTab_ ? P::text() : P::text2()); g.drawText("Ask the AI", inner, juce::Justification::centred);
        if (askTab_ && !askStatus_.isEmpty()) {
            // Ask the AI: what it's doing, who answered, or why it couldn't.
            const auto& eng = processor_.conversationEngine();
            const auto st = eng.state();
            juce::String text; juce::Colour col = P::muted();
            if (st == ai::ConversationEngine::State::Thinking) {
                text = juce::String::fromUTF8("Thinking\xe2\x80\xa6 (") + juce::String(processor_.aiChainDescription()) + ")";
                col = P::talk();
            } else if (st == ai::ConversationEngine::State::Error) {
                text = juce::String(eng.lastError());
                col = juce::Colour(0xffff7a70);
            } else if (lastReply_.isNotEmpty() && !eng.lastSource().empty()) {
                text = juce::String(eng.lastSource()) + ": " + lastReply_;
            } else {
                text = "Asks " + juce::String(processor_.aiChainDescription()) + juce::String::fromUTF8(" \xc2\xb7 change in Settings");
                col = P::dim();
            }
            g.setFont(font(12.5f)); g.setColour(col);
            g.drawFittedText(text, askStatus_, juce::Justification::topLeft, 3, 0.9f);
        }
    } else if (m == Mode::Synth) {
        static const char* sounds[audio::GuitarSynth::kSoundCount] = {"Saw", "Square", "Soft", "Vocal", "Talk box"};
        const int cur = static_cast<int>(processor_.synthSettingsFromParams().sound);
        auto row = synthSounds_;
        constexpr int n = audio::GuitarSynth::kSoundCount;
        const int w = (row.getWidth() - 6 * (n - 1)) / n;
        for (int i = 0; i < n; ++i) {
            auto b = row.removeFromLeft(w); row.removeFromLeft(6);
            const bool on = i == cur;
            roundedPanel(g, b, 12.0f, on ? juce::Colour(0xff2b1d10) : P::surface(), on ? P::synth() : P::border());
            g.setFont(font(w < 70 ? 13.0f : 15.0f, on)); g.setColour(on ? P::text() : P::text2());
            g.drawFittedText(sounds[i], b.reduced(3, 0), juce::Justification::centred, 1, 0.8f);
        }
    } else if (m == Mode::Other) {
        g.setFont(font(14.0f)); g.setColour(P::muted());
        g.drawFittedText("A scene from the full plugin screen is active. Pick Sing, Talk or Synth above.",
                         panel_.withHeight(48), juce::Justification::centred, 2);
    }

    roundedPanel(g, bottom_, 18.0f, P::surface(), P::border());
}

void SimpleView::paintHeader(juce::Graphics& g) {
    // The logo beside the name: brand book T07 Tilted Talker (the app icon is T01).
    auto t = title_;
    drawTiltedTalker(g, t.removeFromLeft(36).toFloat().withSizeKeepingCentre(36.0f, 36.0f));
    t.removeFromLeft(6);
    g.setColour(P::text());
    g.setFont(font(18.0f, true));
    g.drawFittedText("Guitar Speech", t, juce::Justification::centredLeft, 1);

    roundedPanel(g, settingsBtn_, 22.0f, P::surface(), P::border2());
    auto c = settingsBtn_.toFloat().reduced(13.0f);
    g.setColour(P::text2());
    for (int i = 0; i < 3; ++i) {
        const float y = c.getY() + c.getHeight() * (0.15f + 0.35f * static_cast<float>(i));
        g.drawLine(c.getX(), y, c.getRight(), y, 1.6f);
        const float kx = c.getX() + c.getWidth() * (i == 1 ? 0.3f : 0.7f);
        g.setColour(P::surface()); g.fillEllipse(kx - 3.5f, y - 3.5f, 7.0f, 7.0f);
        g.setColour(P::text2()); g.drawEllipse(kx - 3.5f, y - 3.5f, 7.0f, 7.0f, 1.6f);
    }
}

void SimpleView::paintModeSwitch(juce::Graphics& g) {
    roundedPanel(g, modeSwitch_, 14.0f, P::surface(), P::border());
    auto inner = modeSwitch_.reduced(4);
    const int w = (inner.getWidth() - 8) / 3;
    const Mode m = currentMode();
    const std::array<std::pair<const char*, juce::Colour>, 3> items {{
        {"Sing", P::sing()}, {"Talk", P::talk()}, {"Synth", P::synth()}}};
    for (int i = 0; i < 3; ++i) {
        auto b = inner.removeFromLeft(w); inner.removeFromLeft(4);
        const bool on = static_cast<int>(m) == i;
        if (on) { g.setColour(items[static_cast<std::size_t>(i)].second); g.fillRoundedRectangle(b.toFloat(), 10.0f); }
        g.setFont(font(15.0f, on));
        g.setColour(on ? P::bg() : P::text2());
        g.drawText(items[static_cast<std::size_t>(i)].first, b, juce::Justification::centred);
    }
}

void SimpleView::paintPackBar(juce::Graphics& g) {
    roundedPanel(g, packName_, 12.0f, P::surface(), P::border2());
    auto r = packName_.reduced(12, 0);
    // folder icon
    auto ic = r.removeFromLeft(16).withSizeKeepingCentre(16, 14).toFloat();
    g.setColour(P::muted());
    juce::Path folder;
    folder.addRoundedRectangle(ic.getX(), ic.getY() + 2.0f, ic.getWidth(), ic.getHeight() - 2.0f, 2.0f);
    g.strokePath(folder, juce::PathStrokeType(1.5f));
    r.removeFromLeft(8);
    auto chev = r.removeFromRight(14);
    g.setColour(P::text()); g.setFont(font(15.0f, true));
#if JUCE_IOS
    g.drawText("Sounds: " + packName(), r, juce::Justification::centredLeft, true);
#else
    g.drawText(packName(), r, juce::Justification::centredLeft, true);
#endif
    juce::Path v; const auto cc = chev.getCentre().toFloat();
    v.startNewSubPath(cc.x - 5.0f, cc.y - 2.5f); v.lineTo(cc.x, cc.y + 2.5f); v.lineTo(cc.x + 5.0f, cc.y - 2.5f);
    g.setColour(P::muted()); g.strokePath(v, juce::PathStrokeType(1.6f));

    roundedPanel(g, moreBtn_, 12.0f, P::surface(), P::border2());
    auto mc = moreBtn_.toFloat().withSizeKeepingCentre(22.0f, 22.0f);
    g.setColour(P::text2()); g.drawEllipse(mc, 1.6f);
    for (int i = -1; i <= 1; ++i) g.fillEllipse(mc.getCentreX() + 4.5f * static_cast<float>(i) - 1.3f, mc.getCentreY() - 1.3f, 2.6f, 2.6f);
    if (currentMode() != Mode::Other && isDirty()) {   // unsaved changes
        const auto dot = juce::Rectangle<float>(static_cast<float>(moreBtn_.getRight()) - 13.0f, static_cast<float>(moreBtn_.getY()) + 5.0f, 8.0f, 8.0f);
        g.setColour(P::surface()); g.fillEllipse(dot.expanded(2.0f));
        g.setColour(accent()); g.fillEllipse(dot);
    }
}

void SimpleView::paintCard(juce::Graphics& g) {
    roundedPanel(g, card_, 18.0f, P::surface(), P::border());
    auto c = card_.reduced(16, 14);
    auto status = c.removeFromTop(16);
    g.setFont(font(12.0f));
    const bool listening = inLevel_ > 0.15f;
    // Talk phrase done: say so quietly, in the status line.
    const bool phraseDone = phraseDoneShown_;
    g.setColour(phraseDone ? P::talk() : listening ? P::meter() : P::dim());
    g.fillEllipse(static_cast<float>(status.getX()), static_cast<float>(status.getCentreY() - 4), 8.0f, 8.0f);
    const auto statusText = phraseDone ? juce::String::fromUTF8("End of phrase \xc2\xb7 guitar only")
                                       : juce::String(listening ? "Listening" : "Waiting for guitar");
    const auto statusRow = status;   // the text goes in what the meters leave (below)
    // In and Out meters, each with a peak-hold readout like Logic's: the loudest
    // level (dBFS) since the patch changed. Amber from -6, red from -1 (about to
    // clip). Click a readout to reset both.
    {
        const int avail = status.getWidth() - 150;   // leave room for the status text
        const int mw = juce::jlimit(36, 110, avail / 2 - 84);
        auto meterGroup = [&](const juce::String& label, float level, float holdDb, juce::Rectangle<int>& peakRect) {
            peakRect = status.removeFromRight(46).withSizeKeepingCentre(46, 20);
            auto m = status.removeFromRight(mw).withSizeKeepingCentre(mw, 6).toFloat();
            g.setFont(font(12.0f));
            g.setColour(P::muted());
            g.drawText(label, status.removeFromRight(30).withTrimmedRight(6), juce::Justification::centredRight);
            g.setColour(juce::Colour(0xff2a2e37)); g.fillRoundedRectangle(m, 3.0f);
            g.setColour(P::meter()); g.fillRoundedRectangle(m.withWidth(m.getWidth() * level), 3.0f);
            const bool any = holdDb > -99.0f;
            const auto holdCol = holdDb >= -1.0f ? P::danger() : holdDb > -6.0f ? P::synth() : P::text2();
            if (any) {   // tick where the peak reached
                const float x = m.getX() + m.getWidth() * gainToMeter(juce::Decibels::decibelsToGain(holdDb));
                g.setColour(holdCol);
                g.fillRect(juce::jlimit(m.getX(), m.getRight() - 2.0f, x - 1.0f), m.getY() - 2.0f, 2.0f, m.getHeight() + 4.0f);
            }
            g.setColour(any ? holdCol : P::dim());
            g.drawText(any ? juce::String(holdDb, 1) : juce::String::fromUTF8("\xe2\x80\x93"),
                       peakRect, juce::Justification::centredRight);
            status.removeFromRight(10);
        };
        meterGroup("Out", outLevel_, outPeakHoldDb_, outPeakRect_);
        meterGroup("In", inLevel_, inPeakHoldDb_, inPeakRect_);
    }
    {   // Status, then the pluck-to-sound delay (G26): "Listening · 11 ms".
        const float ms = processor_.roundTripLatencyMs();
        auto text = statusRow.withRight(status.getRight()).withTrimmedLeft(14);
        g.setFont(font(12.0f));
        g.setColour(phraseDone ? P::text2() : P::muted());
        const float tw = juce::GlyphArrangement::getStringWidth(font(12.0f), statusText);
        g.drawFittedText(statusText, text.removeFromLeft(std::min(text.getWidth(), static_cast<int>(tw) + 2)),
                         juce::Justification::centredLeft, 1, 0.8f);
        if (ms > 0.0f && text.getWidth() > 40) {
            latencyRect_ = text.withWidth(std::min(text.getWidth(), 70));
            g.setColour(ms > 25.0f ? P::synth() : P::dim());   // amber when it starts to feel late
            g.drawText(juce::String::fromUTF8(" \xc2\xb7 ") + juce::String(juce::roundToInt(ms)) + " ms", latencyRect_,
                       juce::Justification::centredLeft, true);
        } else {
            latencyRect_ = {};
        }
    }

    // Big readout: note -> what it produced.
    auto ro = readout_;
    g.setFont(font(56.0f, true));
    const juce::String note = noteName(lastNoteMidi_);
    const float nw = juce::GlyphArrangement::getStringWidth(font(56.0f, true), note);
    g.setColour(P::text());
    g.drawText(note, ro.removeFromLeft(static_cast<int>(nw) + 4), juce::Justification::centredLeft);
    ro.removeFromLeft(10);
    auto arrow = ro.removeFromLeft(24).toFloat().withSizeKeepingCentre(20.0f, 20.0f);
    g.setColour(P::dim());
    g.drawArrow({arrow.getX(), arrow.getCentreY(), arrow.getRight(), arrow.getCentreY()}, 2.0f, 10.0f, 10.0f);
    ro.removeFromLeft(10);
    g.setColour(accent());
    g.setFont(font(56.0f, true));
    g.drawText(outputText(), ro, juce::Justification::centredLeft, true);

    const Mode m = currentMode();
    auto button = [&](juce::Rectangle<int> b, const juce::String& text, juce::Colour stroke) {
        if (b.isEmpty()) return;
        roundedPanel(g, b, 10.0f, P::surface(), stroke);
        g.setFont(font(13.0f)); g.setColour(P::text2());
        g.drawText(text, b, juce::Justification::centred);
    };
    if (m == Mode::Sing || m == Mode::Talk) {
        g.setFont(font(11.0f)); g.setColour(P::muted());
        auto lbl = wave_.withY(editSlicesBtn_.getY()).withHeight(editSlicesBtn_.getHeight());
        if (m == Mode::Sing)
            g.drawText(juce::String(static_cast<int>(groupVowels(processor_.sungBankForUi()).keys.size())) + " vowel slices",
                       lbl, juce::Justification::centredLeft);
        else if (kitScene()) {
            // The kit's "Try:" hint (frets to play) when it has one, else how many sounds.
            const auto hint = kitHintMatches_(kit_) ? kit_.extra.getProperty("try", {}).toString() : juce::String();
            const auto t = hint.isNotEmpty() ? "Try: " + hint : juce::String(static_cast<int>(kit_.sounds.size())) + " sounds";
            g.setColour(hint.isNotEmpty() ? P::text2() : P::muted());
            g.drawFittedText(t, lbl.withRight(editSlicesBtn_.getX() - 8), juce::Justification::centredLeft, 1, 0.8f);
        }
        else {
            // Count what the waveform shows, plus how the phrase was sliced.
            juce::String t = juce::String(processor_.currentSyllableCount()) + " slices";
            const auto ph = processor_.lastPhonemeClip();
            const auto v1 = processor_.lastV1Clip();
            if ((!ph || ph->samples.empty()) && v1 && !v1->samples.empty()) {
                const auto& how = processor_.lastTalkSlicing();
                const bool syl = how.find("syllables") != std::string::npos;
                t = juce::String(static_cast<int>(v1->words.size())) + (syl ? " syllables" : " words");
                if (how.rfind("engine word marks", 0) == 0)       t << juce::String::fromUTF8(" \xc2\xb7 voice timing");
                else if (how.rfind("one word at a time", 0) == 0) t << juce::String::fromUTF8(" \xc2\xb7 one at a time");
                else if (how.rfind("audio gaps", 0) == 0)         t << juce::String::fromUTF8(" \xc2\xb7 from pauses");
            }
            g.drawText(t, lbl, juce::Justification::centredLeft);
        }
        button(editSlicesBtn_, kitScene() ? "Edit kit" : "Edit slices", P::border2());
    }
    if (m == Mode::Sing)  paintSingWave(g, wave_);
    if (m == Mode::Talk && kitScene()) paintKitChart_(g, wave_);
    else if (m == Mode::Talk)  paintTalkWave(g, wave_);
    if (m == Mode::Synth) {
        button(replayBtn_, juce::String::fromUTF8("\xe2\x96\xb6  Replay ") + noteName(lastNoteMidi_ >= 0 ? lastNoteMidi_ : 40),
               P::synth());
        auto t = replayToggle_;
        auto box = t.removeFromRight(20).withSizeKeepingCentre(18, 18).toFloat();
        g.setColour(replayOnChange_ ? P::synth() : P::border2());
        if (replayOnChange_) g.fillRoundedRectangle(box, 4.0f); else g.drawRoundedRectangle(box, 4.0f, 1.5f);
        if (replayOnChange_) {
            juce::Path tick; tick.startNewSubPath(box.getX() + 4, box.getCentreY()); tick.lineTo(box.getX() + 8, box.getBottom() - 5);
            tick.lineTo(box.getRight() - 4, box.getY() + 5);
            g.setColour(P::bg()); g.strokePath(tick, juce::PathStrokeType(2.0f));
        }
        g.setFont(font(13.0f)); g.setColour(P::text2());
        g.drawText("Replay on change", t.withTrimmedRight(6), juce::Justification::centredRight);
        if (!talkBoxShown_()) paintSynthScope(g, wave_);
    }
}


namespace {
// Short names for the GM Level 1 percussion keys 35-81 (drum kits' cells).
const char* gmShort(int key) {
    static const char* n[47] = {
        "Kick 2", "Kick", "Stick", "Snare", "Clap", "Snare 2", "Floor", "C.Hat", "Floor 2", "Pedal", "Tom L",
        "O.Hat", "Tom", "Tom M", "Crash", "Tom H", "Ride", "China", "Bell", "Tamb", "Splash", "Cowbell",
        "Crash 2", "Vibra", "Ride 2", "Bongo", "Bongo L", "Conga", "Conga", "Conga L", "Timb", "Timb L",
        "Agogo", "Agogo L", "Cabasa", "Maraca", "Whistl", "Whistl", "Guiro", "Guiro", "Claves", "Block",
        "Block L", "Cuica", "Cuica", "Tri", "Tri" };
    return key >= 35 && key <= 81 ? n[key - 35] : nullptr;
}
// Drum colours by family, so the kit reads at a glance.
juce::Colour gmColour(int key) {
    if (key == 35 || key == 36) return juce::Colour(0xffff7a70);                        // kicks
    if (key >= 37 && key <= 40) return juce::Colour(0xfff5c84c);                        // snares, stick, clap
    if (key == 42 || key == 44 || key == 46) return juce::Colour(0xff2fd3b5);           // hi-hats
    if (key == 41 || key == 43 || key == 45 || key == 47 || key == 48 || key == 50)
        return juce::Colour(0xffff9a3c);                                                  // toms
    if (key == 49 || key == 51 || key == 52 || key == 53 || key == 55 || key == 57 || key == 59)
        return juce::Colour(0xff3eafff);                                                  // cymbals
    return juce::Colour(0xffc792ff);                                                      // percussion
}
constexpr int kChartMaxFret = 22;
const char* kStringNames[6] = {"E", "A", "D", "G", "B", "e"};   // low to high
} // namespace

// Which sound a string/fret plays and whether its cell shows it. A sound on one
// note shows once, at its lowest fret (for drum kits that is the
// guitar-drums-v1 layout: core kit in first position, percussion up the high
// E string); a sound over a range of notes shows on every fret it covers.
static int kitSoundForCell(const Pack& kit, int string, int fret) {
    const int midi = kitui::kOpen[string] + fret;
    for (int i = 0; i < static_cast<int>(kit.sounds.size()); ++i) {
        const auto& k = kit.sounds[static_cast<std::size_t>(i)];
        if (midi < k.lo || midi > k.hi) continue;
        if (k.lo == k.hi) {   // one note: only its lowest-fret position
            int best = -1;
            for (int s = 0; s < 6; ++s)
                if (midi - kitui::kOpen[s] >= 0 && midi - kitui::kOpen[s] <= kChartMaxFret) best = s;
            if (best != string) return -1;
        }
        return i;   // first match, as KeyedPlayer::pick
    }
    return -1;
}

// Lays out the per-fret labels: one row per string (low E first),
// each fret that plays something as a chip "fret name", wrapping as needed.
// Sounds that cover a range of notes (instruments) get one summary line.
SimpleView::KitList SimpleView::kitListLayout_(juce::Rectangle<int> area) const {
    KitList L;
    const auto chipFont = font(12.0f, true), fretFont = font(11.0f);
    const int rowH = 22, gap = 3, labelW = 18;
    int y = area.getY() + 22;   // below the caption
    bool anyChip = false;
    // An instrument plays the note you play; one zone that happens to cover a
    // single note is still part of it, not a sound to label.
    const bool melodic = kit_.kitType() == "melodic";
    // Low E first, as you see the strings looking down at the guitar: the core
    // kit (first position on the five lower strings) shows without scrolling,
    // the long percussion run up the high E string comes last.
    for (int row = 0; row < 6; ++row) {
        const int s = row;
        int x = area.getX() + labelW;
        bool rowHas = false;
        const int rowTop = y;
        for (int f = 0; f <= kChartMaxFret; ++f) {
            const int i = kitSoundForCell(kit_, s, f);
            if (i < 0 || melodic || kit_.sounds[static_cast<std::size_t>(i)].lo != kit_.sounds[static_cast<std::size_t>(i)].hi) continue;
            const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
            const juce::String name = kit_.kitType() == "drums" && gmShort(k.gm) ? juce::String(gmShort(k.gm)) : juce::String(k.name);
            const juce::String fret = f == 0 ? juce::String("open") : juce::String(f);
            const int w = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(fretFont, fret)
                                                     + juce::GlyphArrangement::getStringWidth(chipFont, name))) + 22;
            if (x + w > area.getRight() && x > area.getX() + labelW) { x = area.getX() + labelW; y += rowH + gap; }
            L.chips.push_back({juce::Rectangle<int>(x, y, std::min(w, area.getWidth() - labelW), rowH), s, f, i, name, fret});
            x += w + gap;
            rowHas = anyChip = true;
        }
        if (rowHas) { L.rows.push_back({s, rowTop}); y += rowH + gap + 2; }
    }
    int rangeSounds = 0, lo = 127, hi = 0;
    for (const auto& k : kit_.sounds)
        if (k.lo != k.hi || melodic) { ++rangeSounds; lo = std::min(lo, k.lo); hi = std::max(hi, k.hi); }
    if (rangeSounds > 0) {
        L.summary = (anyChip ? juce::String("Other notes") : juce::String("Plays the note you play, anywhere on the neck"))
                  + juce::String::fromUTF8(" \xc2\xb7 ") + kitui::noteName(lo) + juce::String::fromUTF8("\xe2\x80\x93") + kitui::noteName(hi)
                  + juce::String::fromUTF8(" \xc2\xb7 ") + juce::String(rangeSounds) + (rangeSounds == 1 ? " recording" : " recordings");
        L.summaryY = y;
        y += 22;
    }
    L.height = y - area.getY() + 2;
    return L;
}

void SimpleView::paintKitChart_(juce::Graphics& g, juce::Rectangle<int> area) {
    if (kit_.sounds.empty()) {
        g.setFont(font(13.0f)); g.setColour(P::dim());
        g.drawText("No sounds yet", area, juce::Justification::centred);
        kitList_ = {};
        return;
    }
    // Scrolls when the card is shorter than the list (caption stays put).
    const int contentH = kitListLayout_(area.withHeight(2000)).height;
    kitScrollMax_ = std::max(0, contentH - area.getHeight());
    kitScroll_ = juce::jlimit(0, kitScrollMax_, kitScroll_);
    kitList_ = kitListLayout_(area.translated(0, -kitScroll_));
    auto body = area.withTrimmedTop(21);
    kitListBody_ = body;   // hit testing: only chips that show
    const bool drums = kit_.kitType() == "drums";
    // The sound that just played, by name (the player's list skips sounds without audio).
    const auto map = processor_.graph().keyedPlayer().map();
    const int lastIdx = processor_.graph().keyedPlayer().lastSoundIndex();
    const juce::String lastName = (map && lastIdx >= 0 && lastIdx < static_cast<int>(map->sounds.size()))
                                      ? juce::String(map->sounds[static_cast<std::size_t>(lastIdx)].name) : juce::String();
    juce::String focusText;
    {   // the list scrolls under the caption
    juce::Graphics::ScopedSaveState clipState(g);
    g.reduceClipRegion(body);
    // String names.
    g.setFont(font(12.0f, true)); g.setColour(P::muted());
    for (const auto& r : kitList_.rows)
        g.drawText(kStringNames[r.string], juce::Rectangle<int>(area.getX(), r.y, 18, 22), juce::Justification::centredLeft);
    // Chips: "fret  name", coloured by sound (drums by family).
    for (const auto& c : kitList_.chips) {
        const auto& k = kit_.sounds[static_cast<std::size_t>(c.sound)];
        const auto col = drums && k.gm >= 0 ? gmColour(k.gm) : kitui::soundColour(c.sound);
        const bool lit = lastName.isNotEmpty() && juce::String(k.name) == lastName;
        const bool focus = kitFocusCell_ == c.string * 100 + c.fret;
        const auto r = c.r.toFloat();
        g.setColour(col.withAlpha(lit ? 0.9f : 0.16f)); g.fillRoundedRectangle(r, 7.0f);
        g.setColour(focus ? P::text() : col.withAlpha(lit ? 1.0f : 0.55f)); g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, focus ? 1.5f : 1.0f);
        auto t = c.r.reduced(8, 0);
        g.setFont(font(11.0f)); g.setColour(lit ? P::bg() : P::muted());
        const int fw = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(font(11.0f), c.fretText)));
        g.drawText(c.fretText, t.removeFromLeft(fw), juce::Justification::centredLeft);
        t.removeFromLeft(5);
        g.setFont(font(12.0f, true)); g.setColour(lit ? P::bg() : P::text());
        g.drawText(c.name, t, juce::Justification::centredLeft, true);
        if (focus)
            focusText = juce::String(c.string == 0 ? "Low E" : c.string == 5 ? "High E" : kStringNames[c.string]) + " string"
                      + juce::String::fromUTF8(" \xc2\xb7 ") + (c.fret == 0 ? juce::String("open") : "fret " + juce::String(c.fret))
                      + juce::String::fromUTF8(" \xe2\x86\x92 ") + juce::String(k.name);
    }
    if (kitList_.summary.isNotEmpty()) {
        g.setFont(font(12.5f)); g.setColour(P::text2());
        g.drawText(kitList_.summary, juce::Rectangle<int>(area.getX(), kitList_.summaryY, area.getWidth(), 20), juce::Justification::centredLeft, true);
    }
    if (kitScroll_ < kitScrollMax_) {   // more below: fade + arrow
        auto fade = body.removeFromBottom(26).toFloat();
        g.setGradientFill(juce::ColourGradient(P::surface().withAlpha(0.0f), 0.0f, fade.getY(), P::surface(), 0.0f, fade.getBottom(), false));
        g.fillRect(fade);
    }
    }
    // Caption: what's under the pointer / finger, else the last sound played, else a hint.
    auto caption = area.withHeight(20);
    if (kitScroll_ < kitScrollMax_) {   // more below
        g.setColour(P::muted()); g.setFont(font(11.5f));
        g.drawText(juce::String::fromUTF8("scroll for more \xe2\x86\x93"), caption.removeFromRight(110), juce::Justification::centredRight);
    }
    g.setFont(font(12.5f, focusText.isNotEmpty()));
    if (focusText.isNotEmpty()) { g.setColour(P::text()); g.drawText(focusText, caption, juce::Justification::centredLeft, true); }
    else if (lastName.isNotEmpty()) { g.setColour(P::text2()); g.drawText(juce::String::fromUTF8("Last played \xc2\xb7 ") + lastName, caption, juce::Justification::centredLeft, true); }
    else if (!kitList_.chips.empty()) {
        g.setColour(P::muted());
        g.drawText(juce::String("Where each sound is: string, then fret") + juce::String::fromUTF8(" \xc2\xb7 other notes: ")
                       + juce::String(kitui::unmappedLabel(kit_.unmapped)).toLowerCase(),
                   caption, juce::Justification::centredLeft, true);
    }
}

int SimpleView::kitCellAt_(juce::Point<int> p) const {
    if (!kitListBody_.contains(p)) return -1;
    for (const auto& c : kitList_.chips)
        if (c.r.contains(p)) return c.string * 100 + c.fret;
    return -1;
}

void SimpleView::mouseMove(const juce::MouseEvent& e) {
    const bool chart = currentMode() == Mode::Talk && kitScene() && wave_.contains(e.getPosition());
    const int cell = chart ? kitCellAt_(e.getPosition()) : -1;
    if (cell != kitFocusCell_) { kitFocusCell_ = cell; repaint(wave_); }
}

void SimpleView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (currentMode() == Mode::Talk && kitScene() && wave_.contains(e.getPosition()) && kitScrollMax_ > 0) {
        kitScroll_ = juce::jlimit(0, kitScrollMax_, kitScroll_ - juce::roundToInt(w.deltaY * 240.0f));
        repaint(wave_);
        return;
    }
    juce::Component::mouseWheelMove(e, w);
}

bool SimpleView::anyOverlayOpen_() const {
    return (settings_ != nullptr && settings_->isVisible()) || (rate_ != nullptr && rate_->isVisible()) || (kitBrowser_ != nullptr && kitBrowser_->isVisible())
        || (editSlices_ != nullptr && editSlices_->isVisible()) || (kitEditor_ != nullptr && kitEditor_->isVisible())
        || (welcome_ != nullptr && welcome_->isVisible());
}

bool SimpleView::talkWaveDown_() const {
    return talkPressOnWave_;   // set in mouseDown, cleared on release
}

void SimpleView::mouseDrag(const juce::MouseEvent& e) {
    if (talkWaveDown_() && wave_.contains(e.getMouseDownPosition())) {
        const int dx = e.getDistanceFromDragStartX();
        if (!talkDragging_ && std::abs(dx) > 6 && std::abs(dx) > std::abs(e.getDistanceFromDragStartY())) talkDragging_ = true;
        if (talkDragging_ && talkSegMax_ > 0.0f) {   // sideways scroll, like a list on iPhone
            talkManualOffset_ = juce::jlimit(0.0f, talkSegMax_, talkDragFrom_ - static_cast<float>(dx));
            repaint(wave_);
        }
        return;
    }
    if (currentMode() == Mode::Talk && kitScene() && wave_.contains(e.getMouseDownPosition()) && kitScrollMax_ > 0) {
        if (kitDragStart_ < 0) kitDragStart_ = kitScroll_;
        kitScroll_ = juce::jlimit(0, kitScrollMax_, kitDragStart_ - e.getDistanceFromDragStartY());
        repaint(wave_);
    }
}

void SimpleView::mouseUp(const juce::MouseEvent& e) {
    kitDragStart_ = -1;
    const int dx = e.getDistanceFromDragStartX(), dy = e.getDistanceFromDragStartY();
    if (talkWaveDown_() && wave_.contains(e.getMouseDownPosition())) {
        const bool moved = talkDragging_ || !tap::isTap(e);   // a scroll (either way, measured on screen), not a tap
        const bool scrolled = talkDragging_ && talkSegMax_ > 0.0f;
        talkDragging_ = false;
        talkPressOnWave_ = false;
        if (scrolled) return;
        if (moved) {   // nothing to scroll: a sideways swipe here still changes the sound
            if (std::abs(dx) > 70 && std::abs(dx) > 2 * std::abs(dy)) stepSound_(dx < 0 ? +1 : -1);
            return;
        }
        // Tap a word on the waveform: the next pluck starts there (G26).
        const float x = static_cast<float>(e.getMouseDownX() - wave_.getX()) + talkSegOffset_;
        for (std::size_t i = 0; i + 1 < talkSegX_.size(); ++i)
            if (x >= talkSegX_[i] && x < talkSegX_[i + 1]) {
                processor_.cueSpoken(static_cast<int>(i));
                repaint(card_);
                return;
            }
        return;
    }
    // Swipe left / right on the sound's card: next / previous sound (G26).
    if (card_.contains(e.getMouseDownPosition()) && std::abs(dx) > 70 && std::abs(dx) > 2 * std::abs(dy)) {
        stepSound_(dx < 0 ? +1 : -1);
        return;
    }
    if (tap::isTap(e)) tapAt_(tap::atPress(e));
}

void SimpleView::mouseExit(const juce::MouseEvent&) {
    if (kitFocusCell_ >= 0) { kitFocusCell_ = -1; repaint(wave_); }
}

// The older kit view: one lane per sound, the one that just played lit up.
// Kept; the fret chart (paintKitChart_) replaced it on the main screen, 2026-12-06.
void SimpleView::paintKitLanes_(juce::Graphics& g, juce::Rectangle<int> w) {
        const int n = static_cast<int>(kit_.sounds.size());
        const auto map = processor_.graph().keyedPlayer().map();
        const int lastIdx = processor_.graph().keyedPlayer().lastSoundIndex();
        const std::string lastName = (map && lastIdx >= 0 && lastIdx < static_cast<int>(map->sounds.size()))
                                         ? map->sounds[static_cast<std::size_t>(lastIdx)].name : std::string();
        if (n == 0) {
            g.setFont(font(13.0f)); g.setColour(P::dim());
            g.drawText("No sounds yet", w, juce::Justification::centred);
        }
        const int laneW = n > 0 ? std::max(24, (w.getWidth() - (n - 1) * 4) / n) : 0;
        for (int i = 0; i < n && i * (laneW + 4) < w.getWidth(); ++i) {
            const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
            juce::Rectangle<int> lane(w.getX() + i * (laneW + 4), w.getY(), laneW, w.getHeight());
            const bool lit = k.name == lastName;
            const auto c = kitui::soundColour(i);
            roundedPanel(g, lane, 8.0f, lit ? c.withAlpha(0.18f) : P::bg(), lit ? c : P::border());
            auto body = lane.reduced(4, 4).withTrimmedBottom(16).toFloat();
            if (k.samples && !k.samples->empty()) {
                g.setColour(c.withAlpha(lit ? 1.0f : 0.6f));
                const int cols = static_cast<int>(body.getWidth());
                for (int x = 0; x < cols; x += 2) {
                    const auto a = k.samples->size() * static_cast<std::size_t>(x) / static_cast<std::size_t>(cols);
                    const auto b = std::min(k.samples->size(), k.samples->size() * static_cast<std::size_t>(x + 2) / static_cast<std::size_t>(cols));
                    float pk = 0.0f;
                    for (auto j = a; j < b; ++j) pk = std::max(pk, std::abs((*k.samples)[j]));
                    const float h = std::max(1.0f, pk * body.getHeight());
                    g.fillRect(body.getX() + static_cast<float>(x), body.getCentreY() - h * 0.5f, 1.2f, h);
                }
            }
            g.setFont(font(10.0f, lit)); g.setColour(lit ? P::text() : P::muted());
            g.drawText(juce::String(k.name), lane.removeFromBottom(16).reduced(3, 0), juce::Justification::centred, true);
        }
}

void SimpleView::paintSingWave(juce::Graphics& g, juce::Rectangle<int> r) {
    const auto groups = groupVowels(processor_.sungBankForUi());
    const int n = static_cast<int>(groups.keys.size());
    const auto load = processor_.sungDirectLoadState();
    if (n == 0 || load == PluginProcessor::SungDirectLoadState::Loading) {
        g.setFont(font(13.0f)); g.setColour(P::muted());
        g.drawText(load == PluginProcessor::SungDirectLoadState::Loading
                       ? juce::String::fromUTF8("Loading voice\xe2\x80\xa6 ") + juce::String(processor_.sungDirectLoadProgressPercent()) + "%"
                       : juce::String("No voice loaded"),
                   r, juce::Justification::centred);
        return;
    }
    const std::uint32_t mask = processor_.sungVowelMask();
    const int cur = currentVowelKey(processor_, groups);
    const float segW = static_cast<float>(r.getWidth()) / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        const auto& clip = groups.firstGrain[static_cast<std::size_t>(i)];
        const bool on = (mask & (1u << i)) != 0;
        g.setColour(!on ? juce::Colour(0xff2e323b) : (i == cur ? P::sing() : P::sing().darker(0.9f)));
        const float x0 = static_cast<float>(r.getX()) + segW * static_cast<float>(i);
        if (clip && !clip->samples.empty()) {
            const int bars = std::max(4, static_cast<int>((segW - 6.0f) / 3.0f));
            const std::size_t per = std::max<std::size_t>(1, clip->samples.size() / static_cast<std::size_t>(bars));
            float peak = 1e-4f;
            for (float v : clip->samples) peak = std::max(peak, std::abs(v));
            for (int b = 0; b < bars; ++b) {
                float m = 0.0f;
                for (std::size_t k = 0; k < per && static_cast<std::size_t>(b) * per + k < clip->samples.size(); ++k)
                    m = std::max(m, std::abs(clip->samples[static_cast<std::size_t>(b) * per + k]));
                const float h = std::max(2.0f, m / peak * static_cast<float>(r.getHeight()) * 0.9f);
                g.fillRoundedRectangle(x0 + 3.0f + static_cast<float>(b) * 3.0f, static_cast<float>(r.getCentreY()) - h * 0.5f, 2.0f, h, 1.0f);
            }
        }
    }
    // Vowel buttons directly under their slice.
    auto row = vowelRow_;
    for (int i = 0; i < n; ++i) {
        auto b = juce::Rectangle<float>(static_cast<float>(row.getX()) + segW * static_cast<float>(i) + 3.0f,
                                        static_cast<float>(row.getY()), segW - 6.0f, static_cast<float>(row.getHeight()));
        const bool on = (mask & (1u << i)) != 0;
        const bool now = i == cur && on;
        if (now) { g.setColour(P::sing()); g.fillRoundedRectangle(b, 10.0f); }
        else if (on) {
            g.setColour(juce::Colour(0xff12302b)); g.fillRoundedRectangle(b, 10.0f);
            g.setColour(P::sing()); g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
        } else {
            g.setColour(P::border2());
            const float dl[] = {4.0f, 3.0f};
            juce::Path p; p.addRoundedRectangle(b.reduced(0.5f), 10.0f);
            juce::Path dashed; juce::PathStrokeType(1.0f).createDashedStroke(dashed, p, dl, 2);
            g.fillPath(dashed);
        }
        const auto label = vowelLabel(groups.keys[static_cast<std::size_t>(i)], i);
        g.setFont(font(15.0f, on));
        g.setColour(now ? P::bg() : on ? P::text() : P::dim());
        g.drawText(label, b.toNearestInt(), juce::Justification::centred);
        if (!on) {
            const float w = juce::GlyphArrangement::getStringWidth(font(15.0f), label);
            g.drawLine(b.getCentreX() - w * 0.5f, b.getCentreY(), b.getCentreX() + w * 0.5f, b.getCentreY(), 1.0f);
        }
    }
}

void SimpleView::paintTalkWave(juce::Graphics& g, juce::Rectangle<int> r) {
    talkSegX_.clear();   // set again below once there is a phrase to tap
    // Making the voice: a spinner where the new phrase will appear.
    if (!pendingSay_.empty()) {
        const float t = static_cast<float>(juce::Time::currentTimeMillis() - pendingSayStarted_) / 1000.0f;
        const float d = 22.0f;
        auto row = r.toFloat().withSizeKeepingCentre(std::min(static_cast<float>(r.getWidth()), 260.0f), d);
        const auto circle = row.removeFromLeft(d).reduced(2.0f);
        g.setColour(P::talk().withAlpha(0.2f));
        g.drawEllipse(circle, 3.0f);
        juce::Path arc;
        const float a0 = t * juce::MathConstants<float>::twoPi * 1.2f;
        arc.addCentredArc(circle.getCentreX(), circle.getCentreY(), circle.getWidth() * 0.5f, circle.getHeight() * 0.5f,
                          0.0f, a0, a0 + juce::MathConstants<float>::pi * 0.6f, true);
        g.setColour(P::talk());
        g.strokePath(arc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setFont(font(13.0f)); g.setColour(P::text2());
        g.drawText(juce::String::fromUTF8("Making the voice\xe2\x80\xa6 ") + juce::String(t, 1) + " s",
                   row.withTrimmedLeft(10.0f).toNearestInt(), juce::Justification::centredLeft);
        return;
    }
    if (juce::Time::currentTimeMillis() < sayErrorUntil_) {
        g.setFont(font(13.0f)); g.setColour(juce::Colour(0xffff7a62));
        g.drawText(sayError_, r, juce::Justification::centred);
        return;
    }
    auto clip = processor_.lastPhonemeClip();
    if (!clip || clip->samples.empty()) clip = processor_.lastV1Clip();
    if (!clip || clip->samples.empty()) {
        g.setFont(font(13.0f)); g.setColour(P::muted());
        g.drawText("Type some words and press Say it", r, juce::Justification::centred);
        return;
    }
    if (clip.get() != talkClipSeen_) { talkClipSeen_ = clip.get(); talkManualOffset_ = -1.0f; }   // a new phrase starts unscrolled
    // Segments: v2 syllables, else v1 syllables, else words.
    struct Seg { std::size_t a, b; juce::String label; };
    std::vector<Seg> segs;
    if (!clip->sylsV2.empty()) {
        for (const auto& s : clip->sylsV2) segs.push_back({s.startSample, s.endSample, {}});
        // Label from words: split each word across the syllables inside it.
        for (const auto& w : clip->words) {
            std::vector<std::size_t> idx;
            for (std::size_t i = 0; i < segs.size(); ++i)
                if (segs[i].a >= w.startSample && segs[i].a < w.endSample) idx.push_back(i);
            const auto parts = splitWord(juce::String(w.word), static_cast<int>(idx.size()));
            for (std::size_t k = 0; k < idx.size() && k < parts.size(); ++k) segs[idx[k]].label = parts[k];
        }
        if (clip->words.empty()) {
            // No word map (e.g. a TTS phrase): spread the scene's words over the
            // syllables using a vowel-group count per word.
            const auto words = processor_.activeSceneWords();
            std::size_t si = 0;
            for (const auto& w : words) {
                const juce::String word(w);
                int groupsN = 0; bool prevV = false;
                for (auto ch : word) { const bool v = juce::String("aeiouyAEIOUY").containsChar(ch); if (v && !prevV) ++groupsN; prevV = v; }
                const auto parts = splitWord(word, std::max(1, groupsN));
                for (const auto& part : parts) { if (si < segs.size()) segs[si++].label = part; }
            }
        }
    } else {
        // Note-stepped player: draw exactly the list it steps through, labelled
        // from that same list (Talk keeps labels and cuts in clip->words).
        const auto& player = processor_.graph().noteSteppedPlayer();
        const auto& list = player.steppingSyllables() && !clip->syllables.empty() ? clip->syllables : clip->words;
        for (const auto& w : list) segs.push_back({w.startSample, w.endSample, juce::String::fromUTF8(w.word.c_str())});
    }
    // Highlight what the NEXT pluck will play (read from the player itself);
    // once a one-shot phrase is done, everything shows as played.
    // Also the slice sounding NOW (filled as it plays) — note-stepped only.
    int cur = 0, now = -1;
    std::size_t playAt = 0;
    if (!clip->sylsV2.empty()) {
        cur = processor_.currentSyllableIndex();
    } else {
        const auto& player = processor_.graph().noteSteppedPlayer();
        const int next = player.nextSegmentIndex();
        cur = next >= 0 ? next : static_cast<int>(segs.size());
        now = player.soundingSegmentIndex();
        playAt = player.playSample();
        if (now >= static_cast<int>(segs.size())) now = -1;
    }
    // Scroll anchor: the next slice, so a long phrase moves once per pluck
    // (anchoring on the sounding slice too made it jump twice).
    const int focus = cur;
    const auto total = static_cast<float>(clip->samples.size());
    // Layout: each slice gets its share of the width by duration, but never
    // less than its label needs, so short words ("a", "the") stay readable.
    // Long phrases scroll so the highlighted slice stays in view.
    const float natural = static_cast<float>(r.getWidth());
    const auto labelFont = font(13.0f, true);
    std::vector<float> segX(segs.size() + 1, 0.0f);
    {
        std::vector<float> w(segs.size());
        float minSum = 0.0f;
        for (std::size_t i = 0; i < segs.size(); ++i) {
            w[i] = juce::GlyphArrangement::getStringWidth(labelFont, segs[i].label) + 10.0f;
            minSum += w[i];
        }
        // Spread the room left over by duration.
        const float extra = std::max(0.0f, natural - minSum);
        float segTotal = 0.0f;
        for (const auto& sg : segs) segTotal += static_cast<float>(sg.b - sg.a);
        for (std::size_t i = 0; i < segs.size(); ++i) {
            const float share = segTotal > 0.0f ? static_cast<float>(segs[i].b - segs[i].a) / segTotal : 0.0f;
            segX[i + 1] = segX[i] + w[i] + extra * share;
        }
    }
    const float needed = segs.empty() ? natural : std::max(natural, segX.back());
    float offset = 0.0f;
    if (needed > natural && focus >= 0 && focus < static_cast<int>(segs.size())) {
        const float curX = segX[static_cast<std::size_t>(focus)];
        offset = juce::jlimit(0.0f, needed - natural, curX - natural * 0.3f);
    }
    // Dragged sideways (G26): stay where the player put it until the next pluck.
    if (talkManualOffset_ >= 0.0f) {
        if (focus == talkManualFocus_) offset = juce::jlimit(0.0f, std::max(0.0f, needed - natural), talkManualOffset_);
        else talkManualOffset_ = -1.0f;
    }
    talkSegX_ = segX;
    talkSegOffset_ = offset;
    talkSegMax_ = std::max(0.0f, needed - natural);
    talkManualFocus_ = talkManualOffset_ >= 0.0f ? talkManualFocus_ : focus;
    g.saveState();
    g.reduceClipRegion(r);
    const float waveH = static_cast<float>(r.getHeight() - 20);
    float peak = 1e-4f;
    for (float v : clip->samples) peak = std::max(peak, std::abs(v));
    // One bar every 3 px of screen, each the peak of the samples under it.
    const int bars = static_cast<int>(needed / 3.0f);
    std::size_t segIdx = 0;
    for (int b = 0; b < bars; ++b) {
        const float x = static_cast<float>(b) * 3.0f;
        // Advance to the slice under this x, then map x back to samples.
        while (segIdx + 1 < segs.size() && x >= segX[segIdx + 1]) ++segIdx;
        std::size_t s0 = 0, s1 = clip->samples.size();
        if (!segs.empty()) {
            const auto& sg = segs[segIdx];
            const float span = std::max(1.0f, segX[segIdx + 1] - segX[segIdx]);
            const float len = static_cast<float>(sg.b - sg.a);
            s0 = sg.a + static_cast<std::size_t>(len * (x - segX[segIdx]) / span);
            s1 = sg.a + static_cast<std::size_t>(len * (x + 3.0f - segX[segIdx]) / span);
        } else {
            s0 = static_cast<std::size_t>(x / natural * total);
            s1 = static_cast<std::size_t>((x + 3.0f) / natural * total);
        }
        s1 = std::min(std::max(s1, s0 + 1), clip->samples.size());
        float m = 0.0f;
        for (std::size_t k = s0; k < s1; ++k) m = std::max(m, std::abs(clip->samples[k]));
        const int si = segs.empty() ? -1 : static_cast<int>(segIdx);
        // Now: solid blue up to the playhead, lighter after it. Next: faint
        // blue inside an outline (drawn below). Played: dark. Ahead: grey.
        juce::Colour c = juce::Colour(0xff4a5060);
        if (si >= 0 && si == now)       c = s0 < playAt ? P::talk() : P::talk().withAlpha(0.45f);
        else if (si >= 0 && si == cur)  c = P::talk().withAlpha(0.35f);
        else if (si >= 0 && si < cur)   c = juce::Colour(0xff2e323b);
        g.setColour(c);
        const float h = std::max(2.0f, m / peak * waveH * 0.95f);
        g.fillRoundedRectangle(static_cast<float>(r.getX()) - offset + x,
                               static_cast<float>(r.getY()) + waveH * 0.5f - h * 0.5f, 2.0f, h, 1.0f);
    }
    for (std::size_t i = 0; i < segs.size(); ++i) {
        const float x0 = static_cast<float>(r.getX()) - offset + segX[i];
        const float x1 = static_cast<float>(r.getX()) - offset + segX[i + 1];
        if (i > 0) { g.setColour(juce::Colour(0xff4a5060)); g.drawVerticalLine(static_cast<int>(x0), static_cast<float>(r.getY()), static_cast<float>(r.getY()) + waveH); }
        const bool isNow = static_cast<int>(i) == now;
        const bool isNext = static_cast<int>(i) == cur && !isNow;
        const auto labelBox = juce::Rectangle<float>(x0, static_cast<float>(r.getBottom() - 18), x1 - x0, 18.0f);
        if (isNext) {
            // Outline around the next slice, a small "next" tag, dashed underline.
            g.setColour(P::talk());
            g.drawRoundedRectangle(juce::Rectangle<float>(x0 + 1.0f, static_cast<float>(r.getY()) + 1.0f,
                                                          x1 - x0 - 2.0f, waveH - 2.0f), 4.0f, 1.5f);
            g.setFont(font(9.0f, true));
            g.drawText("NEXT", juce::Rectangle<float>(x0 + 4.0f, static_cast<float>(r.getY()) + 2.0f, 40.0f, 11.0f).toNearestInt(),
                       juce::Justification::centredLeft, false);
            const float tw = std::min(x1 - x0 - 6.0f, juce::GlyphArrangement::getStringWidth(font(13.0f), segs[i].label));
            const float ux = labelBox.getCentreX() - tw * 0.5f;
            const float dash[] = {3.0f, 2.0f};
            g.drawDashedLine(juce::Line<float>(ux, labelBox.getBottom() - 1.0f, ux + tw, labelBox.getBottom() - 1.0f), dash, 2, 1.5f);
        }
        if (isNow) {
            const float tw = std::min(x1 - x0 - 6.0f, juce::GlyphArrangement::getStringWidth(font(13.0f, true), segs[i].label));
            g.setColour(P::talk());
            g.fillRect(labelBox.getCentreX() - tw * 0.5f, labelBox.getBottom() - 2.0f, tw, 2.0f);
        }
        g.setColour(isNow ? P::talk() : isNext ? P::text() : static_cast<int>(i) < cur ? P::dim() : P::text2());
        g.setFont(font(13.0f, isNow));
        g.drawText(segs[i].label, labelBox.toNearestInt(), juce::Justification::centred, true);
    }
    g.restoreState();
}

void SimpleView::paintSynthScope(juce::Graphics& g, juce::Rectangle<int> r) {
    g.setColour(juce::Colour(0xff2e323b));
    g.drawHorizontalLine(r.getCentreY(), static_cast<float>(r.getX()), static_cast<float>(r.getRight()));
    if (scope_.empty()) return;
    float peak = 1e-3f;
    for (float v : scope_) peak = std::max(peak, std::abs(v));
    juce::Path p;
    const int n = static_cast<int>(scope_.size());
    for (int i = 0; i < n; ++i) {
        const float x = static_cast<float>(r.getX()) + static_cast<float>(r.getWidth()) * static_cast<float>(i) / static_cast<float>(n - 1);
        const float y = static_cast<float>(r.getCentreY()) - scope_[static_cast<std::size_t>(i)] / peak * static_cast<float>(r.getHeight()) * 0.45f;
        if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
    }
    g.setColour(P::synth());
    g.strokePath(p, juce::PathStrokeType(2.0f));
}

// ---------------------------------------------------------------------------
juce::String SimpleView::outputText() const {
    switch (currentMode()) {
        case Mode::Sing: {
            const auto groups = groupVowels(processor_.sungBankForUi());
            const int k = currentVowelKey(processor_, groups);
            if (k < 0) return juce::String::fromUTF8("\xe2\x80\x93");
            return vowelLabel(groups.keys[static_cast<std::size_t>(k)], k);
        }
        case Mode::Talk: {
            if (kitScene()) return kitOutputText_();
            const auto words = processor_.activeSceneWords();
            const int wi = processor_.currentSpokenWordIndex();
            if (wi >= 0 && wi < static_cast<int>(words.size())) return juce::String(words[static_cast<std::size_t>(wi)]);
            return juce::String::fromUTF8("\xe2\x80\x93");
        }
        case Mode::Synth: {
            static const char* sounds[audio::GuitarSynth::kSoundCount] = {"Saw", "Square", "Soft", "Vocal", "Talk box"};
            return sounds[juce::jlimit(0, audio::GuitarSynth::kSoundCount - 1, static_cast<int>(processor_.synthSettingsFromParams().sound))];
        }
        default: return juce::String::fromUTF8("\xe2\x80\x93");
    }
}

// ---------------------------------------------------------------------------
// Presses only start drags and show what's under the finger; every action
// waits for the release (tapAt_), so starting to scroll presses nothing (G26).
void SimpleView::mouseDown(const juce::MouseEvent& e) {
    const auto pt = e.getPosition();
    talkPressOnWave_ = false;
    if (currentMode() == Mode::Talk && kitScene() && wave_.contains(pt)) {   // kit fret chart: the finger names a fret
        kitFocusCell_ = kitCellAt_(pt);
        repaint(wave_);
        return;
    }
    if (currentMode() == Mode::Talk && !kitScene() && wave_.contains(pt) && talkSegX_.size() > 1) {
        // The Talk waveform: a tap picks a word (on release), a drag scrolls it.
        talkDragFrom_ = talkSegOffset_;
        talkDragging_ = false;
        talkPressOnWave_ = true;
    }
}

void SimpleView::tapAt_(const juce::MouseEvent& e) {
    const auto pt = e.getPosition();
    if (inPeakRect_.contains(pt) || outPeakRect_.contains(pt)) { resetPeakHold_(); return; }   // like Logic: click the peak to clear it
    if (currentMode() == Mode::Talk && wave_.contains(pt)) return;   // the waveform and fret chart handle their own touches
    if (settingsBtn_.contains(pt)) { settings_->setVisible(true); settings_->toFront(true); return; }
    if (modeSwitch_.contains(pt)) {   // favourite tiles (were the Sing/Talk/Synth tabs)
        for (std::size_t i = 0; i < favTileRects_.size(); ++i)
            if (favTileRects_[i].contains(pt)) {
                if (i < favTiles_.size()) { auto pick = favTiles_[i].pick; if (pick) pick(); repaint(modeSwitch_); }
                else openKitBrowser_();
                return;
            }
        return;
    }
    if (packName_.contains(pt)) { openKitBrowser_(); return; }   // showPackMenu() is the older pop-up menu
    if (moreBtn_.contains(pt)) { showMoreMenu(); return; }

    const Mode m = currentMode();
    if (m == Mode::Sing && vowelRow_.contains(pt)) {
        const int n = static_cast<int>(groupVowels(processor_.sungBankForUi()).keys.size());
        if (n > 0) {
            const int i = (pt.x - vowelRow_.getX()) * n / std::max(1, vowelRow_.getWidth());
            processor_.setSungVowelMask(processor_.sungVowelMask() ^ (1u << i));
            repaint(card_);
        }
        return;
    }
    if (!replayBtn_.isEmpty() && replayBtn_.contains(pt)) { processor_.requestReplay(); return; }
    if (!replayToggle_.isEmpty() && replayToggle_.contains(pt)) { replayOnChange_ = !replayOnChange_; repaint(card_); return; }
    if (!editSlicesBtn_.isEmpty() && editSlicesBtn_.contains(pt) && m == Mode::Talk && kitScene()) {
        openKitEditor_(false);
        return;
    }
    if (m == Mode::Talk && kitScene() && talkTabs_.contains(pt)) { openKitEditor_(false); return; }
    if (!editSlicesBtn_.isEmpty() && editSlicesBtn_.contains(pt)) {
        if (m == Mode::Talk && editSlices_->open(packName(), processor_.activeSceneWords())) {
            editSlices_->setVisible(true);
            editSlices_->toFront(true);
            editSlices_->grabKeyboardFocus();
        } else if (m == Mode::Talk) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Edit slices",
                "Press Say it first: there's no phrase to edit yet.");
        } else {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Edit slices",
                "The vowel slices come from the built-in voice. Editing them arrives with recording your own voice.");
        }
        return;
    }
    if (m == Mode::Talk && talkTabs_.contains(pt)) {
        askTab_ = pt.x >= talkTabs_.getCentreX();
        updateModeVisibility();
        return;
    }
    if (m == Mode::Synth && synthSounds_.contains(pt)) {
        constexpr int n = audio::GuitarSynth::kSoundCount;
        const int i = (pt.x - synthSounds_.getX()) * n / std::max(1, synthSounds_.getWidth());
        auto s = processor_.synthSettingsFromParams();
        s.sound = static_cast<audio::GuitarSynth::Sound>(juce::jlimit(0, n - 1, i));
        processor_.setSynthSettings(s);
        if (replayOnChange_) processor_.requestReplay();
        repaint();
        return;
    }
}

// ---------------------------------------------------------------------------
// Packs
Pack::Mode SimpleView::packMode() const {
    switch (currentMode()) {
        case Mode::Talk:  return kitScene() ? Pack::Mode::Kit : Pack::Mode::Talk;
        case Mode::Synth: return Pack::Mode::Synth;
        default:          return Pack::Mode::Sing;
    }
}

Pack SimpleView::stateAsPack() const {
    Pack p;
    p.mode = packMode();
    p.mix = processor_.mixWet();
    p.sensitivityDb = processor_.sensitivityDbParam();
    switch (p.mode) {
        case Pack::Mode::Sing: {
            p.voiceIndex = processor_.activeVoiceIndex();
            const auto& s = processor_.sceneEngine().getActiveScene();
            if (p.voiceIndex >= 0 && p.voiceIndex < static_cast<int>(s.voicePacks.size()))
                p.voiceLabel = s.voicePacks[static_cast<std::size_t>(p.voiceIndex)].label;
            p.vowelMask = processor_.sungVowelMask();
            break;
        }
        case Pack::Mode::Talk:  p.text = sayText_.getText().trim().toStdString(); break;
        case Pack::Mode::Synth: p.synth = processor_.synthSettingsFromParams(); break;
        case Pack::Mode::Kit: {
            p.sounds = kit_.sounds; p.unmapped = kit_.unmapped; p.tone = kit_.tone; p.wah = kit_.wah; p.glide = kit_.glide; p.glideMs = kit_.glideMs; p.legato = kit_.legato; p.followLevel = kit_.followLevel; p.letRing = kit_.letRing;
            // Keep what the kit carries beyond its sounds (riff, kitType, play, licence notes),
            // but not the "Try:" frets once the sounds or mapping were edited.
            p.extra = kit_.extra.getDynamicObject() != nullptr ? kit_.extra.clone() : juce::var();
            if (auto* x = p.extra.getDynamicObject(); x != nullptr && !kitHintMatches_(p)) x->removeProperty("try");
            break;
        }
    }
    return p;
}

// The kit's "Try:" frets were written for its shipped sounds; true while the
// playing kit still has those (same sounds and mapping as the loaded pack).
bool SimpleView::kitHintMatches_(const Pack& k) const {
    const auto& slot = current_[static_cast<std::size_t>(Pack::Mode::Kit)];
    return slot.has_value() && slot->soundsFingerprint() == k.soundsFingerprint();
}

Pack& SimpleView::currentPack() {
    auto& slot = current_[static_cast<std::size_t>(packMode())];
    if (!slot) {
        // Nothing loaded yet: describe what's playing as a built-in.
        Pack p = stateAsPack();
        p.builtIn = true;
        if (p.mode == Pack::Mode::Sing) p.name = p.voiceLabel.empty() ? "Voice" : p.voiceLabel;
        else if (p.mode == Pack::Mode::Talk) p.name = "New phrase";
        else if (p.mode == Pack::Mode::Kit) p.name = "New kit";
        else {
            p.name = "Custom";
            for (const auto& pr : audio::GuitarSynth::presets()) {
                Pack q = p; q.synth = pr.settings;
                if (q.sameSettings(p)) { p.name = pr.name; break; }
            }
        }
        p.id = Pack::idFromSeed(std::string("builtin/") + Pack::modeName(p.mode) + "/" + p.name);
        slot = p;
    }
    return *slot;
}

bool SimpleView::isDirty() const {
    const auto& slot = current_[static_cast<std::size_t>(packMode())];
    return slot.has_value() && !slot->sameSettings(stateAsPack());
}

juce::String SimpleView::packName() const {
    if (currentMode() == Mode::Other) return juce::String(processor_.sceneEngine().getActiveScene().name);
    const auto& slot = current_[static_cast<std::size_t>(packMode())];
    if (slot) return juce::String(slot->name);
    return const_cast<SimpleView*>(this)->currentPack().name;
}

void SimpleView::applyPack(const Pack& pack) {
    resetPeakHold_();   // new patch (kit, voice, synth): start the peak readouts fresh
    const Mode want = pack.mode == Pack::Mode::Sing ? Mode::Sing
                    : (pack.mode == Pack::Mode::Talk || pack.mode == Pack::Mode::Kit) ? Mode::Talk : Mode::Synth;
    const bool isKit = pack.mode == Pack::Mode::Kit;
    const bool switching = currentMode() != want || isKit != kitScene();
    if (switching) {
        if (isKit) {
            processor_.sceneEngine().activateScene(PluginProcessor::kSceneKit);
            processor_.setSceneFromUi(PluginProcessor::kSceneKit);
        } else {
            setMode(want);
        }
    }
    current_[static_cast<std::size_t>(pack.mode)] = pack;

    auto apply = [this, pack] {
        processor_.setMixWet(pack.mix);
        processor_.setSensitivityDb(pack.sensitivityDb);
        if (pack.mode == Pack::Mode::Sing) {
            const auto& s = processor_.sceneEngine().getActiveScene();
            int idx = pack.voiceIndex;
            for (std::size_t i = 0; i < s.voicePacks.size(); ++i)
                if (!pack.voiceLabel.empty() && s.voicePacks[i].label == pack.voiceLabel) idx = static_cast<int>(i);
            if (idx != processor_.activeVoiceIndex()) processor_.setActiveVoiceIndex(idx);
            processor_.setSungVowelMask(pack.vowelMask);
        } else if (pack.mode == Pack::Mode::Talk) {
            if (sayText_.getText().trim() != juce::String(pack.text).trim()) {
                sayText_.setText(juce::String(pack.text), false);
                sayTypedText();
            }
        } else if (pack.mode == Pack::Mode::Kit) {
            kit_.sounds = pack.sounds; kit_.unmapped = pack.unmapped; kit_.tone = pack.tone; kit_.wah = pack.wah; kit_.glide = pack.glide; kit_.glideMs = pack.glideMs; kit_.legato = pack.legato; kit_.followLevel = pack.followLevel; kit_.letRing = pack.letRing; kit_.extra = pack.extra;
            installKit_();
        } else {
            processor_.setSynthSettings(pack.synth);
        }
        repaint();
    };
    apply();
    // A mode switch resets the mix to the scene's default a moment later on the
    // audio side; apply again once that has happened.
    if (switching) {
        juce::Component::SafePointer<SimpleView> safe(this);
        juce::Timer::callAfterDelay(400, [safe, apply] { if (safe != nullptr) apply(); });
    }
}

void SimpleView::askName(const juce::String& title, const juce::String& initial,
                         std::function<void(juce::String)> onOk) {
    nameDialog_ = std::make_unique<juce::AlertWindow>(title, "", juce::MessageBoxIconType::NoIcon, this);
    nameDialog_->addTextEditor("name", initial, "Name");
    nameDialog_->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    nameDialog_->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<SimpleView> safe(this);
    nameDialog_->enterModalState(true, juce::ModalCallbackFunction::create([safe, onOk](int result) {
        if (safe == nullptr || safe->nameDialog_ == nullptr) return;
        const auto name = safe->nameDialog_->getTextEditorContents("name").trim();
        if (result == 1 && name.isNotEmpty()) onOk(name);
    }), false);
}

void SimpleView::savePack(bool asCopy) {
    auto& cur = currentPack();
    if (cur.builtIn || asCopy) {
        const juce::String suggestion = juce::String(store_.uniqueName(
            cur.mode == Pack::Mode::Kit && cur.builtIn ? std::string("My Speak Kit")
                                                       : cur.builtIn ? cur.name + " (mine)" : cur.name + " 2"));
        askName(asCopy || !cur.builtIn ? "Save a copy" : "Save as your own", suggestion, [this, from = cur](juce::String name) {
            Pack p = stateAsPack();
            p.carryLicenceFrom(from);   // the copy keeps the terms its sounds came with
            p.name = name.toStdString();
            p.id = Pack::newId();
            p.builtIn = false;
            if (store_.save(p)) { current_[static_cast<std::size_t>(p.mode)] = p; repaint(); }
        });
        return;
    }
    Pack p = stateAsPack();
    p.id = cur.id; p.name = cur.name; p.file = cur.file; p.author = cur.author; p.licence = cur.licence;
    p.version = cur.version + 1;
    if (store_.save(p)) { cur = p; repaint(); }
}

void SimpleView::renamePack() {
    auto& cur = currentPack();
    if (cur.builtIn) return;
    askName("Rename", juce::String(cur.name), [this](juce::String name) {
        auto& c = currentPack();
        if (store_.rename(c, name.toStdString())) repaint();
    });
}

void SimpleView::deletePack() {
    auto& cur = currentPack();
    if (cur.builtIn) return;
    const auto name = juce::String(cur.name);
    juce::Component::SafePointer<SimpleView> safe(this);
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon, "Delete \"" + name + "\"?",
        "It goes to the Trash.", "Delete", "Cancel", this,
        juce::ModalCallbackFunction::create([safe](int result) {
            if (safe == nullptr || result != 1) return;
            auto& c = safe->currentPack();
            if (safe->store_.remove(c)) {
                safe->current_[static_cast<std::size_t>(safe->packMode())].reset();
                safe->repaint();
            }
        }));
}

void SimpleView::importPack() {
    chooser_ = std::make_unique<juce::FileChooser>("Open a Speak Kit", juce::File::getSpecialLocation(juce::File::userHomeDirectory),
                                                   "*.gspeak;*.sfz");
    juce::Component::SafePointer<SimpleView> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe](const juce::FileChooser& fc) {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (f.existsAsFile()) safe->importFile(f, false);
    });
}

void SimpleView::importFile(const juce::File& f, bool announce) {
    if (!f.existsAsFile()) return;
    if (f.hasFileExtension("sfz")) {
        juce::String err;
        auto kit = SfzImport::load(f, processor_.recordingSampleRate(), err);
        if (!kit) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Can't use that SFZ", err);
            return;
        }
        kit->builtIn = true;   // not saved yet: "Save as your own" keeps it
        kit->id = Pack::idFromSeed("sfz/" + f.getFullPathName().toStdString());
        applyPack(*kit);
        juce::String note = juce::String(static_cast<int>(kit->sounds.size())) + " sounds on notes. Licence: "
                          + juce::String(kit->licence)
                          + (kit->licence == "unknown" ? " (fine for your own use; it won't be shared)." : ".");
        if (err.isNotEmpty()) note << "\n" << err;
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Imported " + juce::String(kit->name), note);
        return;
    }
    if (auto p = store_.import(f)) {
        applyPack(*p);
        if (announce)
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Added " + juce::String(p->name),
                juce::String::fromUTF8("It's in My kits now") + (p->mode == Pack::Mode::Kit && !p->licence.empty()
                    ? juce::String(" (licence: ") + juce::String(p->licence) + ")." : juce::String(".")));
    } else {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Can't open " + f.getFileName(),
            "It isn't a Speak Kit, it's damaged or too large, or it's from a newer version of Guitar Speech.");
    }
}

bool SimpleView::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& s : files)
        if (KitInbox::isKitFile(juce::File(s))) return true;
    return false;
}

void SimpleView::filesDropped(const juce::StringArray& files, int, int) {
    for (const auto& s : files)
        if (KitInbox::isKitFile(juce::File(s))) importFile(juce::File(s), true);
}

void SimpleView::shareCurrentPack() {
    const auto& cur = currentPack();
    const auto file = cur.file;
    if (!file.existsAsFile()) return;
    if (!Pack::licenceAllowsSharing(cur.licence)) {
        // D22.5: kits with unknown or non-commercial terms stay with you.
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "This kit stays with you",
            cur.licence == kGuitarSpeechContentLicence
                ? juce::String("Guitar Speech kits stay in the app: use them in your music, but don't pass the kit on. "
                               "See \"About this kit\" in the kit menu for the licence.")
                : "Its sounds have licence \"" + juce::String(cur.licence) + "\", which doesn't allow passing them on.");
        return;
    }
#if JUCE_IOS || JUCE_ANDROID
    shareBox_ = juce::ContentSharer::shareFilesScoped({ juce::URL(file) }, [](bool, const juce::String&) {}, this);
#else
    chooser_ = std::make_unique<juce::FileChooser>("Save a copy to share",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(file.getFileName()), "*.gspeak");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [file](const juce::FileChooser& fc) {
        auto dest = fc.getResult();
        if (dest == juce::File()) return;
        if (!dest.hasFileExtension("gspeak")) dest = dest.withFileExtension("gspeak");
        if (dest != file && file.copyFileTo(dest)) dest.revealToUser();
    });
#endif
}

void SimpleView::tapFavouriteForDemo(int i) {
    if (i >= 0 && i < static_cast<int>(favTiles_.size()) && favTiles_[static_cast<std::size_t>(i)].pick)
        favTiles_[static_cast<std::size_t>(i)].pick();
    repaint();
}

juce::String SimpleView::favouriteNameForDemo(int i) const {
    if (i < 0 || i >= static_cast<int>(favTiles_.size())) return {};
    const auto& e = favTiles_[static_cast<std::size_t>(i)];
    return e.tileName.isNotEmpty() ? e.tileName : e.name;
}

void SimpleView::showSoundsForDemo(const juce::String& search, int chip) {
    if (search.isEmpty() && chip < 0) { if (kitBrowser_->isVisible()) kitBrowser_->close(); return; }
    if (!kitBrowser_->isVisible()) openKitBrowser_();
    kitBrowser_->setSearchAndChip(search, std::max(0, chip));
}

std::vector<SimpleView::SoundEntry> SimpleView::soundEntries_() {
    using Entry = SoundEntry;
    std::vector<Entry> out;
    const std::string curId = currentMode() == Mode::Other ? std::string() : currentPack().id;
    auto kindOf = [](Pack::Mode m) {
        return m == Pack::Mode::Sing ? "Sing" : m == Pack::Mode::Synth ? "Synth" : m == Pack::Mode::Kit ? "Kits" : "Talk"; };
    auto colourOf = [](Pack::Mode m) {
        return m == Pack::Mode::Sing ? P::sing() : m == Pack::Mode::Synth ? P::synth() : m == Pack::Mode::Kit ? P::kit() : P::talk(); };
    auto kitBadge = [](const Pack& p) { return kitBadgeOf(p); };
    // Kits list manifests only; they get their audio when picked.
    auto pick = [this](Pack p) {
        if (p.mode == Pack::Mode::Kit && p.file.existsAsFile()) {
            const bool builtIn = p.builtIn;
            if (auto full = PackStore::read(p.file)) { p = *full; p.builtIn = builtIn; }
        }
        applyPack(p);
    };
    auto withRecent = [this](const juce::String& key, std::function<void()> f) -> std::function<void()> {
        return [this, key, f] { processor_.appPreferences().noteRecentSound(key); f(); };
    };
    auto add = [&](const Pack& p, juce::String detail, bool mine) {
        Entry e;
        e.name = juce::String(p.name); e.kind = kindOf(p.mode); e.detail = std::move(detail);
        if (p.mode == Pack::Mode::Kit) {
            e.badge = kitBadge(p);
            // Kit format v2: family, size and description on the detail line, a ▶︎ for the demo.
            const auto desc = juce::String(p.description());
            const auto dot = juce::String::fromUTF8(" \xc2\xb7 ");
            if (desc.isNotEmpty() && p.file.existsAsFile()) {
                const auto cat = juce::String(p.category());
                e.detail = (mine ? "Yours" + dot : juce::String()) + (cat.isNotEmpty() ? cat + dot : juce::String())
                         + juce::File::descriptionOfSizeInBytes(p.file.getSize()) + dot + desc;
            }
            if (p.hasPreview()) e.previewFile = p.file;
            e.search = juce::String(p.category()) + " " + juce::String(p.kitType());
            if (auto* tags = p.extra.getProperty("tags", {}).getArray())
                for (const auto& t : *tags) e.search << " " << t.toString();
        }
        e.group = soundGroupOf(e.kind, e.badge, {});
        e.colour = e.group != SoundGroup::None ? familyColour(e.group) : colourOf(p.mode);
        e.mine = mine; e.current = !curId.empty() && p.id == curId;
        e.key = juce::String(p.id);
        e.pick = withRecent(e.key, [pick, p] { pick(p); });
        e.canFavourite = e.key.isNotEmpty();
        out.push_back(std::move(e));
    };

    // Yours first.
    for (const auto& p : store_.listAll())
        add(p, p.mode == Pack::Mode::Kit ? juce::String::fromUTF8("Yours \xc2\xb7 sounds on notes") : juce::String("Yours"), true);

    // Built-in Sing voices and the Synth presets come from their scenes,
    // whichever one is active now.
    std::vector<std::string> singVoices;
    float singMix = 0.6f, synthMix = 0.6f;
    processor_.sceneEngine().forEachScene([&](const auto& sc) {
        if (sc.id == PluginProcessor::kSceneSing) {
            for (const auto& v : sc.voicePacks) singVoices.push_back(v.label);
            singMix = sc.mixer.dryWet;
        }
        if (sc.id == PluginProcessor::kSceneSynth) synthMix = sc.mixer.dryWet;
    });
    auto builtIn = [](Pack p) {
        p.builtIn = true;
        p.id = Pack::idFromSeed(std::string("builtin/") + Pack::modeName(p.mode) + "/" + p.name);
        return p;
    };
    for (std::size_t i = 0; i < singVoices.size(); ++i) {
        Pack p; p.mode = Pack::Mode::Sing; p.name = singVoices[i];
        p.voiceIndex = static_cast<int>(i); p.voiceLabel = singVoices[i];
        p.vowelMask = 0x1f; p.mix = singMix; p.sensitivityDb = -32.0f;
        add(builtIn(p), "Sung voice", false);
    }
    // Trigger-level test kits (G26): Mighty Man four times, only the trigger
    // level differs (6 dB apart), to find what level feels like the synth.
    for (std::size_t i = 0; i < singVoices.size(); ++i) {
        if (singVoices[i] != "Mighty Man") continue;
        for (const float db : {-32.0f, -38.0f, -44.0f, -50.0f}) {
            Pack p; p.mode = Pack::Mode::Sing;
            p.name = "Mighty Man " + std::to_string(static_cast<int>(db)) + " dB (test)";
            p.voiceIndex = static_cast<int>(i); p.voiceLabel = singVoices[i];
            p.vowelMask = 0x1f; p.mix = singMix; p.sensitivityDb = db;
            add(builtIn(p), juce::String::fromUTF8("Trigger test \xc2\xb7 same voice, triggers at ")
                                + juce::String(static_cast<int>(db)) + " dB", false);
        }
    }
    for (auto p : builtInKits()) {
        p.builtIn = true;
        add(p, p.author.empty() ? juce::String("Sounds on notes")
                                : juce::String::fromUTF8("Sounds on notes \xc2\xb7 ") + juce::String(p.author), false);
    }
    for (const auto& pr : audio::GuitarSynth::presets()) {
        Pack p; p.mode = Pack::Mode::Synth; p.name = pr.name; p.synth = pr.settings;
        p.mix = synthMix; p.sensitivityDb = -32.0f;
        add(builtIn(p), "Synth preset", false);
    }

    // Actions (shown under All).
    auto action = [&](juce::String name, juce::String detail, std::function<void()> f, juce::String key = {},
                      juce::String tileName = {}) {
        Entry e;
        e.name = std::move(name); e.detail = std::move(detail); e.colour = P::muted(); e.pick = std::move(f);
        if (key.isNotEmpty()) {   // Type it / Ask the AI can be favourites (Talk tiles)
            e.key = key; e.canFavourite = true; e.tileName = tileName; e.tileKind = "Talk"; e.colour = P::talk();
            e.group = SoundGroup::Voices;
            e.pick = withRecent(key, e.pick);
        }
        out.push_back(std::move(e));
    };
    action("Type new words", "Talk: type a phrase, then pluck through it", [this] {
        if (currentMode() != Mode::Talk || kitScene()) setMode(Mode::Talk);
        askTab_ = false; updateModeVisibility(); sayText_.grabKeyboardFocus(); }, kFavTypeWords, "Type it");
    action("Ask the AI", "Talk: the AI's reply becomes the words", [this] {
        if (currentMode() != Mode::Talk || kitScene()) setMode(Mode::Talk);
        askTab_ = true; updateModeVisibility(); askText_.grabKeyboardFocus(); }, "action/ask_ai", "Ask the AI");
    action(juce::String::fromUTF8("New Speak Kit\xe2\x80\xa6"), "Your own sounds on notes", [this] { newKit_(); });
    action(juce::String::fromUTF8("Open from a file\xe2\x80\xa6"), ".gspeak or .sfz", [this] { importPack(); });
#if ! JUCE_IOS
    action("Show kits folder", "In Finder", [this] { store_.folder().createDirectory(); store_.folder().revealToUser(); });
#endif
    const auto favs = favouriteKeys_(out);
    for (auto& e : out) e.favourite = e.key.isNotEmpty() && favs.contains(e.key);
    for (const auto& r : processor_.appPreferences().soundRatings())
        for (auto& e : out) if (e.key == r.key) e.stars = r.stars;
    return out;
}

// Favourites: what the user starred, in the order starred. A fresh install
// (nothing saved yet) gets one of each kind: Type it, Mighty Man, Cartoon
// Foley, Talking Wah (whichever of those exist).
juce::StringArray SimpleView::favouriteKeys_(const std::vector<SoundEntry>& entries) const {
    auto& prefs = processor_.appPreferences();
    if (prefs.hasFavouriteSounds()) return prefs.favouriteSounds();
    juce::StringArray keys {kFavTypeWords};
    const std::pair<const char*, const char*> wanted[] = {{"Sing", "Mighty Man"}, {"Kits", "Cartoon Foley"}, {"Synth", "Talking Wah"}};
    for (const auto& [kind, name] : wanted)
        for (const auto& e : entries)
            if (e.kind == kind && e.name == name && e.key.isNotEmpty()) { keys.add(e.key); break; }
    return keys;
}

bool SimpleView::toggleFavourite_(const juce::String& key) {
    if (sounds_.empty()) sounds_ = soundEntries_();
    auto keys = favouriteKeys_(sounds_);
    const bool now = !keys.contains(key);
    if (now) keys.add(key); else keys.removeString(key);
    processor_.appPreferences().setFavouriteSounds(keys);
    refreshSounds_();
    return now;
}

// Rebuilds the sound list (reads the kit folders) and the favourite tiles.
void SimpleView::refreshSounds_() {
    sounds_ = soundEntries_();
    favTiles_.clear();
    for (const auto& k : favouriteKeys_(sounds_))
        for (const auto& e : sounds_)
            if (e.key == k) { favTiles_.push_back(e); break; }
    repaint(modeSwitch_);
}

void SimpleView::openKitBrowser_() {
    refreshSounds_();
    kitBrowser_->open(sounds_, processor_.appPreferences().recentSounds());
}

juce::String SimpleView::currentSoundKey_() {
    if (currentMode() == Mode::Other) return {};
    if (currentMode() == Mode::Talk && !kitScene()) {
        const auto& slot = current_[static_cast<std::size_t>(Pack::Mode::Talk)];
        if (!slot || slot->builtIn) return askTab_ ? juce::String("action/ask_ai") : juce::String(kFavTypeWords);
    }
    return juce::String(currentPack().id);
}

void SimpleView::paintFavourites_(juce::Graphics& g) {
    const auto cur = currentSoundKey_();
    const int columns = modeSwitch_.getHeight() > 52 ? 2 : 4;
    const int gap = 8;
    const int w = (modeSwitch_.getWidth() - gap * (columns - 1)) / columns;
    for (int i = 0; i < 4; ++i) {
        const auto b = juce::Rectangle<int>(modeSwitch_.getX() + (i % columns) * (w + gap),
                                            modeSwitch_.getY() + (i / columns) * (52 + gap), w, 52);
        favTileRects_[static_cast<std::size_t>(i)] = b;
        const auto bf = b.toFloat().reduced(0.5f);
        if (i >= static_cast<int>(favTiles_.size())) {   // empty slot: add one
            juce::Path outline; outline.addRoundedRectangle(bf, 12.0f);
            juce::Path dashed; const float dash[] = {4.0f, 4.0f};
            juce::PathStrokeType(1.0f).createDashedStroke(dashed, outline, dash, 2);
            g.setColour(P::border2()); g.fillPath(dashed);
            g.setColour(P::dim()); g.setFont(font(13.0f));
            g.drawText("+ Favourite", b, juce::Justification::centred);
            continue;
        }
        const auto& e = favTiles_[static_cast<std::size_t>(i)];
        const bool on = e.key == cur;
        g.setColour(on ? e.colour.withAlpha(0.20f) : P::surface()); g.fillRoundedRectangle(bf, 12.0f);
        g.setColour(on ? e.colour : P::border()); g.drawRoundedRectangle(bf, 12.0f, on ? 1.5f : 1.0f);
        auto t = b.reduced(10, 7);
        {
            auto top = t.removeFromTop(14);
            drawFamilyIcon(g, top.removeFromLeft(12).toFloat(), e.group, e.colour);
            if (e.group != SoundGroup::None) top.removeFromLeft(5);
            g.setColour(e.colour); g.setFont(font(10.0f, true));
            g.drawText((e.badge.isNotEmpty() ? e.badge : e.kind.isNotEmpty() ? e.kind : e.tileKind).toUpperCase(), top, juce::Justification::centredLeft);
        }
        g.setColour(on ? P::text() : P::text2()); g.setFont(font(13.5f, true));
        g.drawFittedText(e.tileName.isNotEmpty() ? e.tileName : e.name, t, juce::Justification::centredLeft, 1, 0.85f);
    }
}

void SimpleView::showPackMenu() {
    juce::PopupMenu menu;
    const Mode m = currentMode();
    if (m == Mode::Other) { setMode(Mode::Sing); return; }
    const auto mode = packMode();
    const auto curId = currentPack().id;

    auto mine = store_.list(mode);
    if (m == Mode::Talk) {   // words kits and sounds-on-notes kits live together under Talk
        const auto other = store_.list(mode == Pack::Mode::Kit ? Pack::Mode::Talk : Pack::Mode::Kit);
        mine.insert(mine.end(), other.begin(), other.end());
    }
    menu.addSectionHeader("My kits");
    if (mine.empty()) menu.addItem("Nothing saved yet: use the ... menu to save", false, false, [] {});
    // Menus list manifests only; kits get their audio when picked.
    auto pick = [this](Pack p) {
        if (p.mode == Pack::Mode::Kit && p.file.existsAsFile()) {
            const bool builtIn = p.builtIn;
            if (auto full = PackStore::read(p.file)) { p = *full; p.builtIn = builtIn; }
        }
        applyPack(p);
    };
    for (const auto& p : mine)
        menu.addItem(juce::String(p.name), true, p.id == curId, [pick, p] { pick(p); });

    menu.addSectionHeader("Kit collection");
    auto builtIn = [&](Pack p) {
        p.builtIn = true;
        p.id = Pack::idFromSeed(std::string("builtin/") + Pack::modeName(p.mode) + "/" + p.name);
        menu.addItem(juce::String(p.name), true, p.id == curId, [this, p] { applyPack(p); });
    };
    if (m == Mode::Sing) {
        const auto& s = processor_.sceneEngine().getActiveScene();
        for (std::size_t i = 0; i < s.voicePacks.size(); ++i) {
            Pack p; p.mode = Pack::Mode::Sing; p.name = s.voicePacks[i].label;
            p.voiceIndex = static_cast<int>(i); p.voiceLabel = s.voicePacks[i].label;
            p.vowelMask = 0x1f; p.mix = s.mixer.dryWet; p.sensitivityDb = -32.0f;
            builtIn(p);
        }
    } else if (m == Mode::Synth) {
        for (const auto& pr : audio::GuitarSynth::presets()) {
            Pack p; p.mode = Pack::Mode::Synth; p.name = pr.name; p.synth = pr.settings;
            p.mix = processor_.sceneEngine().getActiveScene().mixer.dryWet; p.sensitivityDb = -32.0f;
            builtIn(p);
        }
    } else {
        for (auto p : builtInKits()) {
            p.builtIn = true;
            menu.addItem(juce::String(p.name) + juce::String::fromUTF8(" \xc2\xb7 sounds on notes"), true, p.id == curId,
                         [pick, p] { pick(p); });
        }
        menu.addSeparator();
        menu.addItem("Type new words", [this] {
            if (kitScene()) setMode(Mode::Talk);
            askTab_ = false; updateModeVisibility(); sayText_.grabKeyboardFocus(); });
        menu.addItem("Ask the AI", [this] {
            if (kitScene()) setMode(Mode::Talk);
            askTab_ = true; updateModeVisibility(); askText_.grabKeyboardFocus(); });
        menu.addSeparator();
        menu.addItem(juce::String::fromUTF8("New Speak Kit: your sounds on notes\xe2\x80\xa6"), [this] { newKit_(); });
    }
    menu.addSeparator();
    menu.addItem(juce::String::fromUTF8("Open from a file\xe2\x80\xa6"), [this] { importPack(); });
#if ! JUCE_IOS
    menu.addItem("Show kits folder", [this] { store_.folder().createDirectory(); store_.folder().revealToUser(); });
#endif
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(packName_)));
}

void SimpleView::showRate_() {
    const auto key = currentSoundKey_();
    if (key.isEmpty()) return;
    if (sounds_.empty()) refreshSounds_();
    juce::String name, kind;
    for (const auto& e : sounds_) if (e.key == key) { name = e.name; kind = e.kind; break; }
    if (name.isEmpty()) name = juce::String(currentPack().name);
    const auto r = processor_.appPreferences().soundRating(key);
    // Made fresh for each sound, so the save goes to exactly this one.
    rate_ = std::make_unique<RateOverlay>([this, key, name, kind](int stars, const juce::String& note) {
        processor_.appPreferences().setSoundRating({key, name, kind, note, {}, stars});
        refreshSounds_();
    });
    addChildComponent(*rate_);
#if JUCE_IOS
    rate_->setViewportIgnoreDragFlag(true);
#endif
    resized();
    rate_->open(name, r.stars, r.note);
}

void SimpleView::showMoreMenu() {
    if (currentMode() == Mode::Other) return;
    auto& cur = currentPack();
    const bool dirty = isDirty();
    juce::PopupMenu menu;
    menu.addSectionHeader(juce::String(cur.name) + (dirty ? juce::String::fromUTF8(" \xc2\xb7 unsaved changes") : juce::String()));
    if (cur.builtIn)
        menu.addItem(juce::String::fromUTF8("Save as your own\xe2\x80\xa6"), [this] { savePack(false); });
    else
        menu.addItem("Save", dirty, false, [this] { savePack(false); });
    menu.addItem(juce::String::fromUTF8("Save a copy\xe2\x80\xa6"), [this] { savePack(true); });
    menu.addItem(juce::String::fromUTF8("Rename\xe2\x80\xa6"), !cur.builtIn, false, [this] { renamePack(); });
    menu.addItem("Undo changes", dirty, false, [this] { applyPack(currentPack()); });
    {
        const auto key = currentSoundKey_();
        if (sounds_.empty()) refreshSounds_();
        const bool listed = std::any_of(sounds_.begin(), sounds_.end(), [&](const SoundEntry& e) { return e.key == key && e.canFavourite; });
        if (listed) {
            const int stars = processor_.appPreferences().soundRating(key).stars;
            menu.addItem(stars > 0 ? juce::String::fromUTF8("Your rating: ") + juce::String::repeatedString(juce::String::fromUTF8("\xe2\x98\x85"), stars)
                                         + juce::String::fromUTF8("\xe2\x80\xa6")
                                   : juce::String::fromUTF8("Rate this sound\xe2\x80\xa6"),
                         [this] { showRate_(); });
            menu.addItem(favouriteKeys_(sounds_).contains(key) ? "Remove from favourites" : "Add to favourites",
                         [this, key] { toggleFavourite_(key); });
        }
    }
#if JUCE_IOS || JUCE_ANDROID
    const juce::String shareLabel = juce::String::fromUTF8("Share\xe2\x80\xa6");
#else
    const juce::String shareLabel = juce::String::fromUTF8("Share (save a copy)\xe2\x80\xa6");
#endif
    menu.addItem(dirty ? shareLabel + " (save first)" : shareLabel, !dirty && cur.file.existsAsFile(), false,
                 [this] { shareCurrentPack(); });
#if ! JUCE_IOS
    menu.addItem(juce::String::fromUTF8("Show in Finder"), !cur.builtIn, false, [this] { currentPack().file.revealToUser(); });
#endif
    // Sing voices are VocalSet recordings (CC BY 4.0: commercial use is fine
    // with credit), whatever an older saved pack says.
    const bool vocalSet = cur.mode == Pack::Mode::Sing;
    if (vocalSet || !cur.author.empty() || !cur.licence.empty() || !cur.sourceUrl.empty())
        menu.addItem(juce::String::fromUTF8(vocalSet ? "About this voice\xe2\x80\xa6" : "About this kit\xe2\x80\xa6"), [this, vocalSet] {
            const auto& c = currentPack();
            const std::string author  = vocalSet ? "VocalSet singers (Wilkins, Seetharaman, Wahl & Pardo, 2018)" : c.author;
            const std::string licence = vocalSet ? "CC BY 4.0" : c.licence;
            const std::string source  = vocalSet ? "https://doi.org/10.5281/zenodo.1442513" : c.sourceUrl;
            juce::String t;
            if (!author.empty()) t << "Sounds by " << juce::String(author) << "\n";
            if (!licence.empty()) t << "Licence: " << juce::String(licence)
                << (licence == "CC0" ? " (free for any use)"
                    : licence.rfind("CC BY", 0) == 0 && licence.find("NC") == std::string::npos ? " (free for any use, including commercial, with credit)"
                    : licence == "unknown" ? " (your own use only; won't be shared)"
                    : licence == kGuitarSpeechContentLicence ? " (use it in your music; don't redistribute the kit)" : "") << "\n";
            if (const auto src = c.extra.getProperty("sourceLicence", {}).toString(); !vocalSet && src.isNotEmpty())
                t << "Source recordings: " << src << "\n";
            if (!source.empty()) t << juce::String(source);
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, juce::String(c.name), t);
        });
    menu.addItem(juce::String::fromUTF8("Read content licence\xe2\x80\xa6"), [] { showContentLicenceText(); });
    menu.addSeparator();
    menu.addItem(juce::String::fromUTF8("Delete\xe2\x80\xa6"), !cur.builtIn, false, [this] { deletePack(); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(moreBtn_)));
}

void SimpleView::sayTypedText() {
    const auto text = sayText_.getText().trim().replaceCharacters("\n", " ").toStdString();
    if (text.empty() || !pendingSay_.empty()) return;
    dismissComposerKeyboard();
    pendingSay_ = text;
    pendingSayExpiry_ = juce::Time::currentTimeMillis() + 15000;
    pendingSayStarted_ = juce::Time::currentTimeMillis();
    sayButton_.setEnabled(false);
    sayButton_.setButtonText(juce::String::fromUTF8("Making it\xe2\x80\xa6"));
    processor_.enqueueSayText(text);
}

bool SimpleView::kitScene() const {
    return processor_.activeSceneId() == PluginProcessor::kSceneKit;
}

void SimpleView::installKit_() {
    processor_.graph().keyedPlayer().setMap(kitui::toKeyedMap(kit_));
}

void SimpleView::openKitEditor_(bool adding) {
    Pack k = currentPack();
    k.sounds = kit_.sounds; k.unmapped = kit_.unmapped; k.tone = kit_.tone; k.wah = kit_.wah; k.glide = kit_.glide; k.glideMs = kit_.glideMs; k.legato = kit_.legato; k.followLevel = kit_.followLevel; k.letRing = kit_.letRing;
    kitEditor_->open(k, adding);
    kitEditor_->setVisible(true);
    kitEditor_->toFront(true);
    kitEditor_->grabKeyboardFocus();
}

void SimpleView::newKit_() {
    Pack p;
    p.mode = Pack::Mode::Kit;
    p.name = "New kit";
    p.builtIn = true;                       // not saved yet: the menu offers "Save as your own"
    p.id = Pack::idFromSeed("builtin/kit/new");
    p.mix = 1.0f;
    p.sensitivityDb = processor_.sensitivityDbParam();
    p.unmapped = 0;
    applyPack(p);
    juce::Component::SafePointer<SimpleView> safe(this);
    juce::Timer::callAfterDelay(450, [safe] { if (safe != nullptr) safe->openKitEditor_(true); });
}

juce::String SimpleView::kitOutputText_() const {
    const auto& kp = processor_.graph().keyedPlayer();
    const int note = processor_.detectedNoteMidi() >= 0 ? processor_.detectedNoteMidi() : lastNoteMidi_;
    if (note >= 0) {
        for (int i = static_cast<int>(kit_.sounds.size()) - 1; i >= 0; --i) {
            const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
            if (note >= k.lo && note <= k.hi) return juce::String(k.name);
        }
        if (kit_.unmapped == 0) return "Guitar";
        if (kit_.unmapped == 3) return juce::String::fromUTF8("\xe2\x80\x93");
    }
    const auto map = kp.map();
    const int i = kp.lastSoundIndex();
    if (map && i >= 0 && i < static_cast<int>(map->sounds.size())) return juce::String(map->sounds[static_cast<std::size_t>(i)].name);
    return juce::String::fromUTF8("\xe2\x80\x93");
}

void SimpleView::askForDemo(const juce::String& question) {
    if (currentMode() != Mode::Talk || kitScene()) setMode(Mode::Talk);
    askTab_ = true;
    updateModeVisibility();
    resized();
    askText_.setText(question, false);
    askAi();
}

void SimpleView::showSettingsForDemo(bool show) {
    settings_->setVisible(show);
    if (show) settings_->toFront(false);
}

void SimpleView::askAi() {
    const auto q = askText_.getText().trim();
    if (q.isEmpty()) return;
    dismissComposerKeyboard();
    lastQuestion_ = q;
    processor_.conversationEngine().askText(q.toStdString());
}

} // namespace guitar_dsp::app
