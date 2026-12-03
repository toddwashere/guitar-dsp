#pragma once

#include <algorithm>

// One knob for how often the plugin's on-screen meters and readouts redraw.
// The Mac keeps its rates; on iPhone they're capped (redraws were most of the
// idle CPU in the standalone app, and battery matters more than smoothness there).
namespace gspeak::ui {
#if defined(GUITAR_DSP_IOS) || JUCE_IOS
constexpr int kMaxRefreshHz = 15;
#else
constexpr int kMaxRefreshHz = 60;
#endif
constexpr int refreshHz(int desktopHz) { return std::min(desktopHz, kMaxRefreshHz); }
}  // namespace gspeak::ui
