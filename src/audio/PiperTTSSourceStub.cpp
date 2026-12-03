// iOS stand-in for PiperTTSSource (built instead of PiperTTSSource.cpp when
// GUITAR_DSP_IOS is on). Piper runs as a separate program, which iOS doesn't allow;
// on iPhone, speech comes from AppleTTSSource (AVSpeechSynthesizer) and prebaked
// clips. Same interface, so PluginProcessor builds unchanged.
#include "PiperTTSSource.h"

namespace guitar_dsp::audio {

PiperTTSSource::PiperTTSSource(std::string binaryPath, std::string voicePath)
    : binaryPath_(std::move(binaryPath)), voicePath_(std::move(voicePath)) {}

void PiperTTSSource::prepare(double targetSampleRate) { targetSampleRate_ = targetSampleRate; }

TTSClipPtr PiperTTSSource::synthesize(const std::string&) { return nullptr; }

bool PiperTTSSource::isReady() const { return false; }

std::string PiperTTSSource::statusDetail() const { return "Piper isn't available on iPhone"; }

} // namespace guitar_dsp::audio
