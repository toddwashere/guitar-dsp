#include "RecorderView.h"
#include "TapGuard.h"

#include "KitUi.h"

#include <algorithm>
#include <cmath>

namespace guitar_dsp::app {

using namespace kitui;

namespace {
constexpr double kHoldSeconds = 0.5, kCountSeconds = 3.0, kMatchTake = 2.0, kFreeMax = 10.0;
}

RecorderView::RecorderView(PluginProcessor& p, std::function<void(Pack::KitSound)> onKeep, std::function<void()> onCancel)
    : processor_(p), onKeep_(std::move(onKeep)), onCancel_(std::move(onCancel)) {
    setWantsKeyboardFocus(true);
    name_.setFont(font(16.0f));
    name_.setTextToShowWhenEmpty("Name, e.g. Hey!", col::dim());
    name_.setColour(juce::TextEditor::backgroundColourId, col::surface());
    name_.setColour(juce::TextEditor::outlineColourId, col::border2());
    name_.setColour(juce::TextEditor::focusedOutlineColourId, col::blue());
    name_.setColour(juce::TextEditor::textColourId, col::text());
    name_.setIndents(12, 12);
    addAndMakeVisible(name_);
}

RecorderView::~RecorderView() { restoreMute_(); }

void RecorderView::open(int suggestedNote, const juce::String& suggestedName, bool matchPitch) {
    matchPitch_ = matchPitch;
    target_ = juce::jlimit(36, 84, suggestedNote > 0 ? suggestedNote : 57);
    name_.setText(suggestedName, false);
    take_.clear();
    setStage_(Stage::Setup);
}

void RecorderView::restoreMute_() {
    if (muting_) { processor_.setOutputMuted(hadMute_); muting_ = false; }
}

float RecorderView::centsOff_(float hz) const {
    if (hz <= 0.0f) return 1e6f;
    const float tHz = 440.0f * std::pow(2.0f, (static_cast<float>(target_) - 69.0f) / 12.0f);
    return 1200.0f * std::log2(hz / tHz);
}

void RecorderView::setStage_(Stage s) {
    stage_ = s;
    stageTime_ = 0.0;
    steadyFor_ = 0.0;
    lastTick_ = juce::Time::currentTimeMillis();
    name_.setVisible(s == Stage::Setup || s == Stage::Review);
    if (s == Stage::Tune || s == Stage::Countdown || s == Stage::Recording) {
        if (!muting_) { hadMute_ = processor_.isOutputMuted(); muting_ = true; }
        processor_.setOutputMuted(true);
        startTimerHz(30);
    } else {
        restoreMute_();
        if (s == Stage::Setup) stopTimer(); else startTimerHz(30);
    }
    resized();
    repaint();
}

void RecorderView::startTuneOrCountdown_() {
    take_.clear();
    sampleRate_ = processor_.recordingSampleRate();
    setStage_(matchPitch_ ? Stage::Tune : Stage::Countdown);
}

void RecorderView::beginRecording_() {
    takeHz_.clear();
    processor_.startInputRecording(matchPitch_ ? kMatchTake : kFreeMax);
    setStage_(Stage::Recording);
}

void RecorderView::finishRecording_() {
    const auto raw = processor_.takeInputRecording();
    sampleRate_ = processor_.recordingSampleRate();
    take_ = trimTake(raw, sampleRate_);
    // Pitch report: median of the readings, and whether they stayed close.
    std::vector<float> hz;
    for (float h : takeHz_) if (h > 0.0f) hz.push_back(h);
    takeCents_ = 0.0f; takeSteady_ = false;
    if (!hz.empty()) {
        std::sort(hz.begin(), hz.end());
        const float med = hz[hz.size() / 2];
        takeCents_ = matchPitch_ ? centsOff_(med) : 0.0f;
        int close = 0;
        for (float h : hz) if (std::abs(1200.0f * std::log2(h / med)) < 35.0f) ++close;
        takeSteady_ = close * 10 >= static_cast<int>(hz.size()) * 8;
        if (!matchPitch_) target_ = juce::jlimit(28, 96, static_cast<int>(std::lround(69.0 + 12.0 * std::log2(med / 440.0))));
    }
    followPitch_ = matchPitch_;
    setStage_(Stage::Review);
}

void RecorderView::close_(bool keep) {
    stopTimer();
    if (processor_.isInputRecording()) processor_.takeInputRecording();
    restoreMute_();
    if (keep && !take_.empty()) {
        Pack::KitSound k;
        k.name = name_.getText().trim().toStdString();
        if (k.name.empty()) k.name = matchPitch_ ? noteName(target_).toStdString() : "Sound";
        k.lo = k.hi = k.root = target_;
        k.followPitch = followPitch_;
        k.sampleRate = sampleRate_;
        k.samples = std::make_shared<std::vector<float>>(take_);
        k.source = matchPitch_ ? "recorded (matched " + noteName(target_).toStdString() + ")" : "recorded";
        setVisible(false);
        if (onKeep_) onKeep_(std::move(k));
    } else {
        setVisible(false);
        if (onCancel_) onCancel_();
    }
}

void RecorderView::timerCallback() {
    const auto now = juce::Time::currentTimeMillis();
    const double dt = juce::jlimit(0.0, 0.2, static_cast<double>(now - lastTick_) / 1000.0);
    lastTick_ = now;
    stageTime_ += dt;
    const float hz = processor_.detectedPitchHz();
    liveHz_ = hz > 0.0f ? (liveHz_ > 0.0f ? 0.6f * liveHz_ + 0.4f * hz : hz) : 0.0f;

    switch (stage_) {
        case Stage::Tune:
            if (hz > 0.0f && std::abs(centsOff_(hz)) < 25.0f) steadyFor_ += dt;
            else steadyFor_ = std::max(0.0, steadyFor_ - 2.0 * dt);
            if (steadyFor_ >= kHoldSeconds) setStage_(Stage::Countdown);
            break;
        case Stage::Countdown:
            if (stageTime_ >= kCountSeconds) beginRecording_();
            break;
        case Stage::Recording:
            takeHz_.push_back(hz);
            if (!processor_.isInputRecording()) finishRecording_();
            break;
        default: break;
    }
    repaint();
}

void RecorderView::resized() {
    auto r = getLocalBounds();
    const int cw = std::min(r.getWidth() - 32, 520);
    r = r.withSizeKeepingCentre(cw, r.getHeight() - 24);
    top_ = r.removeFromTop(44);
    cancel_ = top_.withWidth(80);
    r.removeFromTop(12);

    auto bottom = r.removeFromBottom(48);
    primary_ = secondary_ = importLink_ = {};
    switch (stage_) {
        case Stage::Setup:
            primary_ = bottom;
            r.removeFromBottom(8);
            importLink_ = r.removeFromBottom(36);
            break;
        case Stage::Tune:
        case Stage::Countdown:
            secondary_ = bottom;
            break;
        case Stage::Recording:
            if (!matchPitch_) primary_ = bottom;
            break;
        case Stage::Review: {
            secondary_ = bottom.removeFromLeft((bottom.getWidth() - 8) / 2);
            bottom.removeFromLeft(8);
            primary_ = bottom;
            break;
        }
    }
    r.removeFromBottom(12);

    matchRow_ = noteRow_ = nameRow_ = big_ = wave_ = followRow_ = play_ = {};
    if (stage_ == Stage::Setup) {
        nameRow_ = r.removeFromTop(48);
        r.removeFromTop(12);
        matchRow_ = r.removeFromTop(64);
        r.removeFromTop(12);
        if (matchPitch_) {
            noteRow_ = r.removeFromTop(96);
            notePlus_ = noteRow_.reduced(16, 0).removeFromRight(56).withSizeKeepingCentre(56, 56);
            noteMinus_ = noteRow_.reduced(16, 0).removeFromLeft(56).withSizeKeepingCentre(56, 56);
            r.removeFromTop(12);
        }
        big_ = r;
        name_.setBounds(nameRow_);
    } else if (stage_ == Stage::Review) {
        nameRow_ = r.removeFromTop(48);
        name_.setBounds(nameRow_);
        r.removeFromTop(12);
        big_ = r.removeFromTop(64);
        r.removeFromTop(8);
        wave_ = r.removeFromTop(120);
        r.removeFromTop(12);
        play_ = r.removeFromTop(48);
        r.removeFromTop(12);
        followRow_ = r.removeFromTop(56);
    } else {
        big_ = r;
    }
}

void RecorderView::paint(juce::Graphics& g) {
    g.fillAll(col::bg());
    // Top bar.
    g.setFont(font(16.0f)); g.setColour(col::text2());
    g.drawText(stage_ == Stage::Setup || stage_ == Stage::Review ? "Cancel" : "Stop", cancel_, juce::Justification::centredLeft);
    g.setFont(font(17.0f, true)); g.setColour(col::text());
    g.drawText("Add a sound", top_, juce::Justification::centred);

    auto toggle = [&](juce::Rectangle<int> row, const juce::String& title, const juce::String& sub, bool on) {
        panel(g, row, 14.0f, col::surface(), col::border());
        auto r = row.reduced(16, 8);
        auto knob = r.removeFromRight(52).withSizeKeepingCentre(52, 30).toFloat();
        g.setColour(on ? col::blue() : col::border2()); g.fillRoundedRectangle(knob, 15.0f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(on ? knob.getRight() - 27.0f : knob.getX() + 3.0f, knob.getY() + 3.0f, 24.0f, 24.0f);
        g.setFont(font(15.0f, true)); g.setColour(col::text());
        g.drawText(title, r.removeFromTop(r.getHeight() / 2), juce::Justification::bottomLeft);
        g.setFont(font(12.0f)); g.setColour(col::muted());
        g.drawText(sub, r, juce::Justification::topLeft);
    };

    const auto targetName = noteName(target_);
    switch (stage_) {
        case Stage::Setup: {
            toggle(matchRow_, "Match a pitch", matchPitch_ ? "Sing a target note, with a tuner" : "Off: record any word or sound as it is", matchPitch_);
            if (matchPitch_) {
                panel(g, noteRow_, 14.0f, col::surface(), col::border());
                g.setFont(font(12.0f)); g.setColour(col::muted());
                g.drawText("Target note", noteRow_.withHeight(26).translated(0, 6), juce::Justification::centred);
                g.setFont(font(40.0f, true)); g.setColour(col::text());
                g.drawText(targetName, noteRow_.withTrimmedTop(18), juce::Justification::centred);
                for (auto b : {noteMinus_, notePlus_}) panel(g, b, 28.0f, col::bg(), col::border2());
                g.setFont(font(26.0f)); g.setColour(col::text());
                g.drawText(juce::String::fromUTF8("\xe2\x88\x92"), noteMinus_, juce::Justification::centred);
                g.drawText("+", notePlus_, juce::Justification::centred);
            }
            g.setFont(font(13.0f)); g.setColour(col::muted());
            g.drawFittedText(matchPitch_
                ? juce::String::fromUTF8("Sing \xe2\x80\x9c" "ah\xe2\x80\x9d (or any sound) on ") + targetName
                      + " and hold it. After half a second steady, we count you in 3, 2, 1, then record 2 seconds."
                : juce::String("A 3, 2, 1 countdown, then it records until you tap again (up to 10 s). "
                               "Any word, shout or sound: it plays exactly as recorded on the note you pick."),
                big_.withHeight(60), juce::Justification::centredTop, 3);
            g.setFont(font(14.0f)); g.setColour(col::blue());
            g.drawText(juce::String::fromUTF8("Or import a sound file\xe2\x80\xa6"), importLink_, juce::Justification::centred);
            button(g, primary_, matchPitch_ ? "Start" : "Start countdown", true);
            break;
        }
        case Stage::Tune: {
            auto r = big_;
            g.setFont(font(13.0f)); g.setColour(col::muted());
            g.drawText("Sing " + targetName, r.removeFromTop(24), juce::Justification::centred);
            const float cents = centsOff_(liveHz_);
            const bool heard = liveHz_ > 0.0f;
            g.setFont(font(64.0f, true)); g.setColour(col::text());
            g.drawText(targetName, r.removeFromTop(80), juce::Justification::centred);
            // Tuner: -50..+50 cents.
            auto meter = r.removeFromTop(60).reduced(8, 16);
            g.setColour(col::border()); g.fillRoundedRectangle(meter.toFloat(), 6.0f);
            const float cx = static_cast<float>(meter.getCentreX());
            const float zone = static_cast<float>(meter.getWidth()) * 0.25f;
            g.setColour(col::green().withAlpha(0.25f));
            g.fillRect(juce::Rectangle<float>(cx - zone * 0.5f, static_cast<float>(meter.getY()), zone, static_cast<float>(meter.getHeight())));
            if (heard) {
                const float x = cx + juce::jlimit(-50.0f, 50.0f, cents) / 50.0f * static_cast<float>(meter.getWidth()) * 0.5f;
                g.setColour(std::abs(cents) < 25.0f ? col::green() : col::red());
                g.fillRoundedRectangle(x - 3.0f, static_cast<float>(meter.getY()) - 6.0f, 6.0f, static_cast<float>(meter.getHeight()) + 12.0f, 3.0f);
            }
            g.setFont(font(12.0f)); g.setColour(col::dim());
            g.drawText("flat", meter.withY(meter.getBottom() + 4).withHeight(16), juce::Justification::centredLeft);
            g.drawText("sharp", meter.withY(meter.getBottom() + 4).withHeight(16), juce::Justification::centredRight);
            r.removeFromTop(20);
            g.setFont(font(15.0f, true)); g.setColour(col::text2());
            juce::String msg = !heard ? juce::String("Listening for your note") :
                std::abs(cents) > 600.0f ? juce::String("That's a different note") :
                juce::String((cents >= 0 ? "+" : "")) + juce::String(juce::roundToInt(cents)) + " cents";
            g.drawText(msg, r.removeFromTop(24), juce::Justification::centred);
            // Hold progress.
            auto bar = r.removeFromTop(40).reduced(40, 14).toFloat();
            g.setColour(col::border()); g.fillRoundedRectangle(bar, 6.0f);
            g.setColour(col::blue()); g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * static_cast<float>(steadyFor_ / kHoldSeconds)), 6.0f);
            g.setFont(font(12.0f)); g.setColour(col::muted());
            g.drawText("Hold steady to start the countdown", r.removeFromTop(20), juce::Justification::centred);
            button(g, secondary_, "Skip the wait: start countdown now", false);
            break;
        }
        case Stage::Countdown: {
            const int n = juce::jlimit(1, 3, 3 - static_cast<int>(stageTime_));
            g.setFont(font(15.0f)); g.setColour(col::muted());
            g.drawText(matchPitch_ ? "Get ready to sing " + targetName : juce::String("Get ready"),
                       big_.withHeight(40).translated(0, big_.getHeight() / 2 - 120), juce::Justification::centred);
            g.setFont(font(120.0f, true)); g.setColour(col::blue());
            g.drawText(juce::String(n), big_.withSizeKeepingCentre(big_.getWidth(), 160), juce::Justification::centred);
            g.setFont(font(13.0f)); g.setColour(col::muted());
            g.drawText(matchPitch_ ? "Keep singing, or breathe and come back in. Recording starts at 0." : "Recording starts at 0.",
                       big_.withHeight(30).translated(0, big_.getHeight() / 2 + 90), juce::Justification::centred);
            button(g, secondary_, "Cancel countdown", false);
            break;
        }
        case Stage::Recording: {
            const double secs = processor_.inputRecordingSeconds();
            const double total = matchPitch_ ? kMatchTake : kFreeMax;
            auto c = big_.withSizeKeepingCentre(180, 180).toFloat();
            g.setColour(col::red().withAlpha(0.18f)); g.fillEllipse(c);
            g.setColour(col::red()); g.fillEllipse(c.reduced(60.0f));
            juce::Path arc;
            arc.addCentredArc(c.getCentreX(), c.getCentreY(), 86.0f, 86.0f, 0.0f, 0.0f,
                              juce::MathConstants<float>::twoPi * static_cast<float>(juce::jlimit(0.0, 1.0, secs / total)), true);
            g.strokePath(arc, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setFont(font(15.0f, true)); g.setColour(col::text());
            g.drawText("Recording  " + juce::String(secs, 1) + " s", big_.withHeight(30).translated(0, big_.getHeight() / 2 + 100),
                       juce::Justification::centred);
            if (!matchPitch_) button(g, primary_, "Tap to stop", true, true, col::red());
            break;
        }
        case Stage::Review: {
            if (take_.empty()) {
                g.setFont(font(15.0f)); g.setColour(col::text2());
                g.drawFittedText("Didn't catch anything. Check the input level and try again.", big_, juce::Justification::centred, 2);
            } else {
                g.setFont(font(15.0f, true));
                juce::String head;
                if (matchPitch_) {
                    const bool ok = std::abs(takeCents_) < 30.0f;
                    g.setColour(ok ? col::green() : col::red());
                    head = juce::String::fromUTF8(ok ? "\xe2\x9c\x93 " : "") + targetName + ", "
                         + (takeCents_ >= 0 ? "+" : "") + juce::String(juce::roundToInt(takeCents_)) + " cents";
                } else {
                    g.setColour(col::text());
                    head = "Recorded";
                }
                g.drawText(head, big_.withHeight(26), juce::Justification::centredLeft);
                g.setFont(font(12.0f)); g.setColour(col::muted());
                g.drawText(juce::String(static_cast<double>(take_.size()) / sampleRate_, 1) + juce::String::fromUTF8(" s \xc2\xb7 attack trimmed")
                               + (matchPitch_ && takeSteady_ ? juce::String::fromUTF8(" \xc2\xb7 steady the whole time") : juce::String()),
                           big_.withTrimmedTop(28).withHeight(20), juce::Justification::centredLeft);
                // Waveform.
                panel(g, wave_, 12.0f, col::surface(), col::border());
                auto w = wave_.reduced(8, 8).toFloat();
                g.setColour(col::blue());
                const int cols = static_cast<int>(w.getWidth());
                for (int x = 0; x < cols; ++x) {
                    const auto a = take_.size() * static_cast<std::size_t>(x) / static_cast<std::size_t>(cols);
                    const auto b = std::max(a + 1, take_.size() * static_cast<std::size_t>(x + 1) / static_cast<std::size_t>(cols));
                    float pk = 0.0f;
                    for (auto i = a; i < b && i < take_.size(); ++i) pk = std::max(pk, std::abs(take_[i]));
                    const float h = std::max(1.0f, pk * w.getHeight());
                    g.fillRect(w.getX() + static_cast<float>(x), w.getCentreY() - h * 0.5f, 1.0f, h);
                }
                button(g, play_, juce::String::fromUTF8("\xe2\x96\xb6  Play it back"), false);
                toggle(followRow_, "Follow my pitch when played",
                       followPitch_ ? "Stretched to whatever note you play" : "Plays as recorded on its note", followPitch_);
            }
            button(g, secondary_, "Retry", false);
            button(g, primary_, "Keep", true, !take_.empty());
            break;
        }
    }
}

// Taps act on release (G26): starting to scroll or drag presses nothing.
void RecorderView::mouseUp(const juce::MouseEvent& e) {
    if (tap::isTap(e)) tap_(tap::atPress(e));
}

void RecorderView::tap_(const juce::MouseEvent& e) {
    const auto pt = e.getPosition();
    if (cancel_.contains(pt)) {
        if (stage_ == Stage::Recording && !matchPitch_) { finishRecording_(); return; }
        close_(false);
        return;
    }
    switch (stage_) {
        case Stage::Setup:
            if (matchRow_.contains(pt)) { matchPitch_ = !matchPitch_; resized(); repaint(); }
            else if (matchPitch_ && noteMinus_.contains(pt)) { target_ = std::max(28, target_ - 1); repaint(); }
            else if (matchPitch_ && notePlus_.contains(pt)) { target_ = std::min(96, target_ + 1); repaint(); }
            else if (primary_.contains(pt)) startTuneOrCountdown_();
            else if (importLink_.contains(pt) && onImport) { setVisible(false); onImport(); }
            break;
        case Stage::Tune:
            if (secondary_.contains(pt)) setStage_(Stage::Countdown);
            break;
        case Stage::Countdown:
            if (secondary_.contains(pt)) setStage_(Stage::Setup);
            break;
        case Stage::Recording:
            if (!matchPitch_ && primary_.contains(pt)) finishRecording_();
            break;
        case Stage::Review:
            if (secondary_.contains(pt)) startTuneOrCountdown_();
            else if (primary_.contains(pt) && !take_.empty()) close_(true);
            else if (play_.contains(pt) && !take_.empty()) {
                auto c = std::make_shared<audio::TTSClip>();
                c->sampleRate = sampleRate_; c->samples = take_;
                processor_.previewSamples(c, 0, take_.size());
            } else if (followRow_.contains(pt)) { followPitch_ = !followPitch_; repaint(); }
            break;
    }
}

bool RecorderView::keyPressed(const juce::KeyPress& k) {
    if (k == juce::KeyPress::escapeKey) { close_(false); return true; }
    if (k == juce::KeyPress::spaceKey && stage_ == Stage::Recording && !matchPitch_) { finishRecording_(); return true; }
    if (k == juce::KeyPress::returnKey) {
        if (stage_ == Stage::Setup) { startTuneOrCountdown_(); return true; }
        if (stage_ == Stage::Review && !take_.empty()) { close_(true); return true; }
    }
    return false;
}

} // namespace guitar_dsp::app
