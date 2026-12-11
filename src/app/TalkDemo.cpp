#include "TalkDemo.h"

#include "AssetLocator.h"
#include "PluginProcessor.h"
#include "SimpleView.h"
#include "ai/WhisperTranscriber.h"
#include "audio/EngineAligner.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <map>

namespace guitar_dsp::app {

namespace {
const char* kSentences[] = {
    "hey man are you ok?",
    "this is a sentence with interesting words",
    "do the words start cleanly when you pluck through a typed sentence?",
};
const char* kSettingNames[] = {"words", "syllables", "one-word"};

std::vector<float> to16k(const std::vector<float>& x, std::size_t a, std::size_t b, double sr) {
    std::vector<float> out(static_cast<std::size_t>(0.3 * 16000), 0.0f);   // 0.3 s lead-in
    const double ratio = sr / 16000.0;
    for (double pos = static_cast<double>(a); pos < static_cast<double>(b) - 1; pos += ratio) {
        const auto i = static_cast<std::size_t>(pos);
        const float f = static_cast<float>(pos - static_cast<double>(i));
        out.push_back(x[i] * (1.0f - f) + x[i + 1] * f);
    }
    out.insert(out.end(), static_cast<std::size_t>(0.3 * 16000), 0.0f);
    if (out.size() < static_cast<std::size_t>(1.2 * 16000)) out.resize(static_cast<std::size_t>(1.2 * 16000), 0.0f);   // whisper needs >= 1 s
    return out;
}

void writeWav(const juce::File& f, const std::vector<float>& x, std::size_t a, std::size_t b, double sr) {
    f.deleteFile();
    auto stream = std::make_unique<juce::FileOutputStream>(f);
    if (!stream->openedOk()) return;
    std::unique_ptr<juce::OutputStream> out = std::move(stream);
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor(out, juce::AudioFormatWriterOptions{}
                                          .withSampleRate(sr).withNumChannels(1).withBitsPerSample(16));
    if (!w) return;
    const float* ch[] = { x.data() + a };
    w->writeFromFloatArrays(ch, 1, static_cast<int>(b - a));
}
// Simulated tap on the first component titled `title` (e.g. "Volume").
void tapComponentTitled(juce::Component& root, const juce::String& title,
                        juce::ModifierKeys mods = {}) {
    std::function<juce::Component*(juce::Component&)> find = [&](juce::Component& c) -> juce::Component* {
        if (c.getTitle() == title) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find(*k)) return f;
        return nullptr;
    };
    auto* c = find(root);
    if (c == nullptr) return;
    const juce::Point<float> pos(c->getWidth() * 0.5f, c->getHeight() * 0.5f);
    const auto now = juce::Time::getCurrentTime();
    juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), pos, mods,
                       juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                       juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                       juce::MouseInputSource::defaultTiltY, c, c, now, pos, now, 1, false);
    c->mouseDown(e);
}
} // namespace

TalkDemo::TalkDemo(PluginProcessor& p, juce::Component& window, juce::File outDir,
                   std::function<void()> onFinished)
    : p_(p), window_(window), out_(std::move(outDir)), onFinished_(std::move(onFinished)) {
    out_.createDirectory();
    auto& prefs = p_.appPreferences();
    savedSyl_ = prefs.talkSyllables();
    savedOneWord_ = prefs.talkOneWordAtATime();
    savedPiper_ = prefs.talkUsePiper();
    savedMuted_ = p_.isOutputMuted();
    savedVolumeDb_ = p_.outputVolumeDb();
    savedScene_ = p_.activeSceneId();
    const bool quick = juce::SystemStats::getEnvironmentVariable("GUITAR_SPEAK_TALK_DEMO_QUICK", {}).isNotEmpty();
    for (int setting = 0; setting < (quick ? 1 : 3); ++setting)
        for (const char* s : kSentences) {
            runs_.push_back({s, setting});
            if (quick) break;
        }
    report_ = juce::var(juce::Array<juce::var>());
    startTimer(100);
}

TalkDemo::~TalkDemo() { stopTimer(); }

void TalkDemo::applySetting(int setting) {
    auto& prefs = p_.appPreferences();
    prefs.setTalkUsePiper(false);
    prefs.setTalkSyllables(setting == 1);
    prefs.setTalkOneWordAtATime(setting == 2);
}

void TalkDemo::snapshot(const juce::String& name) {
    const auto img = window_.createComponentSnapshot(window_.getLocalBounds(), true, 2.0f);
    juce::PNGImageFormat png;
    const auto f = out_.getChildFile(name + ".png");
    f.deleteFile();
    if (auto os = f.createOutputStream()) png.writeImageToStream(img, *os);
}

void TalkDemo::reportSlices() {
    auto clip = p_.lastV1Clip();
    auto* obj = new juce::DynamicObject();
    obj->setProperty("text", text_);
    obj->setProperty("setting", kSettingNames[runs_[run_].setting]);
    obj->setProperty("slicing", juce::String(p_.lastTalkSlicing()));
    juce::Array<juce::var> slices;
    if (clip) {
        static std::unique_ptr<ai::WhisperTranscriber> whisper;
        if (!whisper) whisper = std::make_unique<ai::WhisperTranscriber>(juce::File(AssetLocator::whisperModelPath()));
        const auto dir = out_.getChildFile(tag_);
        dir.createDirectory();
        for (std::size_t i = 0; i < clip->words.size(); ++i) {
            const auto& w = clip->words[i];
            writeWav(dir.getChildFile(juce::String(i).paddedLeft('0', 2) + "_" + juce::File::createLegalFileName(juce::String(w.word)) + ".wav"),
                     clip->samples, w.startSample, w.endSample, clip->sampleRate);
            const auto heard = whisper->transcribe(to16k(clip->samples, w.startSample, w.endSample, clip->sampleRate));
            auto* s = new juce::DynamicObject();
            s->setProperty("label", juce::String(w.word));
            s->setProperty("ms", juce::roundToInt(1000.0 * static_cast<double>(w.endSample - w.startSample) / clip->sampleRate));
            s->setProperty("startMs", juce::roundToInt(1000.0 * static_cast<double>(w.startSample) / clip->sampleRate));
            s->setProperty("whisper", juce::String(heard.text).trim());
            slices.add(juce::var(s));
        }
        writeWav(dir.getChildFile("all.wav"), clip->samples, 0, clip->samples.size(), clip->sampleRate);
    }
    obj->setProperty("slices", slices);
    obj->setProperty("plucks", juce::Array<juce::var>());
    runReport_ = juce::var(obj);
}

void TalkDemo::timerCallback() {
    const auto now = juce::Time::currentTimeMillis();
    const auto elapsed = now - stepStart_;
    auto go = [&](Step s) { step_ = s; stepStart_ = now; };

    switch (step_) {
        case Step::Start:
            p_.setOutputMuted(false);
            p_.setOutputVolumeDb(-30.0f);   // quiet: the demo really plays
            p_.setSafetyMuted(false);       // dev check: play even on the speaker (G25a)
            p_.setSceneFromUi(PluginProcessor::kSceneTalk);
            go(Step::WaitScene);
            break;
        case Step::WaitScene:
            if (p_.activeSceneId() == PluginProcessor::kSceneTalk && elapsed > 1500) go(Step::Say);
            else if (elapsed > 10000) { finish(); }
            break;
        case Step::Say: {
            const auto& r = runs_[run_];
            applySetting(r.setting);
            text_ = r.text;
            tag_ = "s" + juce::String(static_cast<int>(run_ % 3) + 1) + "_" + kSettingNames[r.setting];
            p_.enqueueSayText(r.text);
            go(Step::WaitInstall);
            break;
        }
        case Step::WaitInstall: {
            const int res = p_.tryInstallSayText(runs_[run_].text);
            if (res == 0 && elapsed < 20000) break;
            if (res != 1) {
                auto* obj = new juce::DynamicObject();
                obj->setProperty("text", text_);
                obj->setProperty("setting", kSettingNames[runs_[run_].setting]);
                obj->setProperty("error", res == 0 ? "timed out" : "install failed");
                runReport_ = juce::var(obj);
                go(Step::Next);
                break;
            }
            reportSlices();
            go(Step::Settle);
            break;
        }
        case Step::Settle:
            // Let the player pick the clip up, then screenshot the ready state.
            if (elapsed < 400) break;
            snapshot(tag_ + "_0_ready");
            lastNext_ = p_.graph().noteSteppedPlayer().nextSegmentIndex();
            pluck_ = 0;
            // Pluck through every phrase in the words setting; the others just
            // show their slices.
            go(runs_[run_].setting == 0 ? Step::Pluck : Step::Next);
            break;
        case Step::Pluck: {
            auto clip = p_.lastV1Clip();
            if (!clip || pluck_ >= static_cast<int>(clip->words.size())) { go(Step::Next); break; }
            p_.requestReplay();
            midShot_ = false;
            inMax_ = outMax_ = 0.0f;
            go(Step::WaitPluck);
            break;
        }
        case Step::WaitPluck: {
            const auto& player = p_.graph().noteSteppedPlayer();
            const int next = player.nextSegmentIndex();
            inMax_ = std::max(inMax_, p_.getInputPeak());
            outMax_ = std::max(outMax_, p_.getOutputPeak());
            // Mid-word screenshot: the slice is sounding and half-filled.
            if (!midShot_ && player.soundingSegmentIndex() >= 0 && elapsed > 150) {
                snapshot(tag_ + "_" + juce::String(pluck_ + 1) + "_playing");
                midShot_ = true;
            }
            if (next == lastNext_ && elapsed < 6000) break;
            // Something played: wait for that slice to finish, then record.
            if (elapsed < 1800) break;   // the replayed pluck is ~1.5 s; let it ring out
            ++pluck_;
            const int played = player.currentWordIndex();
            auto clip = p_.lastV1Clip();
            auto* pk = new juce::DynamicObject();
            pk->setProperty("pluck", pluck_);
            pk->setProperty("playedIndex", played);
            pk->setProperty("playedLabel", clip && played >= 0 && played < static_cast<int>(clip->words.size())
                                               ? juce::String(clip->words[static_cast<std::size_t>(played)].word) : juce::String());
            pk->setProperty("nextIndex", next);
            pk->setProperty("inPeakDb", juce::Decibels::gainToDecibels(inMax_, -120.0f));
            pk->setProperty("outPeakDb", juce::Decibels::gainToDecibels(outMax_, -120.0f));
            pk->setProperty("advancedBy", lastNext_ < 0 ? 0 : (next < 0 ? static_cast<int>(clip ? clip->words.size() : 0) : next) - lastNext_);
            if (auto* arr = runReport_["plucks"].getArray()) arr->add(juce::var(pk));
            snapshot(tag_ + "_" + juce::String(pluck_) + "_pluck");
            lastNext_ = next;
            go(next < 0 ? Step::EndPluck : Step::Pluck);
            break;
        }
        case Step::EndPluck:
            // One more pluck after the last word: the guitar should come through.
            if (elapsed < 600) break;
            snapshot(tag_ + "_end");
            p_.requestReplay();
            inMax_ = outMax_ = 0.0f;
            go(Step::WaitEndPluck);
            break;
        case Step::WaitEndPluck: {
            inMax_ = std::max(inMax_, p_.getInputPeak());
            outMax_ = std::max(outMax_, p_.getOutputPeak());
            if (elapsed < 2500) break;
            auto* e = new juce::DynamicObject();
            e->setProperty("phraseFinished", p_.graph().noteSteppedPlayer().phraseFinished());
            e->setProperty("inPeakDb", juce::Decibels::gainToDecibels(inMax_, -120.0f));
            e->setProperty("outPeakDb", juce::Decibels::gainToDecibels(outMax_, -120.0f));
            if (auto* o = runReport_.getDynamicObject()) o->setProperty("afterEnd", juce::var(e));
            snapshot(tag_ + "_end_pluck");
            go(Step::Next);
            break;
        }
        case Step::Next:
            if (auto* arr = report_.getArray()) arr->add(runReport_);
            runReport_ = juce::var();
            if (++run_ >= runs_.size()) { go(Step::BypassOn); break; }
            go(Step::Say);
            break;
        case Step::BypassOn:
            // Fresh phrase, Bypass on, one pluck: the raw guitar should come
            // out (at the same level as the dry guitar after a phrase ends).
            if (lastNext_ != -3) { p_.rewindSpoken(); lastNext_ = -3; stepStart_ = now; break; }
            if (elapsed < 800) break;
            p_.setBypassed(true);
            midShot_ = false;
            bypassReport_ = juce::var(new juce::DynamicObject());
            bypassReport_.getDynamicObject()->setProperty("nextBefore", p_.graph().noteSteppedPlayer().nextSegmentIndex());
            p_.requestReplay();
            inMax_ = outMax_ = 0.0f;
            go(Step::WaitBypassOn);
            break;
        case Step::WaitBypassOn:
            outMax_ = std::max(outMax_, p_.getOutputPeak());
            if (!midShot_ && elapsed > 250) { snapshot("bypass_on"); midShot_ = true; }
            if (elapsed < 2500) break;
            midShot_ = false;
            if (auto* o = bypassReport_.getDynamicObject()) {
                o->setProperty("onOutPeakDb", juce::Decibels::gainToDecibels(outMax_, -120.0f));
                o->setProperty("nextAfterOn", p_.graph().noteSteppedPlayer().nextSegmentIndex());
            }
            p_.setBypassed(false);
            go(Step::BypassOff);
            break;
        case Step::BypassOff:
            if (elapsed < 400) break;
            p_.requestReplay();
            inMax_ = outMax_ = 0.0f;
            go(Step::WaitBypassOff);
            break;
        case Step::WaitBypassOff:
            outMax_ = std::max(outMax_, p_.getOutputPeak());
            if (!midShot_ && elapsed > 250) { snapshot("bypass_off"); midShot_ = true; }
            if (elapsed < 2500) break;
            if (auto* o = bypassReport_.getDynamicObject())
                o->setProperty("offOutPeakDb", juce::Decibels::gainToDecibels(outMax_, -120.0f));
            // Volume drop-down: open it, screenshot, close it.
            tapComponentTitled(window_, "Mute", juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier));   // right-click = volume
            juce::Timer::callAfterDelay(400, [this] {
                snapshot("volume_open");
                tapComponentTitled(window_, "Mute", juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier));
                // The Sounds list: all, a search, the Synth filter.
                std::function<SimpleView*(juce::Component&)> findView = [&](juce::Component& c) -> SimpleView* {
                    if (auto* v = dynamic_cast<SimpleView*>(&c)) return v;
                    for (auto* k : c.getChildren()) if (auto* f = findView(*k)) return f;
                    return nullptr;
                };
                auto* view = findView(window_);
                if (view == nullptr) { finish(); return; }
                view->showSoundsForDemo({}, 0);
                juce::Timer::callAfterDelay(400, [this, view] {
                    snapshot("sounds_all");
                    view->showSoundsForDemo("sci", 0);
                    juce::Timer::callAfterDelay(400, [this, view] {
                        snapshot("sounds_search");
                        view->showSoundsForDemo("xyzzy", 0);
                        juce::Timer::callAfterDelay(400, [this, view] {
                            snapshot("sounds_nomatch");
                            view->showSoundsForDemo({}, 3);
                            juce::Timer::callAfterDelay(400, [this, view] {
                                snapshot("sounds_voices");
                                view->showSoundsForDemo({}, 1);
                                juce::Timer::callAfterDelay(400, [this, view] {
                                    snapshot("sounds_favourites");
                                    view->showSoundsForDemo({}, -1);
                                    tapFavourites(view, 1);
                                });
                            });
                        });
                    });
                });
            });
            step_ = Step::Done;
            break;
        case Step::Done:
            break;
    }
}

// Taps favourite tile i (1, 2, 3, then 0), waits for the switch, screenshots
// and notes which scene is active; then finishes.
void TalkDemo::tapFavourites(SimpleView* view, int i) {
    view->tapFavouriteForDemo(i);
    juce::Timer::callAfterDelay(1500, [this, view, i] {
        const auto name = view->favouriteNameForDemo(i);
        snapshot("fav_" + juce::String(i));
        favLog_ << "tile " << i << " " << name << " -> scene " << p_.activeSceneId() << "\n";
        if (i == 0) {
            out_.getChildFile("favourites.txt").replaceWithText(favLog_);
            finish();
        } else {
            tapFavourites(view, i == 3 ? 0 : i + 1);
        }
    });
}

void TalkDemo::finish() {
    step_ = Step::Done;
    stopTimer();
    p_.setBypassed(false);
    if (bypassReport_.isObject()) {
        auto* all = new juce::DynamicObject();
        all->setProperty("runs", report_);
        all->setProperty("bypass", bypassReport_);
        out_.getChildFile("report.json").replaceWithText(juce::JSON::toString(juce::var(all), false));
    } else {
        out_.getChildFile("report.json").replaceWithText(juce::JSON::toString(report_, false));
    }

    // Plain-text summary: does each slice equal its word?
    juce::String txt;
    std::map<juce::String, std::pair<int, int>> counts;   // setting -> (heard as labelled, slices)
    if (auto* arr = report_.getArray())
        for (const auto& r : *arr) {
            txt << "[" << r["setting"].toString() << "] " << r["text"].toString() << "\n  slicing: "
                << r["slicing"].toString() << r["error"].toString() << "\n";
            if (auto* sl = r["slices"].getArray())
                for (const auto& s : *sl) {
                    const auto label = s["label"].toString();
                    const auto heard = s["whisper"].toString();
                    // Whisper tends to add words ("This is..." for "this"),
                    // so compare the label with the FIRST word it heard.
                    const auto first = heard.upToFirstOccurrenceOf(" ", false, false);
                    auto norm = [](const juce::String& x) {
                        auto n = audio::EngineAligner::normalise(x.toStdString());
                        return n == "okay" ? std::string("ok") : n;
                    };
                    const bool same = norm(label) == norm(first);
                    auto& c = counts[r["setting"].toString()];
                    ++c.second; if (same) ++c.first;
                    txt << "    " << (same ? "ok   " : "     ") << label.paddedRight(' ', 12)
                        << juce::String(static_cast<int>(s["ms"])).paddedLeft(' ', 5) << " ms   heard: " << heard << "\n";
                }
            if (auto* pl = r["plucks"].getArray()) {
                txt << "  plucks:";
                for (const auto& k : *pl) txt << " " << k["playedLabel"].toString()
                                              << (static_cast<int>(k["advancedBy"]) == 1 ? "" : "(+" + k["advancedBy"].toString() + ")");
                txt << "\n";
                if (auto* pl2 = r["plucks"].getArray(); pl2 && !pl2->isEmpty()) {
                    txt << "  output peak per pluck (dB):";
                    for (const auto& k : *pl2) txt << " " << juce::String(static_cast<double>(k["outPeakDb"]), 1);
                    txt << "\n";
                }
            }
            if (r["afterEnd"].isObject())
                txt << "  pluck after the end: phraseFinished=" << r["afterEnd"]["phraseFinished"].toString()
                    << " in " << juce::String(static_cast<double>(r["afterEnd"]["inPeakDb"]), 1) << " dB, out "
                    << juce::String(static_cast<double>(r["afterEnd"]["outPeakDb"]), 1) << " dB\n";
        }
    txt << "\nwhisper's first word equals the slice label:\n";
    for (const auto& [setting, c] : counts)
        txt << "  " << setting.paddedRight(' ', 10) << c.first << " of " << c.second << " slices\n";
    if (bypassReport_.isObject())
        txt << "\nbypass: pluck with Bypass on -> out "
            << juce::String(static_cast<double>(bypassReport_["onOutPeakDb"]), 1) << " dB (next slice "
            << bypassReport_["nextBefore"].toString() << " -> " << bypassReport_["nextAfterOn"].toString()
            << "); Bypass off -> out " << juce::String(static_cast<double>(bypassReport_["offOutPeakDb"]), 1) << " dB\n";
    out_.getChildFile("report.txt").replaceWithText(txt);

    auto& prefs = p_.appPreferences();
    prefs.setTalkSyllables(savedSyl_);
    prefs.setTalkOneWordAtATime(savedOneWord_);
    prefs.setTalkUsePiper(savedPiper_);
    p_.setOutputVolumeDb(savedVolumeDb_);
    p_.setOutputMuted(savedMuted_);
    p_.setSceneFromUi(savedScene_);
    if (onFinished_) onFinished_();
}

} // namespace guitar_dsp::app
