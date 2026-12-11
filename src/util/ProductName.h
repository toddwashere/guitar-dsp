#pragma once

namespace guitar_dsp {

// The product name (B03, D26), shown to people and used for every folder on
// disk: Application Support, Logs, caches, recordings, settings. One place,
// so a path can never fall out of step with the name. src/app/CMakeLists.txt
// sets the same name for the app bundle and the plugin.
inline constexpr const char* kProductName = "Guitar Speech";

} // namespace guitar_dsp
