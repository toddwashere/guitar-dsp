#pragma once

#include <juce_core/juce_core.h>

#include "audio/RouteSafety.h"

namespace guitar_dsp::app {

// Reads where sound goes and where it comes from right now (plan G25a).
// Mac: CoreAudio transport type and data source of the devices JUCE has open,
// found by name (falls back to the system defaults). iPhone: the
// AVAudioSession route; the names are ignored. Message thread only; cheap
// enough to poll a few times a second.
audio::Route readAudioRoute(const juce::String& outputDeviceName,
                            const juce::String& inputDeviceName,
                            bool inputOpen);

}  // namespace guitar_dsp::app
