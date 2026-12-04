#include "CaptureBar.h"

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

juce::File CaptureBar::recordingsFolder() {
    // Mac: ~/Documents/Guitar Speak/Recordings. iPhone: the app's Documents
    // (visible in the Files app).
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Guitar Speak").getChildFile("Recordings");
}

CaptureBar::CaptureBar(PluginProcessor& p) : processor_(p) {
    for (auto* b : { &recordBtn_, &playBtn_, &loopBtn_, &moreBtn_, &soundChip_ }) {
        b->setColour(juce::TextButton::buttonColourId, kSurface);
        b->setColour(juce::TextButton::textColourOffId, kText);
        b->setColour(juce::TextButton::textColourOnId, juce::Colours::black);
        addAndMakeVisible(*b);
    }
    soundChip_.setColour(juce::TextButton::textColourOffId, kMuted);
    moreBtn_.setButtonText(juce::String::fromUTF8("\xe2\x8b\xaf"));   // ⋯
    moreBtn_.setTooltip("Recent recordings, save, open");
    recordBtn_.setTooltip("Record up to a minute: your guitar and the sound you hear");
    playBtn_.setTooltip("Play the recording");
    loopBtn_.setButtonText(juce::String::fromUTF8("\xe2\x86\xbb Loop"));   // ↻
    loopBtn_.setTooltip("Repeat the recording");
    loopBtn_.setClickingTogglesState(true);
    loopBtn_.setToggleState(processor_.captureLooping(), juce::dontSendNotification);
    soundChip_.setTooltip("How the recording plays back");

    recordBtn_.onClick = [this] {
        if (processor_.captureIsRecording()) { processor_.captureStop(); refresh(); return; }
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
    moreBtn_.onClick = [this] { showMenu(); };
    soundChip_.onClick = [this] { showPlaybackMenu(); };

    refresh();
    startTimerHz(20);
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
        g.drawText(rec ? juce::String::fromUTF8("Listening\xe2\x80\xa6") : juce::String("Record a riff, then hear it through any sound"),
                   waveArea_, juce::Justification::centred);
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
    waveArea_ = r.removeFromTop(std::max(0, r.getHeight() - 48));
    r.removeFromTop(8);
    moreBtn_.setBounds(r.removeFromRight(44));
    r.removeFromRight(8);
    const int w = std::min(104, (r.getWidth() - 3 * 8 - 60) / 3);
    recordBtn_.setBounds(r.removeFromLeft(w));
    r.removeFromLeft(8);
    playBtn_.setBounds(r.removeFromLeft(w));
    r.removeFromLeft(8);
    loopBtn_.setBounds(r.removeFromLeft(std::min(w, 84)));
    r.removeFromLeft(8);
    timeArea_ = r;
}

void CaptureBar::timerCallback() { refresh(); }

void CaptureBar::refresh() {
    updatePeaks();
    const bool rec = processor_.captureIsRecording();
    const bool play = processor_.captureIsPlaying();
    const double len = processor_.captureSeconds();
    const bool has = len > 0.05;
    const auto on = accent ? accent() : juce::Colour(0xff3eafff);

    if (wasRecording_ && !rec && len > 0.3) saveToLibrary();   // every take lands in Recordings
    wasRecording_ = rec;

    recordBtn_.setButtonText(rec ? juce::String::fromUTF8("\xe2\x96\xa0 Stop") : juce::String::fromUTF8("\xe2\x97\x8f Record"));
    recordBtn_.setColour(juce::TextButton::buttonColourId, rec ? kRec : kSurface);
    playBtn_.setButtonText(play ? juce::String::fromUTF8("\xe2\x96\xa0 Stop") : juce::String::fromUTF8("\xe2\x96\xb6 Play"));
    playBtn_.setColour(juce::TextButton::buttonColourId, play ? on : kSurface);
    playBtn_.setEnabled(rec || has);
    loopBtn_.setColour(juce::TextButton::buttonOnColourId, on);
    soundChip_.setVisible(has && !rec);
    const auto chip = playbackLabel();
    if (soundChip_.getButtonText() != chip) soundChip_.setButtonText(chip);

    juce::String t;
    if (rec) t = clock(len);
    else if (play) t = "-" + clock(std::max(0.0, len - processor_.capturePositionSeconds()));   // time left
    else if (has) t = clock(len);
    // Only redraw when something moves (idle = no work, matters on iPhone).
    if (t != timeText_ || rec || play || len != lastDrawnLen_) { timeText_ = t; lastDrawnLen_ = len; repaint(); }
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

void CaptureBar::seekTo(int x) {
    const int len = processor_.captureLengthSamples();
    if (len <= 0 || processor_.captureIsRecording()) return;
    const auto inner = waveArea_.toFloat().reduced(10.0f, 6.0f);
    const double frac = juce::jlimit(0.0, 1.0, static_cast<double>((static_cast<float>(x) - inner.getX()) / inner.getWidth()));
    const double sec = frac * len / processor_.recordingSampleRate();
    if (processor_.captureIsPlaying()) processor_.captureSeek(sec);
    else processor_.capturePlay(sec);
    refresh();
}

void CaptureBar::mouseDown(const juce::MouseEvent& e) {
    if (waveArea_.contains(e.getPosition())) seekTo(e.x);
}

void CaptureBar::mouseDrag(const juce::MouseEvent& e) {
    if (waveArea_.contains(e.getMouseDownPosition())) seekTo(e.x);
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
    m.addItem("Clear", has, false, [this] { processor_.captureClear(); recordedWith_.clear(); refresh(); });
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
    const auto with = recordedWith_;
    juce::Thread::launch([dry, heard, sr, folder, with, now] {
        if (!folder.createDirectory()) return;
        writeWav(folder.getChildFile("guitar.wav"), *dry, sr);
        if (!heard->empty()) writeWav(folder.getChildFile("heard.wav"), *heard, sr);
        auto* o = new juce::DynamicObject();
        o->setProperty("recordedWith", with);
        o->setProperty("date", now.toISO8601(true));
        o->setProperty("seconds", static_cast<double>(dry->size()) / sr);
        o->setProperty("sampleRate", sr);
        folder.getChildFile("take.json").replaceWithText(juce::JSON::toString(juce::var(o)));
    });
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
    refresh();
}

void CaptureBar::exportTake(bool heard) {
    auto take = processor_.captureTake(heard);
    if (take.empty()) return;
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
                                                   "That doesn't look like an audio file Guitar Speak can read.");
            return;
        }
        safe->processor_.captureLoad(std::move(mono), {}, sr);
        safe->recordedWith_ = f.getFileNameWithoutExtension();
        safe->refresh();
    });
}

} // namespace guitar_dsp::app
