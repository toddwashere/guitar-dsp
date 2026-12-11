#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace guitar_dsp::app {

// Kit files the system asked us to open (design doc D23.2, Stage 0):
//  - Mac: double-click / "Open With" on a .gspeak (the standalone app's
//    anotherInstanceStarted, see StandaloneApp.cpp)
//  - iPhone: "Open in Guitar Speech" from AirDrop, Messages, Mail or Files.
//    iOS copies the file into Documents/Inbox before opening the app.
//  - drag-and-drop onto the plugin window (any platform, any host)
// The screen picks them up on its timer and imports them.
// Message thread only.
class KitInbox {
public:
    static bool isKitFile(const juce::File& f);   // .gspeak or .sfz

    static void post(const juce::File& f);
    // The command line the OS passes when opening documents: one or more
    // paths, quoted when they contain spaces.
    static void postFromCommandLine(const juce::String& commandLine);

    // Everything waiting, oldest first. On iPhone this also collects files
    // iOS dropped into Documents/Inbox (at most once a second).
    static std::vector<juce::File> takeAll();

    // Deletes the file if it's an Inbox copy (iOS); leaves other files alone.
    static void doneWith(const juce::File& f);

    static juce::File inboxFolder();   // iOS: Documents/Inbox; elsewhere: none
};

} // namespace guitar_dsp::app
