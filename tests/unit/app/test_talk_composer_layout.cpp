#include <catch2/catch_test_macros.hpp>
#include "app/TalkComposerLayout.h"

using guitar_dsp::app::layoutTalkComposer;

TEST_CASE("Talk composer keeps the editor and actions above a landscape keyboard", "[ui][layout]") {
    const juce::Rectangle<int> available(16, 220, 560, 156);
    for (const bool ask : {false, true}) {
        const auto layout = layoutTalkComposer(available, ask, true);
        CHECK(layout.editor.getHeight() >= 48);
        CHECK(layout.actions.getHeight() == 44);
        CHECK(layout.tabs.getBottom() <= layout.editor.getY());
        CHECK(layout.editor.getBottom() <= layout.actions.getY());
        CHECK(available.contains(layout.actions));
    }
}

TEST_CASE("Talk composer reserves room for AI status at normal height", "[ui][layout]") {
    const auto layout = layoutTalkComposer({16, 220, 350, 232}, true, false);
    CHECK(layout.editor.getHeight() == 96);
    CHECK(layout.actions.getBottom() <= layout.status.getY());
    CHECK(layout.status.getHeight() == 34);
}
