#include "CaptureBar.h"
#include "util/ProductName.h"
#include "TapGuard.h"
#include "AssetLocator.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace guitar_dsp::app {

namespace {
const juce::Colour kSurface(0xff17191f), kBorder(0xff262a33), kText(0xfff2f3f5), kMuted(0xff9aa0aa), kRec(0xffff5a52);
using PB = PluginProcessor::CapturePlayback;

juce::String clock(double s) {
    const int t = static_cast<int>(s + 0.5);
    return juce::String(t / 60) + ":" + juce::String(t % 60).paddedLeft('0', 2);
}

bool writeWav(const juce::File& f, const std::vector<float>& data, double sr) {
    f.deleteFile();   // FileOutputStream appends to an existing file
    auto stream = std::make_unique<juce::FileOutputStream>(f);
    if (!stream->openedOk()) return false;
    std::unique_ptr<juce::OutputStream> out = std::move(stream);
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor(out, juce::AudioFormatWriterOptions{}
                                              .withSampleRate(sr).withNumChannels(1).withBitsPerSample(24));
    if (writer == nullptr) return false;
    const float* ch[] = { data.data() };
    return writer->writeFromFloatArrays(ch, 1, static_cast<int>(data.size()));
}

// Reads any audio file as mono; caps at the capture length.
std::vector<float> readMono(const juce::File& f, double& sr) {
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
    if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels < 1 || !(r->sampleRate > 0.0)) return {};
    sr = r->sampleRate;
    const auto len = static_cast<int>(std::min<juce::int64>(r->lengthInSamples,
                                                            static_cast<juce::int64>(r->sampleRate * PluginProcessor::kCaptureSeconds)));
    juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len);
    r->read(&buf, 0, len, 0, true, true);
    std::vector<float> mono(static_cast<std::size_t>(len), 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int i = 0; i < len; ++i)
            mono[static_cast<std::size_t>(i)] += buf.getSample(c, i) / static_cast<float>(buf.getNumChannels());
    return mono;
}
} // namespace

void IconButton::paintButton(juce::Graphics& g, bool over, bool down) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = getToggleState();
    auto bg = fill_;
    if (down) bg = bg.brighter(0.15f); else if (over) bg = bg.brighter(0.07f);
    g.setColour(isEnabled() ? bg : bg.withMultipliedAlpha(0.5f));
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(juce::Colour(0xff3a3f4a));
    g.drawRoundedRectangle(r, 8.0f, 1.0f);
    const auto ink = isEnabled() ? (on ? juce::Colours::black : ink_) : ink_.withAlpha(0.35f);
    g.setColour(ink);
    auto box = r;
    if (label_.isNotEmpty()) box = box.removeFromLeft(r.getHeight());
    const auto c = box.getCentre();
    const float s = std::min(box.getWidth(), box.getHeight()) * 0.30f;   // icon half-size
    juce::Path p;
    switch (icon_) {
        case Icon::Record: g.fillEllipse(juce::Rectangle<float>(s * 1.3f, s * 1.3f).withCentre(c)); break;
        case Icon::Stop:   g.fillRoundedRectangle(juce::Rectangle<float>(s * 1.2f, s * 1.2f).withCentre(c), 2.0f); break;
        case Icon::Play:
            p.addTriangle(c.x - s * 0.55f, c.y - s * 0.7f, c.x - s * 0.55f, c.y + s * 0.7f, c.x + s * 0.75f, c.y);
            g.fillPath(p); break;
        case Icon::Loop: {   // Logic-style: a rounded box made of two arrows (top runs right, bottom runs left)
            const float w = s * 1.25f, hh = s * 0.7f, rad = hh * 0.9f, head = 3.6f;
            const float l = c.x - w, r2 = c.x + w, t = c.y - hh, b = c.y + hh;
            juce::Path top, bottom;
            top.startNewSubPath(l, c.y + 1.0f);                  // left side up, across the top
            top.lineTo(l, t + rad);
            top.quadraticTo(l, t, l + rad, t);
            top.lineTo(r2 - head, t);
            bottom.startNewSubPath(r2, c.y - 1.0f);              // right side down, across the bottom
            bottom.lineTo(r2, b - rad);
            bottom.quadraticTo(r2, b, r2 - rad, b);
            bottom.lineTo(l + head, b);
            const juce::PathStrokeType stroke(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.strokePath(top, stroke);
            g.strokePath(bottom, stroke);
            juce::Path heads;
            heads.addTriangle(r2 - head - 1.0f, t - head, r2 - head - 1.0f, t + head, r2 + 1.5f, t);
            heads.addTriangle(l + head + 1.0f, b - head, l + head + 1.0f, b + head, l - 1.5f, b);
            g.fillPath(heads);
            break;
        }
        case Icon::Metronome: {   // classic pyramid metronome: rounded top, base, swinging arm with a weight
            const float hh = s * 0.95f, topW = s * 0.28f, botW = s * 0.85f;
            const float t = c.y - hh, b = c.y + hh * 0.85f;
            juce::Path body;
            body.startNewSubPath(c.x - botW, b);
            body.lineTo(c.x - topW, t + 2.0f);
            body.quadraticTo(c.x, t - 1.5f, c.x + topW, t + 2.0f);   // rounded top
            body.lineTo(c.x + botW, b);
            body.closeSubPath();
            const juce::PathStrokeType stroke(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.strokePath(body, stroke);
            g.drawLine(c.x - botW * 0.55f, b - hh * 0.32f, c.x + botW * 0.55f, b - hh * 0.32f, 1.6f);   // base plate
            // Arm from the pivot (just above the base) out past the body; it swings with the click.
            const juce::Point<float> pivot(c.x, b - hh * 0.32f);
            const float ang = needle_ * 0.6f;   // radians either side of upright
            const float armLen = hh * 1.75f;
            const juce::Point<float> tip(pivot.x + armLen * std::sin(ang), pivot.y - armLen * std::cos(ang));
            juce::Path arm;
            arm.startNewSubPath(pivot);
            arm.lineTo(tip);
            g.strokePath(arm, stroke);
            const juce::Point<float> weight(pivot.x + armLen * 0.62f * std::sin(ang), pivot.y - armLen * 0.62f * std::cos(ang));
            g.fillEllipse(juce::Rectangle<float>(4.2f, 4.2f).withCentre(weight));
            break;
        }
        case Icon::More:
            for (int i = -1; i <= 1; ++i) g.fillEllipse(juce::Rectangle<float>(4.0f, 4.0f).withCentre({ c.x + static_cast<float>(i) * 7.0f, c.y }));
            break;
    }
    if (label_.isNotEmpty()) {
        g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText(label_, r.withTrimmedLeft(r.getHeight() - 6.0f).withTrimmedRight(6.0f), juce::Justification::centredLeft);
    }
}

// Metronome settings, shown in a call-out from the metronome button.
class MetronomePanel : public juce::Component {
public:
    explicit MetronomePanel(PluginProcessor& p) : p_(p) {
        onBtn_.setToggleState(p_.metronomeOn(), juce::dontSendNotification);
        onBtn_.onClick = [this] { p_.setMetronome(onBtn_.getToggleState()); if (changed) changed(); };
        playBtn_.setToggleState(p_.clickOnPlayback(), juce::dontSendNotification);
        playBtn_.onClick = [this] { p_.setClickOnPlayback(playBtn_.getToggleState()); };
        bpm_.setRange(40.0, 240.0, 1.0);
        bpm_.setValue(p_.metronomeBpm(), juce::dontSendNotification);
        bpm_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 24);
        bpm_.setTextValueSuffix(" bpm");
        bpm_.onValueChange = [this] { p_.setMetronomeBpm(bpm_.getValue()); if (changed) changed(); };
        tap_.onClick = [this] { tapTempo(); };
        note_.setText("Record counts in one bar, then records whole bars.", juce::dontSendNotification);
        note_.setColour(juce::Label::textColourId, kMuted);
        note_.setFont(juce::FontOptions(12.0f));
        for (auto* c : std::initializer_list<juce::Component*> { &onBtn_, &bpm_, &tap_, &playBtn_, &note_ }) addAndMakeVisible(c);
        setSize(300, 170);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(12);
        onBtn_.setBounds(r.removeFromTop(26));
        r.removeFromTop(6);
        auto row = r.removeFromTop(30);
        tap_.setBounds(row.removeFromRight(56));
        row.removeFromRight(8);
        bpm_.setBounds(row);
        r.removeFromTop(6);
        playBtn_.setBounds(r.removeFromTop(26));
        r.removeFromTop(4);
        note_.setBounds(r);
    }
    std::function<void()> changed;
private:
    void tapTempo() {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (!taps_.empty() && now - taps_.back() > 2000.0) taps_.clear();
        taps_.push_back(now);
        if (taps_.size() > 6) taps_.erase(taps_.begin());
        if (taps_.size() >= 2) bpm_.setValue(juce::roundToInt(60000.0 * static_cast<double>(taps_.size() - 1) / (taps_.back() - taps_.front())));
    }
    PluginProcessor& p_;
    juce::ToggleButton onBtn_ { "Metronome click" }, playBtn_ { "Click while playing back" };
    juce::Slider bpm_ { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::TextButton tap_ { "Tap" };
    juce::Label note_;
    std::vector<double> taps_;
};

juce::File CaptureBar::recordingsFolder() {
    // Mac: ~/Documents/Guitar Speech/Recordings. iPhone: the app's Documents
    // (visible in the Files app).
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile(guitar_dsp::kProductName).getChildFile("Recordings");
}

CaptureBar::CaptureBar(PluginProcessor& p) : processor_(p) {
    soundChip_.setColour(juce::TextButton::buttonColourId, kSurface);
    soundChip_.setColour(juce::TextButton::textColourOffId, kMuted);
    addAndMakeVisible(soundChip_);
    for (auto* b : { &recordBtn_, &playBtn_, &loopBtn_, &metroBtn_, &moreBtn_ }) addAndMakeVisible(*b);
    recordBtn_.setIconColour(kRec);
    recordBtn_.setTooltip("Record (starts when you play; up to a minute)");
    playBtn_.setTooltip("Play the recording");
    loopBtn_.setTooltip("Repeat the recording");
    metroBtn_.setTooltip("Metronome: click, tempo, count-in");
    moreBtn_.setTooltip("Recent recordings, save, open");
    soundChip_.setTooltip("How the recording plays back");
    loopBtn_.setClickingTogglesState(true);
    loopBtn_.setToggleState(processor_.captureLooping(), juce::dontSendNotification);

    recordBtn_.onClick = [this] {
        if (processor_.captureIsRecording() || processor_.captureArmState() != 0) { processor_.captureStop(); refresh(); return; }
        recordedWith_ = describeSound ? describeSound() : juce::String();
        processor_.captureRecord();
        refresh();
    };
    playBtn_.onClick = [this] {
        if (processor_.captureIsPlaying()) processor_.captureStop();
        else processor_.capturePlay();
        refresh();
    };
    loopBtn_.onClick = [this] { processor_.captureSetLoop(loopBtn_.getToggleState()); refresh(); };
    metroBtn_.onClick = [this] { showMetronome(); };
    moreBtn_.onClick = [this] { showMenu(); };
    soundChip_.onClick = [this] { showPlaybackMenu(); };

    refresh();
    startTimerHz(30);
}

void CaptureBar::showMetronome() {
    auto panel = std::make_unique<MetronomePanel>(processor_);
    juce::Component::SafePointer<CaptureBar> safe(this);
    panel->changed = [safe] { if (safe != nullptr) safe->refresh(); };
    juce::CallOutBox::launchAsynchronously(std::move(panel), metroBtn_.getScreenBounds(), nullptr);
}

CaptureBar::~CaptureBar() { stopTimer(); }

juce::String CaptureBar::playbackLabel() const {
    const auto with = recordedWith_.isNotEmpty() ? recordedWith_ : juce::String("Recording");
    switch (processor_.capturePlayback()) {
        case PB::AsRecorded:     return with + juce::String::fromUTF8(" \xc2\xb7 as recorded \xe2\x96\xbe");
        case PB::ThroughCurrent: return juce::String::fromUTF8("Guitar through the current sound \xe2\x96\xbe");
        case PB::RawGuitar:      return juce::String::fromUTF8("Raw guitar \xe2\x96\xbe");
    }
    return {};
}

void CaptureBar::paint(juce::Graphics& g) {
    paintWave(g);
    g.setColour(kMuted);
    g.setFont(juce::FontOptions(14.0f));
    g.drawText(timeText_, timeArea_, juce::Justification::centred);
    if (processor_.captureIsRecording()) {   // red dot while recording
        g.setColour(kRec);
        g.fillEllipse(juce::Rectangle<float>(8.0f, 8.0f).withCentre({ static_cast<float>(timeArea_.getX()) + 6.0f,
                                                                       static_cast<float>(timeArea_.getCentreY()) }));
    }
}

void CaptureBar::paintWave(juce::Graphics& g) {
    const auto area = waveArea_.toFloat();
    g.setColour(kSurface);
    g.fillRoundedRectangle(area, 10.0f);
    g.setColour(kBorder);
    g.drawRoundedRectangle(area.reduced(0.5f), 10.0f, 1.0f);
    const bool rec = processor_.captureIsRecording();
    const int len = peaksSamples_;
    if (len <= 0 || peaks_.empty()) {
        g.setColour(kMuted.withAlpha(0.7f));
        g.setFont(juce::FontOptions(13.0f));
        const int arm = processor_.captureArmState();
        juce::String msg = "Record a riff, then hear it through any sound";
        if (arm == 1) { g.setColour(kRec); msg = juce::String::fromUTF8("Play when you're ready\xe2\x80\xa6"); }
        if (arm == 2) { g.setColour(kRec); g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
                        msg = "Count-in  " + juce::String(processor_.captureCountInBeatsLeft()); }
        if (rec) msg = juce::String::fromUTF8("Recording\xe2\x80\xa6");
        g.drawText(msg, waveArea_, juce::Justification::centred);
        return;
    }
    const auto inner = area.reduced(10.0f, 6.0f);
    // While recording, the take grows into a 10 s view (then keeps filling it).
    const double sr = processor_.recordingSampleRate();
    const double viewSamples = rec ? std::max(static_cast<double>(len), sr * 10.0) : static_cast<double>(len);
    const double played = processor_.captureIsPlaying() ? processor_.capturePositionSeconds() * sr : -1.0;
    const auto on = rec ? kRec : (accent ? accent() : juce::Colour(0xff3eafff));
    float loudest = 0.02f;
    for (auto pk : peaks_) loudest = std::max(loudest, pk);
    const int bars = std::max(1, static_cast<int>(inner.getWidth() / 3.0f));
    const float mid = inner.getCentreY();
    for (int b = 0; b < bars; ++b) {
        const double s0 = viewSamples * b / bars, s1 = viewSamples * (b + 1) / bars;
        if (s0 >= len) break;
        const int p0 = static_cast<int>(s0) / kPeakBlock;
        const int p1 = std::max(p0 + 1, std::min(static_cast<int>(peaks_.size()), static_cast<int>(s1) / kPeakBlock + 1));
        float pk = 0.0f;
        for (int i = p0; i < p1 && i < static_cast<int>(peaks_.size()); ++i) pk = std::max(pk, peaks_[static_cast<std::size_t>(i)]);
        const float h = std::max(1.5f, (inner.getHeight() * 0.5f) * std::sqrt(pk / loudest));   // sqrt: quiet parts stay visible
        const float x = inner.getX() + static_cast<float>(b) * inner.getWidth() / static_cast<float>(bars);
        const bool done = rec || (played >= 0.0 && s0 <= played);
        g.setColour(done ? on : kMuted.withAlpha(0.55f));
        g.fillRect(juce::Rectangle<float>(x, mid - h, 2.0f, 2.0f * h));
    }
    if (!rec) {   // play/loop range: dim what's outside, handles at both ends
        const float xs = sampleToX(processor_.captureRegionStart());
        const float xe = sampleToX(processor_.captureRegionEnd());
        g.setColour(juce::Colour(0xff0e0f12).withAlpha(0.6f));
        if (xs > inner.getX()) g.fillRect(juce::Rectangle<float>(inner.getX() - 2.0f, area.getY() + 1.0f, xs - inner.getX() + 2.0f, area.getHeight() - 2.0f));
        if (xe < inner.getRight()) g.fillRect(juce::Rectangle<float>(xe, area.getY() + 1.0f, inner.getRight() - xe + 2.0f, area.getHeight() - 2.0f));
        g.setColour(on);
        for (float x : { xs, xe }) {
            g.fillRect(juce::Rectangle<float>(x - 1.0f, area.getY() + 2.0f, 2.0f, area.getHeight() - 4.0f));
            g.fillRoundedRectangle(juce::Rectangle<float>(8.0f, 12.0f).withCentre({ x, area.getY() + 8.0f }), 2.0f);
        }
    }
    if (played >= 0.0) {   // playhead
        const float x = inner.getX() + static_cast<float>(played / viewSamples) * inner.getWidth();
        g.setColour(kText);
        g.fillRect(juce::Rectangle<float>(x - 1.0f, area.getY() + 3.0f, 2.0f, area.getHeight() - 6.0f));
    }
}

void CaptureBar::resized() {
    auto r = getLocalBounds();
    auto chipRow = r.removeFromTop(26);
    soundChip_.setBounds(chipRow.removeFromLeft(std::min(chipRow.getWidth(), 300)).withTrimmedBottom(4));
    waveArea_ = r.removeFromTop(std::max(0, r.getHeight() - 44));
    r.removeFromTop(8);
    moreBtn_.setBounds(r.removeFromRight(44));
    r.removeFromRight(6);
    for (auto* b : { &recordBtn_, &playBtn_, &loopBtn_ }) { b->setBounds(r.removeFromLeft(44)); r.removeFromLeft(6); }
    metroBtn_.setBounds(r.removeFromLeft(processor_.metronomeOn() ? 70 : 44));
    r.removeFromLeft(6);
    timeArea_ = r;
}

void CaptureBar::timerCallback() {
    if (!demoDone_) {   // first time with nothing recorded: load the demo riff (G26)
        if (processor_.captureLengthSamples() > 0 || processor_.captureIsRecording() || processor_.captureArmState() != 0)
            demoDone_ = true;
        else if (--demoWait_ <= 0) {   // try about once a second until audio is running
            demoDone_ = loadDemo_();
            demoWait_ = 30;
        }
    }
    refresh();
}

void CaptureBar::refresh() {
    updatePeaks();
    const bool rec = processor_.captureIsRecording();
    const bool play = processor_.captureIsPlaying();
    const double len = processor_.captureSeconds();
    const bool has = len > 0.05;
    const auto on = accent ? accent() : juce::Colour(0xff3eafff);

    const int arm = processor_.captureArmState();
    if (wasRecording_ && !rec) {   // a take just ended: tidy its ends, then keep it in Recordings
        processor_.captureFinishTake();
        if (processor_.captureSeconds() > 0.3) saveToLibrary();
    }
    wasRecording_ = rec;
    const bool busy = rec || arm != 0;

    recordBtn_.setIcon(busy ? IconButton::Icon::Stop : IconButton::Icon::Record);
    recordBtn_.setFill(busy ? kRec : kSurface);
    recordBtn_.setIconColour(busy ? kText : kRec);
    playBtn_.setIcon(play ? IconButton::Icon::Stop : IconButton::Icon::Play);
    playBtn_.setFill(play ? on : kSurface);
    playBtn_.setIconColour(play ? juce::Colours::black : kText);
    playBtn_.setEnabled(!busy && has);
    loopBtn_.setFill(loopBtn_.getToggleState() ? on : kSurface);
    const bool metro = processor_.metronomeOn();
    metroBtn_.setFill(metro ? on.withAlpha(0.25f) : kSurface);
    metroBtn_.setLabel(metro ? juce::String(juce::roundToInt(processor_.metronomeBpm())) : juce::String());
    if (const int clicks = processor_.metronomeClickCount(); clicks != lastClickCount_) {   // tick: swing across
        lastClickCount_ = clicks;
        needleTarget_ = -needleTarget_;
    }
    needle_ += (needleTarget_ - needle_) * 0.6f;
    metroBtn_.setNeedle(needle_);
    if ((metroBtn_.getWidth() > 56) != metro) resized();
    soundChip_.setVisible(has && !busy);
    const auto chip = playbackLabel();
    if (soundChip_.getButtonText() != chip) soundChip_.setButtonText(chip);

    juce::String t;
    if (arm != 0) t = {};
    else if (rec) t = clock(len);
    else if (play) t = "-" + clock(std::max(0.0, processor_.captureRegionEnd() / processor_.recordingSampleRate()
                                                 - processor_.capturePositionSeconds()));   // time left in the range
    else if (has) t = clock((processor_.captureRegionEnd() - processor_.captureRegionStart()) / processor_.recordingSampleRate());
    // Only redraw when something moves (idle = no work, matters on iPhone).
    if (t != timeText_ || busy || play || len != lastDrawnLen_) { timeText_ = t; lastDrawnLen_ = len; repaint(); }
}

void CaptureBar::updatePeaks() {
    const int version = processor_.captureVersion();
    const int len = processor_.captureLengthSamples();
    if (version != peaksVersion_ || len < peaksSamples_) {   // a new take: start over
        peaksVersion_ = version;
        peaks_.clear();
        peaksSamples_ = 0;
    }
    if (len == peaksSamples_) return;
    // Recompute the last (partial) block, then every new one.
    int start = (peaksSamples_ / kPeakBlock) * kPeakBlock;
    peaks_.resize(static_cast<std::size_t>(start / kPeakBlock));
    for (; start < len; start += kPeakBlock)
        peaks_.push_back(processor_.capturePeak(start, std::min(len, start + kPeakBlock)));
    peaksSamples_ = len;
}

float CaptureBar::sampleToX(double s) const {
    const auto inner = waveInner();
    const int len = std::max(1, processor_.captureLengthSamples());
    return inner.getX() + static_cast<float>(s / len) * inner.getWidth();
}

int CaptureBar::xToSample(float x) const {
    const auto inner = waveInner();
    const double frac = juce::jlimit(0.0, 1.0, static_cast<double>((x - inner.getX()) / inner.getWidth()));
    int s = static_cast<int>(frac * processor_.captureLengthSamples());
    if (processor_.metronomeOn()) {   // handles snap to beats (from the take's start)
        const int beat = processor_.metronomeBeatSamples();
        s = static_cast<int>(std::lround(static_cast<double>(s) / beat)) * beat;
    }
    return juce::jlimit(0, processor_.captureLengthSamples(), s);
}

void CaptureBar::seekTo(int x) {
    const int len = processor_.captureLengthSamples();
    if (len <= 0 || processor_.captureIsRecording()) return;
    const auto inner = waveInner();
    const double frac = juce::jlimit(0.0, 1.0, static_cast<double>((static_cast<float>(x) - inner.getX()) / inner.getWidth()));
    const double s = juce::jlimit(static_cast<double>(processor_.captureRegionStart()),
                                  static_cast<double>(std::max(processor_.captureRegionStart(), processor_.captureRegionEnd() - 1)),
                                  frac * len);
    const double sec = s / processor_.recordingSampleRate();
    if (processor_.captureIsPlaying()) processor_.captureSeek(sec);
    else processor_.capturePlay(std::max(sec, 1.0 / processor_.recordingSampleRate()));
    refresh();
}

void CaptureBar::mouseDown(const juce::MouseEvent& e) {
    drag_ = Drag::None;
    if (!waveArea_.contains(e.getPosition()) || processor_.captureLengthSamples() <= 0 || processor_.captureIsRecording()) return;
    const float xs = sampleToX(processor_.captureRegionStart()), xe = sampleToX(processor_.captureRegionEnd());
    const float x = static_cast<float>(e.x);
    const float grab = e.source.isTouch() ? 18.0f : 10.0f;
    if (std::abs(x - xs) <= grab && std::abs(x - xs) <= std::abs(x - xe)) drag_ = Drag::Start;
    else if (std::abs(x - xe) <= grab) drag_ = Drag::End;
    else drag_ = Drag::Seek;   // seeks on a tap's release, or follows a sideways drag (G26)
}

void CaptureBar::mouseDrag(const juce::MouseEvent& e) {
    const int minLen = static_cast<int>(processor_.recordingSampleRate() * 0.1);
    // Only a sideways drag moves the playhead or a handle: a vertical one is the
    // page scrolling past (the iPhone dock stays put while the page moves).
    const bool sideways = std::abs(e.getDistanceFromDragStartX()) >= std::abs(e.getDistanceFromDragStartY());
    if (tap::stayedPut(e) || !sideways) return;
    if (drag_ == Drag::Seek) { seekTo(e.x); return; }
    if (drag_ == Drag::Start) {
        const int end = processor_.captureRegionEnd();
        processor_.captureSetRegion(std::min(xToSample(static_cast<float>(e.x)), end - minLen), end);
    } else if (drag_ == Drag::End) {
        const int start = processor_.captureRegionStart();
        processor_.captureSetRegion(start, std::max(xToSample(static_cast<float>(e.x)), start + minLen));
    }
    repaint();
}

void CaptureBar::mouseUp(const juce::MouseEvent& e) {
    if (drag_ == Drag::Seek && tap::isTap(e)) seekTo(e.getMouseDownX());
    if ((drag_ == Drag::Start || drag_ == Drag::End) && !tap::isTap(e)) saveRegion();
    drag_ = Drag::None;
}

void CaptureBar::mouseDoubleClick(const juce::MouseEvent& e) {
    if (!waveArea_.contains(e.getPosition()) || processor_.captureLengthSamples() <= 0) return;
    processor_.captureSetRegion(0, 0);   // the whole take again
    saveRegion();
    repaint();
}

void CaptureBar::showPlaybackMenu() {
    juce::PopupMenu m;
    const auto mode = processor_.capturePlayback();
    const auto with = recordedWith_.isNotEmpty() ? recordedWith_ : juce::String("the recorded sound");
    m.addSectionHeader("Play the recording");
    m.addItem("As recorded: " + with + " (play along in any mode)", true, mode == PB::AsRecorded,
              [this] { processor_.captureSetPlayback(PB::AsRecorded); refresh(); });
    m.addItem("Guitar through the current sound (try other kits)", true, mode == PB::ThroughCurrent,
              [this] { processor_.captureSetPlayback(PB::ThroughCurrent); refresh(); });
    m.addItem("Raw guitar, no effects", true, mode == PB::RawGuitar,
              [this] { processor_.captureSetPlayback(PB::RawGuitar); refresh(); });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&soundChip_));
}

void CaptureBar::showMenu() {
    juce::PopupMenu m;
    const bool has = processor_.captureSeconds() > 0.05 && !processor_.captureIsRecording();

    juce::PopupMenu recent;
    auto folders = recordingsFolder().findChildFiles(juce::File::findDirectories, false);
    std::sort(folders.begin(), folders.end(), [](const juce::File& a, const juce::File& b) {
        return a.getFileName().compareNatural(b.getFileName()) > 0;   // names start with the date: newest first
    });
    int shown = 0;
    for (const auto& f : folders) {
        if (!f.getChildFile("guitar.wav").existsAsFile()) continue;
        recent.addItem(f.getFileName(), [this, f] { openSaved(f); });
        if (++shown == 15) break;
    }
    if (shown == 0) recent.addItem("Nothing recorded yet", false, false, [] {});
    m.addSubMenu("Recent recordings", recent);
#if ! JUCE_IOS
    m.addItem(juce::String::fromUTF8("Show recordings folder"), [] {
        recordingsFolder().createDirectory();
        recordingsFolder().revealToUser();
    });
#endif
    m.addItem(juce::String::fromUTF8("Open an audio file\xe2\x80\xa6"), [this] { openRecording(); });
    m.addSeparator();
    m.addItem(juce::String::fromUTF8("Save a copy as heard\xe2\x80\xa6"), has && processor_.captureHasHeardVersion(), false,
              [this] { exportTake(true); });
    m.addItem(juce::String::fromUTF8("Save a copy of the raw guitar\xe2\x80\xa6"), has, false, [this] { exportTake(false); });
    m.addSeparator();
    m.addItem("Clear", has, false, [this] { processor_.captureClear(); recordedWith_.clear(); currentFolder_ = juce::File(); refresh(); });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&moreBtn_));
}

// Every take is kept: Recordings/<date time> <sound>/guitar.wav (dry),
// heard.wav (as you heard it) and take.json (what it was recorded with).
void CaptureBar::saveToLibrary() {
    auto dry = std::make_shared<std::vector<float>>(processor_.captureTake(false));
    auto heard = std::make_shared<std::vector<float>>(processor_.captureTake(true));
    if (dry->empty()) return;
    const double sr = processor_.recordingSampleRate();
    const auto now = juce::Time::getCurrentTime();
    auto name = now.formatted("%Y-%m-%d %H.%M.%S");
    if (recordedWith_.isNotEmpty()) name << " " << juce::File::createLegalFileName(recordedWith_).substring(0, 60);
    const auto folder = recordingsFolder().getChildFile(name);
    currentFolder_ = folder;
    const auto with = recordedWith_;
    const double rs = processor_.captureRegionStart() / sr, re = processor_.captureRegionEnd() / sr;
    juce::Thread::launch([dry, heard, sr, folder, with, now, rs, re] {
        if (!folder.createDirectory()) return;
        writeWav(folder.getChildFile("guitar.wav"), *dry, sr);
        if (!heard->empty()) writeWav(folder.getChildFile("heard.wav"), *heard, sr);
        auto* o = new juce::DynamicObject();
        o->setProperty("recordedWith", with);
        o->setProperty("date", now.toISO8601(true));
        o->setProperty("seconds", static_cast<double>(dry->size()) / sr);
        o->setProperty("sampleRate", sr);
        o->setProperty("playFrom", rs);   // the play/loop range (handles)
        o->setProperty("playTo", re);
        folder.getChildFile("take.json").replaceWithText(juce::JSON::toString(juce::var(o)));
    });
}

void CaptureBar::saveRegion() {
    const auto f = currentFolder_.getChildFile("take.json");
    if (!f.existsAsFile()) return;
    auto json = juce::JSON::parse(f);
    if (auto* o = json.getDynamicObject()) {
        const double sr = processor_.recordingSampleRate();
        o->setProperty("playFrom", processor_.captureRegionStart() / sr);
        o->setProperty("playTo", processor_.captureRegionEnd() / sr);
        f.replaceWithText(juce::JSON::toString(json));
    }
}

void CaptureBar::openSaved(const juce::File& folder) {
    double sr = 48000.0, srHeard = 48000.0;
    auto dry = readMono(folder.getChildFile("guitar.wav"), sr);
    if (dry.empty()) return;
    auto heard = readMono(folder.getChildFile("heard.wav"), srHeard);
    if (!heard.empty() && std::abs(srHeard - sr) > 1.0) heard.clear();
    const auto json = juce::JSON::parse(folder.getChildFile("take.json"));
    processor_.captureLoad(std::move(dry), std::move(heard), sr);
    recordedWith_ = json.getProperty("recordedWith", juce::String()).toString();
    currentFolder_ = folder;
    const double run = processor_.recordingSampleRate();
    const double from = json.getProperty("playFrom", 0.0), to = json.getProperty("playTo", 0.0);
    const int len = processor_.captureLengthSamples();
    const int e = static_cast<int>(to * run);
    processor_.captureSetRegion(static_cast<int>(from * run), e >= len ? 0 : e);
    refresh();
}

void CaptureBar::exportTake(bool heard) {
    auto take = processor_.captureTake(heard);
    if (take.empty()) return;
    {   // just the play/loop range
        const int s = std::clamp(processor_.captureRegionStart(), 0, static_cast<int>(take.size()) - 1);
        const int e = std::clamp(processor_.captureRegionEnd(), s + 1, static_cast<int>(take.size()));
        take = std::vector<float>(take.begin() + s, take.begin() + e);
    }
    const double sr = processor_.recordingSampleRate();
    auto base = juce::String("Recording ") + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H.%M.%S");
    if (heard && recordedWith_.isNotEmpty()) base << " " << juce::File::createLegalFileName(recordedWith_).substring(0, 60);
    if (!heard) base << " (raw guitar)";
    const auto suggested = juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(base + ".wav");
    chooser_ = std::make_unique<juce::FileChooser>("Save a copy", suggested, "*.wav");
    auto data = std::make_shared<std::vector<float>>(std::move(take));
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [data, sr](const juce::FileChooser& fc) {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (!f.hasFileExtension("wav")) f = f.withFileExtension("wav");
        writeWav(f, *data, sr);
    });
}

void CaptureBar::openRecording() {
    chooser_ = std::make_unique<juce::FileChooser>("Open a recording", recordingsFolder(), "*.wav;*.aif;*.aiff;*.caf;*.flac");
    juce::Component::SafePointer<CaptureBar> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe](const juce::FileChooser& fc) {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (!f.existsAsFile()) return;
        // A file from our Recordings folder: use the whole take (heard version + sound name).
        if (f.getParentDirectory().getChildFile("take.json").existsAsFile()) { safe->openSaved(f.getParentDirectory()); return; }
        double sr = 48000.0;
        auto mono = readMono(f, sr);
        if (mono.empty()) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Can't open " + f.getFileName(),
                                                   "That doesn't look like an audio file Guitar Speech can read.");
            return;
        }
        safe->processor_.captureLoad(std::move(mono), {}, sr);
        safe->currentFolder_ = juce::File();
        safe->recordedWith_ = f.getFileNameWithoutExtension();
        safe->refresh();
    });
}

// With nothing recorded yet, the bar holds a demo riff (assets/demo/riff) so
// every sound can be heard without a guitar plugged in (G26). It plays
// through the current sound; record over it any time.
bool CaptureBar::loadDemo_() {
    const auto dir = juce::File(AssetLocator::demoTakeDirectory());
    if (demoSamples_.empty()) {   // read the file once
        double sr = 48000.0;
        demoSamples_ = readMono(dir.getChildFile("guitar.wav"), sr);
        demoRate_ = sr;
        if (demoSamples_.empty()) return true;                      // no demo shipped: stop trying
    }
    if (!processor_.captureLoad(demoSamples_, {}, demoRate_)) return false;   // audio not running yet
    demoSamples_ = {};
    const auto json = juce::JSON::parse(dir.getChildFile("take.json"));
    recordedWith_ = json.getProperty("recordedWith", juce::String("Demo riff")).toString();
    currentFolder_ = juce::File();   // never write region changes into the app bundle
    processor_.captureSetPlayback(PB::ThroughCurrent);
    refresh();
    return true;
}

} // namespace guitar_dsp::app
