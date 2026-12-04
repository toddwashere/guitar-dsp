#include "CaptureBar.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace guitar_dsp::app {

namespace {
const juce::Colour kSurface(0xff17191f), kBorder(0xff262a33), kText(0xfff2f3f5), kMuted(0xff9aa0aa), kRec(0xffff5a52);

juce::String clock(double s) {
    const int t = static_cast<int>(s + 0.5);
    return juce::String(t / 60) + ":" + juce::String(t % 60).paddedLeft('0', 2);
}

juce::File takesFolder() {
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Guitar Speak Takes");
}
} // namespace

CaptureBar::CaptureBar(PluginProcessor& p) : processor_(p) {
    for (auto* b : { &recordBtn_, &playBtn_, &loopBtn_, &moreBtn_ }) {
        b->setColour(juce::TextButton::buttonColourId, kSurface);
        b->setColour(juce::TextButton::textColourOffId, kText);
        b->setColour(juce::TextButton::textColourOnId, juce::Colours::black);
        addAndMakeVisible(*b);
    }
    moreBtn_.setButtonText(juce::String::fromUTF8("\xe2\x8b\xaf"));   // ⋯
    moreBtn_.setTooltip("Save or open a recording");
    recordBtn_.setTooltip("Record your guitar (dry), up to a minute");
    playBtn_.setTooltip("Play the recording through the current sound");
    loopBtn_.setTooltip("Repeat the recording");
    loopBtn_.setClickingTogglesState(true);
    loopBtn_.setToggleState(processor_.captureLooping(), juce::dontSendNotification);

    recordBtn_.onClick = [this] {
        if (processor_.captureIsRecording()) processor_.captureStop();
        else processor_.captureRecord();
        refresh();
    };
    playBtn_.onClick = [this] {
        if (processor_.captureIsPlaying()) processor_.captureStop();
        else processor_.capturePlay();
        refresh();
    };
    loopBtn_.onClick = [this] { processor_.captureSetLoop(loopBtn_.getToggleState()); refresh(); };
    moreBtn_.onClick = [this] { showMenu(); };

    refresh();
    startTimerHz(10);
}

CaptureBar::~CaptureBar() { stopTimer(); }

void CaptureBar::paint(juce::Graphics& g) {
    g.setColour(kMuted);
    g.setFont(juce::FontOptions(14.0f));
    g.drawText(timeText_, timeArea_, juce::Justification::centred);
    if (processor_.captureIsRecording()) {   // red dot while recording
        g.setColour(kRec);
        g.fillEllipse(juce::Rectangle<float>(8.0f, 8.0f).withCentre(timeArea_.toFloat().getCentre().withX(static_cast<float>(timeArea_.getX()) + 6.0f)));
    }
}

void CaptureBar::resized() {
    auto r = getLocalBounds();
    moreBtn_.setBounds(r.removeFromRight(44));
    r.removeFromRight(8);
    const int w = std::min(104, (r.getWidth() - 3 * 8 - 70) / 3);
    recordBtn_.setBounds(r.removeFromLeft(w));
    r.removeFromLeft(8);
    playBtn_.setBounds(r.removeFromLeft(w));
    r.removeFromLeft(8);
    loopBtn_.setBounds(r.removeFromLeft(std::min(w, 72)));
    r.removeFromLeft(8);
    timeArea_ = r;
}

void CaptureBar::timerCallback() { refresh(); }

void CaptureBar::refresh() {
    const bool rec = processor_.captureIsRecording();
    const bool play = processor_.captureIsPlaying();
    const double len = processor_.captureSeconds();
    const auto on = accent ? accent() : juce::Colour(0xff3eafff);

    recordBtn_.setButtonText(rec ? juce::String::fromUTF8("\xe2\x96\xa0 Stop") : juce::String::fromUTF8("\xe2\x97\x8f Record"));
    recordBtn_.setColour(juce::TextButton::buttonColourId, rec ? kRec : kSurface);
    playBtn_.setButtonText(play ? juce::String::fromUTF8("\xe2\x96\xa0 Stop") : juce::String::fromUTF8("\xe2\x96\xb6 Play"));
    playBtn_.setColour(juce::TextButton::buttonColourId, play ? on : kSurface);
    playBtn_.setEnabled(rec || len > 0.05);
    loopBtn_.setColour(juce::TextButton::buttonOnColourId, on);

    juce::String t;
    if (rec) t = clock(len) + " / " + clock(PluginProcessor::kCaptureSeconds);
    else if (play) t = clock(processor_.capturePositionSeconds()) + " / " + clock(len);
    else if (len > 0.05) t = clock(len) + " recorded";
    else t = "Record a riff, then hear it through any sound";
    if (t != timeText_) { timeText_ = t; repaint(); }
    else if (rec) repaint(timeArea_);
}

void CaptureBar::showMenu() {
    juce::PopupMenu m;
    const bool has = processor_.captureSeconds() > 0.05 && !processor_.captureIsRecording();
    m.addItem(juce::String::fromUTF8("Save recording as WAV\xe2\x80\xa6"), has, false, [this] { saveTake(); });
    m.addItem(juce::String::fromUTF8("Open a recording\xe2\x80\xa6"), [this] { openRecording(); });
    m.addSeparator();
    m.addItem("Clear", has, false, [this] { processor_.captureClear(); refresh(); });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&moreBtn_));
}

void CaptureBar::saveTake() {
    auto take = processor_.captureTake();
    if (take.empty()) return;
    const double sr = processor_.recordingSampleRate();
    takesFolder().createDirectory();
    const auto suggested = takesFolder().getChildFile("Take " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H.%M.%S") + ".wav");
    chooser_ = std::make_unique<juce::FileChooser>("Save recording", suggested, "*.wav");
    auto data = std::make_shared<std::vector<float>>(std::move(take));
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [data, sr](const juce::FileChooser& fc) {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (!f.hasFileExtension("wav")) f = f.withFileExtension("wav");
        f.deleteFile();   // FileOutputStream appends to an existing file
        auto stream = std::make_unique<juce::FileOutputStream>(f);
        if (!stream->openedOk()) return;
        std::unique_ptr<juce::OutputStream> out = std::move(stream);
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(out, juce::AudioFormatWriterOptions{}
                                                      .withSampleRate(sr).withNumChannels(1).withBitsPerSample(24));
        if (writer == nullptr) return;
        const float* ch[] = { data->data() };
        writer->writeFromFloatArrays(ch, 1, static_cast<int>(data->size()));
    });
}

void CaptureBar::openRecording() {
    chooser_ = std::make_unique<juce::FileChooser>("Open a recording", takesFolder(), "*.wav;*.aif;*.aiff;*.caf;*.flac");
    juce::Component::SafePointer<CaptureBar> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe](const juce::FileChooser& fc) {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (!f.existsAsFile()) return;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
        if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels < 1) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Can't open " + f.getFileName(),
                                                   "That doesn't look like an audio file Guitar Speak can read.");
            return;
        }
        const auto len = static_cast<int>(std::min<juce::int64>(r->lengthInSamples,
                                                                static_cast<juce::int64>(r->sampleRate * PluginProcessor::kCaptureSeconds)));
        juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len);
        r->read(&buf, 0, len, 0, true, true);
        std::vector<float> mono(static_cast<std::size_t>(len), 0.0f);
        for (int c = 0; c < buf.getNumChannels(); ++c)
            for (int i = 0; i < len; ++i)
                mono[static_cast<std::size_t>(i)] += buf.getSample(c, i) / static_cast<float>(buf.getNumChannels());
        safe->processor_.captureLoad(std::move(mono), r->sampleRate);
        safe->refresh();
    });
}

} // namespace guitar_dsp::app
