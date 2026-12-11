#pragma once

#include <functional>

namespace guitar_dsp::app::mic {

// The Mac's microphone permission (TCC), which also covers audio interfaces.
// Asking happens when CoreAudio first opens an input, and that open blocks
// the main thread until the prompt is answered, so the standalone app asks
// first, asynchronously, and opens audio only once there is an answer.
// On iOS the system handles it; these report Granted.
enum class Access { Granted, Denied, NotAsked };

Access status();

// Shows the system prompt; `done` runs on the message thread with the answer.
void request(std::function<void(bool granted)> done);

} // namespace guitar_dsp::app::mic
