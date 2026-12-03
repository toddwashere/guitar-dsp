// iOS stand-in for WhisperTranscriber (built instead of WhisperTranscriber.cpp when
// GUITAR_DSP_IOS is on). whisper.cpp and its 150 MB model aren't shipped on iPhone;
// speech-to-text there will come from Apple's SpeechAnalyzer (see the mobile design
// doc §5/§6). Same interface, so PluginProcessor builds unchanged.
#include "ai/WhisperTranscriber.h"

namespace guitar_dsp::ai {

WhisperTranscriber::WhisperTranscriber(juce::File modelFile)
    : modelFile_(std::move(modelFile)), modelName_("whisper (not on iPhone)") {}

WhisperTranscriber::~WhisperTranscriber() = default;

TranscriptionResult WhisperTranscriber::transcribe(const std::vector<float>&, CancellationToken*) {
    TranscriptionResult result;
    result.error = "Speech-to-text isn't available in this iPhone build yet.";
    return result;
}

} // namespace guitar_dsp::ai
