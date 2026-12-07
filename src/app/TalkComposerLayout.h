#pragma once

#include <juce_graphics/juce_graphics.h>

namespace guitar_dsp::app {

struct TalkComposerLayout {
    juce::Rectangle<int> tabs, editor, actions, status;
};

inline TalkComposerLayout layoutTalkComposer(juce::Rectangle<int> area, bool ask, bool typing) {
    TalkComposerLayout layout;
    const bool showStatus = ask && !typing;
    const int statusHeight = showStatus ? 40 : 0;
    // On a short screen, keep the editor and submit button usable before adding tabs.
    if (!typing && area.getHeight() >= 144) {
        layout.tabs = area.removeFromTop(36);
        area.removeFromTop(8);
    }
    const int reserved = 8 + 44 + statusHeight;
    layout.editor = area.removeFromTop(juce::jlimit(0, 96, area.getHeight() - reserved));
    area.removeFromTop(8);
    layout.actions = area.removeFromTop(44);
    if (showStatus) {
        area.removeFromTop(6);
        layout.status = area.removeFromTop(34);
    }
    return layout;
}

} // namespace guitar_dsp::app
