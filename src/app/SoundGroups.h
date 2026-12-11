#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace guitar_dsp::app {

// The three families of sounds a player browses (plan G26):
// Instruments (synth presets, melodic and drum kits), Voices (sung voices,
// talking words, Type it / Ask the AI), Effects (sound-effect kits).
enum class SoundGroup { None, Instruments, Voices, Effects };

// From a Sounds-list row: kind "Sing" / "Talk" / "Synth" / "Kits", the kit
// badge ("Instrument", "Drums", "Sounds"), and tileKind for action rows.
inline SoundGroup soundGroupOf(const juce::String& kind, const juce::String& badge, const juce::String& tileKind) {
    if (kind == "Sing" || kind == "Talk" || (kind.isEmpty() && tileKind == "Talk")) return SoundGroup::Voices;
    if (kind == "Synth") return SoundGroup::Instruments;
    if (kind == "Kits") return badge == "Sounds" ? SoundGroup::Effects : SoundGroup::Instruments;
    return SoundGroup::None;
}

inline juce::String soundGroupName(SoundGroup g) {
    switch (g) {
        case SoundGroup::Instruments: return "Instruments";
        case SoundGroup::Voices:      return "Voices";
        case SoundGroup::Effects:     return "Effects";
        case SoundGroup::None:        break;
    }
    return {};
}

// Next (dir +1) or previous (dir -1) row in the same group as `current`,
// wrapping around. Rows with group None are skipped. If `current` isn't in
// the list, steps through `fallback` (or every grouped row when None).
// Returns -1 when there is nothing to step to.
inline int stepSound(const std::vector<SoundGroup>& groups, int current, int dir,
                     SoundGroup fallback = SoundGroup::None) {
    const int n = static_cast<int>(groups.size());
    if (n == 0 || dir == 0) return -1;
    const bool known = current >= 0 && current < n && groups[static_cast<std::size_t>(current)] != SoundGroup::None;
    const SoundGroup g = known ? groups[static_cast<std::size_t>(current)] : fallback;
    auto matches = [&](int i) {
        const auto gi = groups[static_cast<std::size_t>(i)];
        return gi != SoundGroup::None && (g == SoundGroup::None || gi == g);
    };
    int i = known ? current : (dir > 0 ? -1 : n);
    for (int step = 0; step < n; ++step) {
        i = ((i + dir) % n + n) % n;
        if (matches(i) && (!known || i != current)) return i;
    }
    return -1;
}

}  // namespace guitar_dsp::app
