#include "SafetyBanner.h"

#include <map>
#include <memory>

namespace guitar_dsp::app {

using audio::Banner;

namespace {

// Pick poses from the approved mockups (design artifact QgePwmMmHQg2rj7pgHY2rr):
// wince (A1), startled with a dangling plug (A3), laggy echo (A4). Static
// drawings, so nothing moves with Reduce Motion on.
const char* kWince = R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="-30 0 180 115"><path d="M-18 26 L-8 32 L-18 38 L-8 44" fill="none" stroke="#FF9A3C" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"></path><path d="M138 26 L128 32 L138 38 L128 44" fill="none" stroke="#FF9A3C" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"></path><path d="M60 13 C79 13 95 19 99 31 C102 40 100 50 94 60 C86 74 76 89 67 100 C63 105 57 105 53 100 C44 89 34 74 26 60 C20 50 18 40 21 31 C25 19 41 13 60 13Z" fill="#2FD3B5"></path><path d="M37 36 L49 42 L37 48" fill="none" stroke="#0E0F12" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"></path><path d="M83 36 L71 42 L83 48" fill="none" stroke="#0E0F12" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"></path><path d="M43 62 Q60 58 77 62 L75 75 Q60 79 45 75 Z" fill="#0E0F12"></path><path d="M46 68.5 L74 68.5" stroke="#F2F3F5" stroke-width="3" stroke-linecap="round"></path><ellipse cx="17" cy="40" rx="10" ry="13" fill="#25B89E" stroke="#0E0F12" stroke-width="3"></ellipse><ellipse cx="103" cy="40" rx="10" ry="13" fill="#25B89E" stroke="#0E0F12" stroke-width="3"></ellipse><path d="M92 16 Q97 25 92 28 Q87 25 92 16Z" fill="#3EAFFF"></path></svg>)SVG";
const char* kUnplugged = R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="-12 0 150 135"><path d="M60 13 C79 13 95 19 99 31 C102 40 100 50 94 60 C86 74 76 89 67 100 C63 105 57 105 53 100 C44 89 34 74 26 60 C20 50 18 40 21 31 C25 19 41 13 60 13Z" fill="#2FD3B5"></path><path d="M36 26 L52 22 M68 22 L84 26" stroke="#0E0F12" stroke-width="4" stroke-linecap="round"></path><circle cx="46" cy="42" r="10.5" fill="#F2F3F5"></circle><circle cx="74" cy="42" r="10.5" fill="#F2F3F5"></circle><circle cx="46" cy="42" r="3.5" fill="#0E0F12"></circle><circle cx="74" cy="42" r="3.5" fill="#0E0F12"></circle><ellipse cx="60" cy="70" rx="7" ry="9" fill="#0E0F12"></ellipse><path d="M60 104 Q58 120 40 118 Q22 116 16 126" fill="none" stroke="#6F7682" stroke-width="4" stroke-linecap="round"></path><g transform="rotate(-30 12 128)"><rect x="2" y="122" width="16" height="12" rx="3" fill="#9AA0AA"></rect><rect x="17" y="124.5" width="8" height="2.5" rx="1" fill="#9AA0AA"></rect><rect x="17" y="129" width="8" height="2.5" rx="1" fill="#9AA0AA"></rect></g><path d="M118 10 L118 26" stroke="#FF9A3C" stroke-width="6" stroke-linecap="round"></path><circle cx="118" cy="36" r="3.5" fill="#FF9A3C"></circle></svg>)SVG";
const char* kEcho = R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="10 5 140 110"><g opacity="0.28" transform="translate(22 0)"><path d="M60 13 C79 13 95 19 99 31 C102 40 100 50 94 60 C86 74 76 89 67 100 C63 105 57 105 53 100 C44 89 34 74 26 60 C20 50 18 40 21 31 C25 19 41 13 60 13Z" fill="#3EAFFF"></path></g><path d="M60 13 C79 13 95 19 99 31 C102 40 100 50 94 60 C86 74 76 89 67 100 C63 105 57 105 53 100 C44 89 34 74 26 60 C20 50 18 40 21 31 C25 19 41 13 60 13Z" fill="#2FD3B5"></path><circle cx="46" cy="42" r="8.5" fill="#F2F3F5"></circle><circle cx="74" cy="42" r="8.5" fill="#F2F3F5"></circle><circle cx="50" cy="43" r="4" fill="#0E0F12"></circle><circle cx="78" cy="43" r="4" fill="#0E0F12"></circle><path d="M37 30 L54 33 M66 33 L83 30" stroke="#0E0F12" stroke-width="3.5" stroke-linecap="round"></path><path d="M48 69 Q60 73 72 69" fill="none" stroke="#0E0F12" stroke-width="4.5" stroke-linecap="round"></path><circle cx="124" cy="22" r="4" fill="#9AA0AA"></circle><circle cx="134" cy="22" r="4" fill="#9AA0AA" opacity="0.7"></circle><circle cx="144" cy="22" r="4" fill="#9AA0AA" opacity="0.4"></circle></svg>)SVG";

juce::Drawable* pose(Banner b) {
    static std::map<Banner, std::unique_ptr<juce::Drawable>> cache;
    auto& d = cache[b];
    if (d == nullptr) {
        const char* src = b == Banner::Unplugged ? kUnplugged : b == Banner::Bluetooth ? kEcho : kWince;
        if (auto xml = juce::parseXML(juce::String::fromUTF8(src))) d = juce::Drawable::createFromSVG(*xml);
    }
    return d.get();
}

juce::Colour orange()     { return juce::Colour(0xffff9a3c); }
juce::Colour orangeText() { return juce::Colour(0xffffb877); }
juce::Colour blueKicker() { return juce::Colour(0xff7cc6ff); }
juce::Colour textCol()    { return juce::Colour(0xfff2f3f5); }
juce::Colour ink()        { return juce::Colour(0xff0e0f12); }

juce::Font uiFont(float size, bool bold) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

float textHeight(const juce::String& s, const juce::Font& f, float width, float lineSpacing = 0.0f) {
    juce::AttributedString a;
    a.append(s, f, juce::Colours::white);
    a.setLineSpacing(lineSpacing);
    juce::TextLayout t;
    t.createLayout(a, width);
    return std::ceil(t.getHeight());
}

void drawText(juce::Graphics& g, const juce::String& s, const juce::Font& f, juce::Colour c,
              juce::Rectangle<float> r, float lineSpacing = 0.0f) {
    juce::AttributedString a;
    a.append(s, f, c);
    a.setLineSpacing(lineSpacing);
    juce::TextLayout t;
    t.createLayout(a, r.getWidth());
    t.draw(g, r);
}

class BannerButtonLook : public juce::LookAndFeel_V4 {
public:
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        const bool filled = b.getProperties()["filled"];
        const bool plain = b.getProperties()["plain"];
        auto fill = filled ? orange() : juce::Colours::transparentBlack;
        if (over || down) fill = filled ? fill.brighter(down ? 0.2f : 0.1f) : juce::Colours::white.withAlpha(down ? 0.12f : 0.06f);
        g.setColour(fill); g.fillRoundedRectangle(r, 10.0f);
        if (!filled && !plain) { g.setColour(orange().withAlpha(0.45f)); g.drawRoundedRectangle(r, 10.0f, 1.0f); }
    }
    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override {
        if (b.getProperties()["plain"]) {   // the dismiss cross
            const auto c = b.getLocalBounds().toFloat().getCentre();
            g.setColour(juce::Colour(0xffb9c7d6));
            g.drawLine(c.x - 6, c.y - 6, c.x + 6, c.y + 6, 2.0f);
            g.drawLine(c.x + 6, c.y - 6, c.x - 6, c.y + 6, 2.0f);
            return;
        }
        const bool filled = b.getProperties()["filled"];
        g.setFont(uiFont(filled ? 14.0f : 13.0f, true));
        g.setColour(filled ? ink() : orangeText());
        g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(8, 0), juce::Justification::centred, 1);
    }
};

BannerButtonLook& look() { static BannerButtonLook l; return l; }

constexpr int kSlimHeight = 56;

}  // namespace

SafetyBanner::Copy SafetyBanner::copyFor(Banner banner, bool mac) {
    switch (banner) {
        case Banner::Feedback:
            return {"Sound is off", "Plug in headphones or the room will start screaming.",
                    mac ? "Your Mac's mic hears its own speakers. Headphones or an interface fixes it, and sound comes straight back."
                        : "The phone's mic hears its own speaker. Headphones or an interface fixes it, and sound comes straight back.",
                    "Play through speaker anyway"};
        case Banner::SpeakerAnyway:
            return {{}, mac ? "Playing through the speakers. Keep it low." : "Playing through the speaker. Keep it low.", {}, "Mute"};
        case Banner::Unplugged:
            return {"Muted", "Headphones out. I muted you so nothing howls.", "Plug back in and you're live again.",
                    "Play through speaker anyway"};
        case Banner::Bluetooth:
            return {"Heads up", "Bluetooth is too laggy for live playing.",
                    "Wired works best. You'll hear every note about a quarter second late.", {}};
        case Banner::None: break;
    }
    return {};
}

SafetyBanner::SafetyBanner() {
    setVisible(false);
    setAccessible(true);
    for (auto* b : {&action_, &close_}) {
        b->setLookAndFeel(&look());
        b->setMouseClickGrabsKeyboardFocus(false);
        addChildComponent(*b);
    }
    close_.getProperties().set("plain", true);
    close_.setButtonText("Dismiss");
    close_.setTitle("Dismiss");
    action_.onClick = [this] {
        if (slim_()) { if (onMute) onMute(); }
        else if (onOverride) onOverride();
    };
    close_.onClick = [this] { if (onDismiss) onDismiss(); };
}

void SafetyBanner::show(Banner banner, bool mac) {
    if (banner == banner_ && mac == mac_) return;
    banner_ = banner;
    mac_ = mac;
    copy_ = copyFor(banner, mac);
    action_.setButtonText(copy_.action);
    action_.setTitle(copy_.action);
    action_.getProperties().set("filled", slim_());
    action_.setVisible(copy_.action.isNotEmpty());
    close_.setVisible(banner == Banner::Bluetooth);
    setTitle(copy_.kicker.isNotEmpty() ? copy_.kicker + ": " + copy_.title : copy_.title);
    setDescription(copy_.body);
    setVisible(banner != Banner::None);
    resized();
    repaint();
}

SafetyBanner::Layout SafetyBanner::layout_(int width) const {
    Layout l;
    if (banner_ == Banner::None || width <= 0) return l;
    if (slim_()) {
        l.height = kSlimHeight;
        auto r = juce::Rectangle<int>(0, 0, width, kSlimHeight).withTrimmedLeft(14).withTrimmedRight(8);
        l.art = r.removeFromLeft(22).withSizeKeepingCentre(22, 22).toFloat();
        r.removeFromLeft(10);
        const int bw = 14 * 2 + juce::GlyphArrangement::getStringWidthInt(uiFont(14.0f, true), copy_.action);
        l.action = r.removeFromRight(bw).withSizeKeepingCentre(bw, 40);
        r.removeFromRight(10);
        l.title = r.toFloat();
        return l;
    }
    const bool bt = banner_ == Banner::Bluetooth;
    const float artW = banner_ == Banner::Feedback ? 80.0f : banner_ == Banner::Unplugged ? 64.0f : 70.0f;
    const float artH = banner_ == Banner::Feedback ? 51.0f : banner_ == Banner::Unplugged ? 58.0f : 55.0f;
    const float left = 10.0f, top = 14.0f, right = bt ? 8.0f : 14.0f;
    l.art = {left, top + 2.0f, artW, artH};
    float x = left + artW + 10.0f;
    float textW = static_cast<float>(width) - x - right - (bt ? 44.0f : 0.0f);
    textW = std::max(textW, 60.0f);
    float y = top;
    const float kh = textHeight(copy_.kicker, uiFont(12.0f, true), textW);
    l.kicker = {x, y, textW, kh};          y += kh + 6.0f;
    const float th = textHeight(copy_.title, uiFont(18.0f, true), textW);
    l.title = {x, y, textW, th};           y += th + 6.0f;
    const float bh = textHeight(copy_.body, uiFont(13.0f, false), textW, 2.0f);
    l.body = {x, y, textW, bh};            y += bh;
    if (copy_.action.isNotEmpty()) {
        y += 10.0f;
        const int bw = 12 * 2 + juce::GlyphArrangement::getStringWidthInt(uiFont(13.0f, true), copy_.action);
        l.action = {static_cast<int>(x), static_cast<int>(y), std::min(bw, static_cast<int>(textW)), 36};
        y += 36.0f;
    }
    if (bt) l.close = {width - 8 - 44, static_cast<int>(top) - 6, 44, 44};
    l.height = static_cast<int>(std::ceil(std::max(y, l.art.getBottom()) + 14.0f));
    return l;
}

int SafetyBanner::preferredHeight(int width) const { return layout_(width).height; }

void SafetyBanner::resized() {
    const auto l = layout_(getWidth());
    action_.setBounds(l.action);
    close_.setBounds(l.close);
}

void SafetyBanner::paint(juce::Graphics& g) {
    if (banner_ == Banner::None) return;
    const auto l = layout_(getWidth());
    const bool bt = banner_ == Banner::Bluetooth;
    const auto card = getLocalBounds().toFloat().reduced(0.5f);
    const float radius = slim_() ? 16.0f : 18.0f;
    g.setColour(bt ? juce::Colour(0xff131c26) : slim_() ? juce::Colour(0xff211a13) : juce::Colour(0xff241b13));
    g.fillRoundedRectangle(card, radius);
    g.setColour(bt ? juce::Colour(0xff3eafff).withAlpha(0.45f) : orange().withAlpha(slim_() ? 0.35f : 0.5f));
    g.drawRoundedRectangle(card, radius, 1.0f);

    if (slim_()) {   // speaker with one wave, orange
        const auto r = l.art;
        juce::Path p;
        const float s = r.getWidth() / 24.0f;
        p.startNewSubPath(3, 9); p.lineTo(7, 9); p.lineTo(12, 5); p.lineTo(12, 19); p.lineTo(7, 15); p.lineTo(3, 15); p.closeSubPath();
        p.startNewSubPath(16, 8.5f); p.cubicTo(18.2f, 10.4f, 18.2f, 13.6f, 16, 15.5f);
        g.setColour(orange());
        g.strokePath(p, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                     juce::AffineTransform::scale(s).translated(r.getX(), r.getY()));
        drawText(g, copy_.title, uiFont(14.0f, false), textCol(),
                 l.title.withSizeKeepingCentre(l.title.getWidth(), textHeight(copy_.title, uiFont(14.0f, false), l.title.getWidth())));
        return;
    }
    if (auto* d = pose(banner_)) d->drawWithin(g, l.art, juce::RectanglePlacement::centred, 1.0f);
    drawText(g, copy_.kicker.toUpperCase(), uiFont(12.0f, true), bt ? blueKicker() : orange(), l.kicker);
    drawText(g, copy_.title, uiFont(18.0f, true), textCol(), l.title);
    drawText(g, copy_.body, uiFont(13.0f, false), bt ? juce::Colour(0xffb9c7d6) : juce::Colour(0xffd2c3b3), l.body, 2.0f);
}

}  // namespace guitar_dsp::app
