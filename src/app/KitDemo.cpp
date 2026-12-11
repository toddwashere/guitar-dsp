#include "KitDemo.h"

#include "PackStore.h"
#include "PluginProcessor.h"
#include "SimpleView.h"

namespace guitar_dsp::app {
namespace {
template <typename T>
T* findChild(juce::Component& root) {
    if (auto* t = dynamic_cast<T*>(&root)) return t;
    for (auto* k : root.getChildren()) if (auto* f = findChild<T>(*k)) return f;
    return nullptr;
}
juce::Component* findTitled(juce::Component& root, const juce::String& title) {
    if (root.getTitle() == title && root.isShowing()) return &root;
    for (auto* k : root.getChildren()) if (auto* f = findTitled(*k, title)) return f;
    return nullptr;
}
} // namespace

KitDemo::KitDemo(PluginProcessor& p, juce::Component& window, juce::File outDir, std::function<void()> onFinished)
    : p_(p), window_(window), out_(std::move(outDir)), onFinished_(std::move(onFinished)) {
    out_.createDirectory();
    savedMuted_ = p_.isOutputMuted();
    savedVolumeDb_ = p_.outputVolumeDb();
    p_.setOutputMuted(false);
    p_.setOutputVolumeDb(-30.0f);   // quiet: this plays through the speakers
    p_.setSafetyMuted(false);       // dev check: play even on the speaker (G25a)
    startTimer(100);
}

KitDemo::~KitDemo() { stopTimer(); }

void KitDemo::snapshot(const juce::String& name) {
    const auto img = window_.createComponentSnapshot(window_.getLocalBounds(), true, 2.0f);
    juce::PNGImageFormat png;
    const auto f = out_.getChildFile(name + ".png");
    f.deleteFile();
    if (auto os = f.createOutputStream()) png.writeImageToStream(img, *os);
}

void KitDemo::log(const juce::String& line) { report_ << line << "\n"; }

void KitDemo::timerCallback() {
    auto* view = findChild<SimpleView>(window_);
    if (view == nullptr) { if (++ticks_ > 50) { log("FAIL no SimpleView"); step_ = 99; } else return; }
    ++ticks_;
    switch (step_) {
        case 0: {   // what the Sounds list holds; every preview decodes
            int kits = 0, withPreview = 0, decoded = 0, drums = 0;
            juce::StringArray bad;
            for (const auto& e : view->soundsForDemo()) {
                if (e.previewFile == juce::File()) continue;
                ++withPreview;
                if (auto meta = PackStore::read(e.previewFile, false)) {
                    ++kits;
                    if (meta->kitType() == "drums") ++drums;
                    auto bytes = PackStore::readPreview(e.previewFile);
                    auto pcm = bytes ? PackStore::decodePreview(*bytes, 48000.0) : nullptr;
                    const double secs = pcm ? static_cast<double>(pcm->size()) / 48000.0 : 0.0;
                    if (pcm != nullptr && std::abs(secs - meta->previewSeconds) < 0.5) ++decoded; else bad.add(e.name);
                }
            }
            log("kits with a preview in the Sounds list: " + juce::String(withPreview) + " (drum kits " + juce::String(drums) + ")");
            log("previews decoded at 48 kHz with the right length: " + juce::String(decoded) + " / " + juce::String(kits)
                + (bad.isEmpty() ? juce::String() : "  FAILED: " + bad.joinIntoString(", ")));
            view->showSoundsForDemo({}, 0);
            step_ = 1; ticks_ = 0;
            break;
        }
        case 1: if (ticks_ > 5) { snapshot("v2_sounds_all"); view->showSoundsForDemo("flute", 0); step_ = 2; ticks_ = 0; } break;
        case 2: if (ticks_ > 5) { snapshot("v2_sounds_flute"); view->showSoundsForDemo("drums", 0); step_ = 3; ticks_ = 0; } break;
        case 3: if (ticks_ > 5) {
            snapshot("v2_sounds_drums");
            view->showSoundsForDemo({}, 2);   // the Instruments chip (most kits are instruments)
            step_ = 31; ticks_ = 0;
        } break;
        case 31: if (ticks_ > 5) {
            snapshot("v2_sounds_instruments");
            view->showSoundsForDemo("acoustic studio", 0);
            step_ = 4; ticks_ = 0;
        } break;
        case 4: if (ticks_ > 5) {   // tap ▶︎ on Acoustic Studio Kit
            if (auto* b = dynamic_cast<juce::Button*>(findTitled(window_, "Play preview of Acoustic Studio Kit"))) {
                b->triggerClick();
                log("tapped: Play preview of Acoustic Studio Kit");
            } else log("FAIL no preview button for Acoustic Studio Kit");
            peak_ = 0.0f; sawPlaying_ = false;
            step_ = 5; ticks_ = 0;
        } break;
        case 5:
            peak_ = std::max(peak_, p_.getOutputPeak());
            sawPlaying_ = sawPlaying_ || p_.kitPreviewPlaying();
            if (ticks_ == 15) snapshot("v2_preview_playing");
            if (ticks_ > 25) {
                log("preview playing: " + juce::String(sawPlaying_ ? "yes" : "NO") + ", output peak "
                    + juce::String(juce::Decibels::gainToDecibels(peak_), 1) + " dBFS (volume -30 dB)");
                log("stop button shown: " + juce::String(findTitled(window_, "Stop preview of Acoustic Studio Kit") ? "yes" : "NO"));
                view->showSoundsForDemo({}, -1);   // close the list
                step_ = 6; ticks_ = 0;
            }
            break;
        case 6: if (ticks_ > 3) {
            log("after closing the Sounds list, still playing: " + juce::String(p_.kitPreviewPlaying() ? "YES (bug)" : "no"));
            step_ = 7; ticks_ = 0;
            view->showSoundsForDemo("flute", 0);
        } break;
        case 7: if (ticks_ > 5) {   // muted: no preview starts
            p_.setOutputMuted(true);
            if (auto* b = dynamic_cast<juce::Button*>(findTitled(window_, "Play preview of Flute"))) b->triggerClick();
            step_ = 8; ticks_ = 0;
        } break;
        case 8: if (ticks_ > 8) {
            log("muted, tapped Flute's preview, playing: " + juce::String(p_.kitPreviewPlaying() ? "YES (bug)" : "no"));
            p_.setOutputMuted(false);
            view->showSoundsForDemo({}, -1);
            step_ = 9; ticks_ = 0;
        } break;
        case 9: if (ticks_ > 3) {
            snapshot("v2_main");
            for (const auto& e : view->soundsForDemo()) if (e.current) restoreKey_ = e.key;
            step_ = 10; ticks_ = 0;
        } break;
        // The main screen with a kit: drums, an instrument, sound effects.
        case 10: case 12: case 14: case 16:
            if (ticks_ > 3) {
                static const char* names[] = {"Acoustic Studio Kit", "Flute", "Cartoon Foley"};
                const int k = (step_ - 10) / 2;
                if (k > 0) snapshot(juce::String("v2_kit_") + juce::String(k - 1));
                if (k < 3) {
                    for (const auto& e : view->soundsForDemo()) if (e.name == names[k] && e.pick) { e.pick(); break; }
                    step_ = step_ + 1; ticks_ = 0;
                } else {
                    for (const auto& e : view->soundsForDemo()) if (e.key == restoreKey_ && e.pick) { e.pick(); break; }
                    step_ = 99;
                }
            }
            break;
        case 11: case 13: case 15: if (ticks_ > 12) { step_ = step_ + 1; ticks_ = 0; } break;
        default:
            stopTimer();
            p_.setOutputMuted(savedMuted_);
            p_.setOutputVolumeDb(savedVolumeDb_);
            out_.getChildFile("kitdemo.txt").replaceWithText(report_);
            if (onFinished_) onFinished_();
            break;
    }
}

// ---------------------------------------------------------------------------
AiDemo::AiDemo(PluginProcessor& p, juce::Component& window, juce::File outDir, std::function<void()> onFinished)
    : p_(p), window_(window), out_(std::move(outDir)), onFinished_(std::move(onFinished)) {
    out_.createDirectory();
    savedFirst_ = p_.appPreferences().aiFirst();
    savedMuted_ = p_.isOutputMuted();
    p_.setOutputMuted(true);   // the replies get spoken; keep it quiet
    startTimer(100);
}

AiDemo::~AiDemo() { stopTimer(); }

void AiDemo::snapshot(const juce::String& name) {
    const auto img = window_.createComponentSnapshot(window_.getLocalBounds(), true, 2.0f);
    juce::PNGImageFormat png;
    const auto f = out_.getChildFile(name + ".png");
    f.deleteFile();
    if (auto os = f.createOutputStream()) png.writeImageToStream(img, *os);
}

void AiDemo::timerCallback() {
    auto* view = findChild<SimpleView>(window_);
    if (view == nullptr) return;
    ++ticks_;
    using S = ai::ConversationEngine::State;
    auto& eng = p_.conversationEngine();
    static const char* questions[] = {"Hi! Who are you?", "What chord should I play next?",
                                      "Say something fun about guitars.", "Give me a one-line pep talk."};
    auto ask = [&](int k) {
        report_ << "\nQ" << k + 1 << " (" << juce::String(p_.aiChainDescription()) << "): " << questions[k] << "\n";
        view->askForDemo(questions[k]);
        askedAt_ = juce::Time::currentTimeMillis();
    };
    auto done = [&] {   // the answer is in (or an error)
        const auto st = eng.state();
        if (ticks_ < 3) return false;
        if (st == S::Thinking) return juce::Time::currentTimeMillis() - askedAt_ > 90000;
        return true;
    };
    auto lastReply = [&] {
        const auto msgs = p_.conversationBuffer().snapshot();
        return msgs.empty() || msgs.back().role != ai::Message::Role::Assistant ? std::string() : msgs.back().text;
    };
    auto record = [&] {
        const auto secs = static_cast<double>(juce::Time::currentTimeMillis() - askedAt_) / 1000.0;
        if (eng.state() == S::Error) report_ << "  ERROR: " << juce::String(eng.lastError()) << "\n";
        else report_ << "  answered by " << juce::String(eng.lastSource()) << " in " << juce::String(secs, 1)
                     << " s: " << juce::String(eng.state() == S::Thinking ? std::string("(still thinking)") : lastReply()) << "\n";
    };
    switch (step_) {
        case 0: if (ticks_ > 10) { ask(0); step_ = 1; ticks_ = 0; } break;
        case 1: if (done()) { record(); snapshot("ai_ask_1"); ask(1); step_ = 2; ticks_ = 0; } break;
        case 2: if (done()) {
            record(); snapshot("ai_ask_2");
            // Claude first with no key: must fall back.
            savedKey_ = p_.appPreferences().anthropicApiKey();
            p_.appPreferences().setAnthropicApiKey("");
            p_.appPreferences().setAiFirst("claude");
            p_.applyAiSettings();
            ask(2); step_ = 3; ticks_ = 0;
        } break;
        case 3: if (done()) {
            record();
            p_.appPreferences().setAnthropicApiKey(savedKey_);
            p_.appPreferences().setAiFirst("ollama");
            p_.applyAiSettings();
            ask(3); step_ = 4; ticks_ = 0;
        } break;
        case 4: if (done()) {
            record(); snapshot("ai_ask_ollama");
            p_.appPreferences().setAiFirst(savedFirst_);
            p_.applyAiSettings();
            view->showSettingsForDemo(true);
            step_ = 5; ticks_ = 0;
        } break;
        case 5: if (ticks_ > 8) { snapshot("ai_settings"); view->showSettingsForDemo(false); step_ = 99; } break;
        default:
            stopTimer();
            p_.setOutputMuted(savedMuted_);
            out_.getChildFile("aidemo.txt").replaceWithText(report_);
            if (onFinished_) onFinished_();
            break;
    }
}

} // namespace guitar_dsp::app
