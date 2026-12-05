# Cross-module utilities. Kept minimal — only things every layer can need.
# Currently: the file logger (~/Library/Logs/Guitar Speak/…).
add_library(guitar_dsp_util STATIC
    util/PluginLogger.cpp
)

target_include_directories(guitar_dsp_util PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(guitar_dsp_util PUBLIC cxx_std_20)

target_link_libraries(guitar_dsp_util PUBLIC juce::juce_core)

# iPhone (GUITAR_DSP_IOS): Piper and whisper.cpp can't ship there, so the same
# classes are built from stand-ins that report "not available on iPhone".
if(GUITAR_DSP_IOS)
    set(GUITAR_DSP_PIPER_SOURCE   audio/PiperTTSSourceStub.cpp)
    set(GUITAR_DSP_WHISPER_SOURCE ai/WhisperTranscriberStub.cpp)
    set(GUITAR_DSP_WHISPER_LIB)
else()
    set(GUITAR_DSP_PIPER_SOURCE   audio/PiperTTSSource.cpp)
    set(GUITAR_DSP_WHISPER_SOURCE ai/WhisperTranscriber.cpp)
    set(GUITAR_DSP_WHISPER_LIB    whisper)
endif()

# Audio module library — pure C++, no JUCE dependency.
# Modules added here as they are implemented.
add_library(guitar_dsp_audio STATIC
    audio/InputStage.cpp
    audio/Mixer.cpp
    audio/AudioGraph.cpp
    audio/ChannelVocoder.cpp
    audio/TTSClipPlayer.cpp
    audio/PrebakedTTSSource.cpp
    audio/AppleTTSSource.mm
    ${GUITAR_DSP_PIPER_SOURCE}
    audio/TTSPrewarmer.cpp
    audio/TTSSynthChain.cpp
    audio/Crusher.cpp
    audio/CarouselMod.cpp
    audio/ClipBankPlayer.cpp
    audio/Carousel.cpp
    audio/PitchShifter.cpp
    audio/PitchTrackedCarrier.cpp
    audio/Harmonizer.cpp
    audio/Comb.cpp
    audio/Formant.cpp
    audio/FormantModulator.cpp
    audio/OnsetDetector.cpp
    audio/WordAligner.cpp
    audio/EngineAligner.cpp
    audio/WordClips.cpp
    audio/PerWordSynth.cpp
    audio/NoteSteppedTTSPlayer.cpp
    audio/MicCapture.cpp
    audio/MicScopeBuffer.cpp
    audio/MicShaper.cpp
    audio/GspeakBundle.cpp
    audio/Phoneme.cpp
    audio/PhonemeExtractor.cpp
    audio/Syllabifier.cpp
    audio/PhonemeAlignedClipBuilder.cpp
    audio/V1BoundaryEdits.cpp
    audio/VowelGrainLoop.cpp
    audio/PhonemeSteppedTTSPlayer.cpp
    audio/AudioFileDecoder.cpp
    audio/FormantShifter.cpp
    audio/GrainAnalyser.cpp
    audio/Limiter.cpp
    audio/PrerenderCache.cpp
    audio/SungDirectPath.cpp
    audio/GuitarSynth.cpp
    audio/KeyedPlayer.cpp
    audio/NewNoteDetector.cpp
    audio/RaveSynthesizer.cpp
)

target_include_directories(guitar_dsp_audio PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(guitar_dsp_audio PUBLIC cxx_std_20)

target_link_libraries(guitar_dsp_audio
    PUBLIC
        guitar_dsp_util
        guitar_dsp_ml
        juce::juce_audio_formats
        juce::juce_dsp
    PRIVATE
        world
        "-framework AVFoundation"
        "-framework Foundation"
)

add_library(guitar_dsp_scenes STATIC
    scenes/SceneLibrary.cpp
    scenes/SceneEngine.cpp
)

target_include_directories(guitar_dsp_scenes PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(guitar_dsp_scenes PUBLIC cxx_std_20)

target_link_libraries(guitar_dsp_scenes PUBLIC juce::juce_core)

# AI module — STT, LLM clients, conversation orchestration. Pure C++ + JUCE.
add_library(guitar_dsp_ai STATIC
    ai/ConversationBuffer.cpp
    ai/PersonaRegistry.cpp
    ai/KnowledgeDoc.cpp
    ai/AppPreferences.cpp
    ai/JuceHttpTransport.cpp
    ai/AnthropicClient.cpp
    ai/OllamaClient.cpp
    ${GUITAR_DSP_WHISPER_SOURCE}
    ai/ConversationEngine.cpp
)

target_include_directories(guitar_dsp_ai PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_compile_features(guitar_dsp_ai PUBLIC cxx_std_20)
target_link_libraries(guitar_dsp_ai
    PUBLIC
        juce::juce_core
        juce::juce_events
    PRIVATE
        ${GUITAR_DSP_WHISPER_LIB}
)

add_library(guitar_dsp_midi STATIC
    midi/FCB1010Mapping.cpp
    midi/HostMidiSceneRouter.cpp
    midi/MidiRouter.cpp
)

target_include_directories(guitar_dsp_midi PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(guitar_dsp_midi PUBLIC cxx_std_20)

target_link_libraries(guitar_dsp_midi
    PUBLIC
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_core
        juce::juce_events
)

add_subdirectory(ml)

# Standalone application (declared in Task 5)
# The app target is added by app/CMakeLists.txt when it exists.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt")
    add_subdirectory(app)
endif()
