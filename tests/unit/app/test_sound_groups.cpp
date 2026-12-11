#include <catch2/catch_test_macros.hpp>
#include "app/SoundGroups.h"

using namespace guitar_dsp::app;
using G = SoundGroup;

TEST_CASE("SoundGroups: kinds and kit badges map to the three families", "[app][sound_groups]") {
    CHECK(soundGroupOf("Synth", {}, {}) == G::Instruments);
    CHECK(soundGroupOf("Kits", "Instrument", {}) == G::Instruments);
    CHECK(soundGroupOf("Kits", "Drums", {}) == G::Instruments);
    CHECK(soundGroupOf("Kits", "Sounds", {}) == G::Effects);
    CHECK(soundGroupOf("Sing", {}, {}) == G::Voices);
    CHECK(soundGroupOf("Talk", {}, {}) == G::Voices);
    CHECK(soundGroupOf({}, {}, "Talk") == G::Voices);   // Type it / Ask the AI
    CHECK(soundGroupOf({}, {}, {}) == G::None);         // "Open from a file..."
}

TEST_CASE("SoundGroups: next stays in the current family and wraps", "[app][sound_groups]") {
    const std::vector<G> g {G::Voices, G::Instruments, G::Effects, G::Instruments, G::None, G::Instruments};
    CHECK(stepSound(g, 1, +1) == 3);
    CHECK(stepSound(g, 3, +1) == 5);
    CHECK(stepSound(g, 5, +1) == 1);   // wraps, skipping other families
    CHECK(stepSound(g, 1, -1) == 5);
    CHECK(stepSound(g, 0, +1) == -1);  // the only voice: nothing to step to
}

TEST_CASE("SoundGroups: unknown current steps through the fallback family", "[app][sound_groups]") {
    const std::vector<G> g {G::Voices, G::Instruments, G::Effects};
    CHECK(stepSound(g, -1, +1, G::Effects) == 2);
    CHECK(stepSound(g, -1, +1) == 0);
    CHECK(stepSound(g, -1, -1) == 2);
    CHECK(stepSound({}, 0, +1) == -1);
}
