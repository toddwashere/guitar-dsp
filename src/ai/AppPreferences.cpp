#include "ai/AppPreferences.h"
#include "util/ProductName.h"
#include <cstdlib>

namespace guitar_dsp::ai {

AppPreferences::AppPreferences(juce::File path) : path_(std::move(path)) {
    load();
}

void AppPreferences::load() {
    if (! path_.existsAsFile()) return;
    if (auto parsed = juce::parseXML(path_)) xml_ = *parsed;
}

// Ratings are tester data: another instance (the AU in a DAW next to the
// standalone) may have added some since we loaded. Every save keeps the
// file's ratings, except a save that is itself a rating change, which
// re-reads the file first (setSoundRating) and then writes its own.
void AppPreferences::save(bool ownRatings) const {
    path_.getParentDirectory().createDirectory();
    if (! ownRatings) {
        if (auto disk = juce::parseXML(path_)) {
            if (auto* ours = xml_.getChildByName("ratings")) xml_.removeChildElement(ours, true);
            if (auto* theirs = disk->getChildByName("ratings")) xml_.addChildElement(new juce::XmlElement(*theirs));
        }
    }
    xml_.writeTo(path_);
}

void AppPreferences::reloadRatings() const {
    if (auto disk = juce::parseXML(path_)) {
        if (auto* ours = xml_.getChildByName("ratings")) xml_.removeChildElement(ours, true);
        if (auto* theirs = disk->getChildByName("ratings")) xml_.addChildElement(new juce::XmlElement(*theirs));
    }
}

std::string AppPreferences::anthropicApiKey() const {
    auto stored = xml_.getStringAttribute("anthropic_api_key", "").toStdString();
    if (! stored.empty()) return stored;
    if (const char* env = std::getenv("ANTHROPIC_API_KEY")) return env;
    return "";
}

void AppPreferences::setAnthropicApiKey(std::string k) {
    xml_.setAttribute("anthropic_api_key", juce::String(k));
    save();
}

std::string AppPreferences::ollamaEndpoint() const {
    return xml_.getStringAttribute("ollama_endpoint",
                                   "http://localhost:11434").toStdString();
}

void AppPreferences::setOllamaEndpoint(std::string e) {
    xml_.setAttribute("ollama_endpoint", juce::String(e));
    save();
}

std::string AppPreferences::aiFirst() const {
    const auto v = xml_.getStringAttribute("ai_first", "apple");
    return v == "claude" || v == "ollama" ? v.toStdString() : std::string("apple");
}
void AppPreferences::setAiFirst(std::string v) { xml_.setAttribute("ai_first", juce::String(v)); save(); }
bool AppPreferences::aiUse(const std::string& p) const { return xml_.getBoolAttribute(juce::String("ai_use_" + p), true); }
void AppPreferences::setAiUse(const std::string& p, bool on) { xml_.setAttribute(juce::String("ai_use_" + p), on); save(); }
std::string AppPreferences::claudeModel() const {
    return xml_.getStringAttribute("claude_model", "claude-opus-5-5").toStdString();
}
void AppPreferences::setClaudeModel(std::string m) { xml_.setAttribute("claude_model", juce::String(m)); save(); }
std::string AppPreferences::ollamaModel() const { return xml_.getStringAttribute("ollama_model", "").toStdString(); }
void AppPreferences::setOllamaModel(std::string m) { xml_.setAttribute("ollama_model", juce::String(m)); save(); }
std::vector<std::string> AppPreferences::aiOrder() const {
    std::vector<std::string> out { aiFirst() };   // the first choice is always asked
    for (const char* p : {"apple", "claude", "ollama"})
        if (p != out.front() && aiUse(p)) out.push_back(p);
    return out;
}

bool AppPreferences::cannedFallbackOnLlmError() const {
    return xml_.getBoolAttribute("canned_fallback_on_llm_error", false);
}

void AppPreferences::setCannedFallbackOnLlmError(bool b) {
    xml_.setAttribute("canned_fallback_on_llm_error", b);
    save();
}

bool AppPreferences::midiEnabled() const {
#if JUCE_IOS
    constexpr bool platformDefault = false;
#else
    constexpr bool platformDefault = true;
#endif
    return xml_.getBoolAttribute("midi_enabled", platformDefault);
}

void AppPreferences::setMidiEnabled(bool b) {
    xml_.setAttribute("midi_enabled", b);
    save();
}

bool AppPreferences::simpleUi() const {
    return xml_.getBoolAttribute("simple_ui", true);
}

void AppPreferences::setSimpleUi(bool b) {
    xml_.setAttribute("simple_ui", b);
    save();
}

bool AppPreferences::talkUsePiper() const { return xml_.getBoolAttribute("talk_use_piper", false); }
void AppPreferences::setTalkUsePiper(bool b) { xml_.setAttribute("talk_use_piper", b); save(); }
bool AppPreferences::talkSyllables() const { return xml_.getBoolAttribute("talk_syllables", false); }
void AppPreferences::setTalkSyllables(bool b) { xml_.setAttribute("talk_syllables", b); save(); }
bool AppPreferences::talkOneWordAtATime() const { return xml_.getBoolAttribute("talk_one_word_at_a_time", false); }
void AppPreferences::setTalkOneWordAtATime(bool b) { xml_.setAttribute("talk_one_word_at_a_time", b); save(); }

bool AppPreferences::hasFavouriteSounds() const { return xml_.hasAttribute("favourite_sounds"); }
juce::StringArray AppPreferences::favouriteSounds() const {
    return juce::StringArray::fromTokens(xml_.getStringAttribute("favourite_sounds"), "\n", {});
}
void AppPreferences::setFavouriteSounds(const juce::StringArray& keys) {
    xml_.setAttribute("favourite_sounds", keys.joinIntoString("\n")); save();
}
std::vector<AppPreferences::SoundRating> AppPreferences::soundRatings() const {
    reloadRatings();
    std::vector<SoundRating> out;
    if (auto* list = xml_.getChildByName("ratings"))
        for (auto* r : list->getChildWithTagNameIterator("rating"))
            out.push_back({r->getStringAttribute("key"), r->getStringAttribute("name"), r->getStringAttribute("kind"),
                           r->getStringAttribute("note"), r->getStringAttribute("at"),
                           juce::jlimit(0, 5, r->getIntAttribute("stars"))});
    return out;
}
AppPreferences::SoundRating AppPreferences::soundRating(const juce::String& key) const {
    for (auto& r : soundRatings()) if (r.key == key) return r;
    return {key, {}, {}, {}, {}, 0};
}
void AppPreferences::setSoundRating(SoundRating r) {
    if (r.key.isEmpty()) return;
    reloadRatings();
    auto* list = xml_.getChildByName("ratings");
    if (list == nullptr) list = xml_.createNewChildElement("ratings");
    juce::XmlElement* el = nullptr;
    for (auto* c : list->getChildWithTagNameIterator("rating"))
        if (c->getStringAttribute("key") == r.key) { el = c; break; }
    r.stars = juce::jlimit(0, 5, r.stars);
    if (r.stars == 0 && r.note.trim().isEmpty()) {
        if (el != nullptr) list->removeChildElement(el, true);
    } else {
        if (el == nullptr) el = list->createNewChildElement("rating");
        el->setAttribute("key", r.key);
        el->setAttribute("name", r.name);
        el->setAttribute("kind", r.kind);
        el->setAttribute("stars", r.stars);
        el->setAttribute("note", r.note.trim());
        el->setAttribute("at", juce::Time::getCurrentTime().toISO8601(true));
    }
    save(true);
}
juce::String AppPreferences::installId() {
    if (! xml_.hasAttribute("install_id")) { xml_.setAttribute("install_id", juce::Uuid().toDashedString()); save(); }
    return xml_.getStringAttribute("install_id");
}
bool AppPreferences::welcomeSeen() const {
    return xml_.getBoolAttribute("welcome_seen", false);
}
void AppPreferences::setWelcomeSeen(bool b) {
    xml_.setAttribute("welcome_seen", b);
    save();
}
bool AppPreferences::keepScreenOn() const {
    return xml_.getBoolAttribute("keep_screen_on", true);
}
void AppPreferences::setKeepScreenOn(bool b) {
    xml_.setAttribute("keep_screen_on", b);
    save();
}

bool AppPreferences::adaptiveTrigger() const {
    return xml_.getBoolAttribute("adaptive_trigger", false);
}
void AppPreferences::setAdaptiveTrigger(bool b) {
    xml_.setAttribute("adaptive_trigger", b);
    save();
}

bool AppPreferences::feedbackAutoMute() const {
    return xml_.getBoolAttribute("feedback_auto_mute", true);
}
void AppPreferences::setFeedbackAutoMute(bool b) {
    xml_.setAttribute("feedback_auto_mute", b);
    save();
}
juce::StringArray AppPreferences::bluetoothNoteSeen() const {
    return juce::StringArray::fromTokens(xml_.getStringAttribute("bluetooth_note_seen"), "\n", {});
}
void AppPreferences::setBluetoothNoteSeen(const juce::StringArray& ids) {
    xml_.setAttribute("bluetooth_note_seen", ids.joinIntoString("\n"));
    save();
}

juce::StringArray AppPreferences::recentSounds() const {
    return juce::StringArray::fromTokens(xml_.getStringAttribute("recent_sounds"), "\n", {});
}
void AppPreferences::noteRecentSound(const juce::String& key) {
    if (key.isEmpty()) return;
    auto r = recentSounds();
    r.removeString(key);
    r.insert(0, key);
    while (r.size() > 5) r.remove(r.size() - 1);
    xml_.setAttribute("recent_sounds", r.joinIntoString("\n")); save();
}

juce::File AppPreferences::defaultPath() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
             .getChildFile("Todd B Fisher").getChildFile(guitar_dsp::kProductName).getChildFile("settings.xml");
}

} // namespace guitar_dsp::ai
