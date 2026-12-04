#include "KitInbox.h"

namespace guitar_dsp::app {

namespace {
std::vector<juce::File>& pending() {
    static std::vector<juce::File> files;
    return files;
}
juce::int64 lastSweepMs = 0;
} // namespace

bool KitInbox::isKitFile(const juce::File& f) {
    return f.hasFileExtension("gspeak") || f.hasFileExtension("sfz");
}

void KitInbox::post(const juce::File& f) {
    if (!isKitFile(f) || !f.existsAsFile()) return;
    for (const auto& p : pending())
        if (p == f) return;
    pending().push_back(f);
}

void KitInbox::postFromCommandLine(const juce::String& commandLine) {
    const auto trimmed = commandLine.trim();
    if (trimmed.isEmpty()) return;
    // A single path with spaces may arrive unquoted; try the whole line first.
    const juce::File whole(trimmed.unquoted());
    if (juce::File::isAbsolutePath(trimmed.unquoted()) && whole.existsAsFile()) { post(whole); return; }
    juce::StringArray parts;
    parts.addTokens(trimmed, " ", "\"");
    for (auto s : parts) {
        s = s.trim().unquoted();
        if (s.isNotEmpty() && juce::File::isAbsolutePath(s)) post(juce::File(s));
    }
}

juce::File KitInbox::inboxFolder() {
#if JUCE_IOS
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Inbox");
#else
    return {};
#endif
}

std::vector<juce::File> KitInbox::takeAll() {
    const auto inbox = inboxFolder();
    const auto now = juce::Time::currentTimeMillis();
    if (inbox != juce::File() && now - lastSweepMs > 1000) {
        lastSweepMs = now;
        if (inbox.isDirectory())
            // .sfz needs its sample folder next to it, which iOS doesn't copy.
            for (const auto& f : inbox.findChildFiles(juce::File::findFiles, false, "*.gspeak"))
                post(f);
    }
    std::vector<juce::File> out;
    out.swap(pending());
    return out;
}

void KitInbox::doneWith(const juce::File& f) {
    const auto inbox = inboxFolder();
    if (inbox != juce::File() && f.isAChildOf(inbox)) f.deleteFile();
}

} // namespace guitar_dsp::app
