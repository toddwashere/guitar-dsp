# Cross-module utilities. Kept minimal — only things every layer can need.
# Currently: the file logger (~/Library/Logs/Guitar Speech/…).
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
    audio/RouteSafety.cpp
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
    ai/FallbackLlmClient.cpp
    ${GUITAR_DSP_WHISPER_SOURCE}
    ai/ConversationEngine.cpp
)

target_include_directories(guitar_dsp_ai PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Apple's on-device model (Apple Intelligence, Foundation Models framework,
# macOS 26 / iOS 26+): ai/AppleLlmBridge.swift built with swiftc into a small
# static library, one slice per architecture. The framework is weak-linked, so
# the app still runs on older systems; the Swift runtime comes from the OS.
if(APPLE)
    set(_gs_swift_src "${CMAKE_CURRENT_SOURCE_DIR}/ai/AppleLlmBridge.swift")
    set(_gs_swift_lib "${CMAKE_CURRENT_BINARY_DIR}/libgs_apple_llm.a")
    set(_gs_min "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    if(NOT _gs_min)
        set(_gs_min 13.0)   # build folders made before the target was set (e.g. build-tests)
    endif()
    if(GUITAR_DSP_IOS)
        set(_gs_sdk iphoneos)
        set(_gs_platform iphoneos)
        set(_gs_targets "arm64-apple-ios${_gs_min}")
    else()
        set(_gs_sdk macosx)
        set(_gs_platform macosx)
        set(_gs_targets "")
        set(_gs_archs ${CMAKE_OSX_ARCHITECTURES})
        if(NOT _gs_archs)
            set(_gs_archs ${CMAKE_SYSTEM_PROCESSOR})
        endif()
        foreach(_a ${_gs_archs})
            list(APPEND _gs_targets "${_a}-apple-macos${_gs_min}")
        endforeach()
    endif()
    execute_process(COMMAND xcrun --sdk ${_gs_sdk} --show-sdk-path OUTPUT_VARIABLE _gs_sdk_path OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND xcrun --sdk ${_gs_sdk} -f swiftc OUTPUT_VARIABLE _gs_swiftc OUTPUT_STRIP_TRAILING_WHITESPACE)
    get_filename_component(_gs_tc "${_gs_swiftc}" DIRECTORY)
    get_filename_component(_gs_tc "${_gs_tc}" DIRECTORY)
    set(_gs_slices "")
    set(_gs_cmds "")
    foreach(_t ${_gs_targets})
        set(_slice "${CMAKE_CURRENT_BINARY_DIR}/libgs_apple_llm_${_t}.a")
        list(APPEND _gs_slices "${_slice}")
        list(APPEND _gs_cmds COMMAND xcrun --sdk ${_gs_sdk} swiftc -parse-as-library -swift-version 5 -O
             -target ${_t} -sdk "${_gs_sdk_path}" -emit-library -static -module-name GSAppleLLM
             -module-cache-path "${CMAKE_CURRENT_BINARY_DIR}/swift-module-cache"
             "${_gs_swift_src}" -o "${_slice}")
    endforeach()
    add_custom_command(OUTPUT "${_gs_swift_lib}"
        ${_gs_cmds}
        COMMAND lipo -create ${_gs_slices} -output "${_gs_swift_lib}"
        DEPENDS "${_gs_swift_src}"
        COMMENT "Building the Apple Intelligence bridge (Swift)"
        VERBATIM)
    add_custom_target(gs_apple_llm_bridge DEPENDS "${_gs_swift_lib}")
    add_dependencies(guitar_dsp_ai gs_apple_llm_bridge)
    target_sources(guitar_dsp_ai PRIVATE ai/AppleLlmClient.cpp)
    target_link_libraries(guitar_dsp_ai PUBLIC "${_gs_swift_lib}")
    target_link_options(guitar_dsp_ai PUBLIC
        "-L${_gs_sdk_path}/usr/lib/swift" "-L${_gs_tc}/lib/swift/${_gs_platform}"
        "-Wl,-weak_framework,FoundationModels")
    target_compile_definitions(guitar_dsp_ai PUBLIC GUITAR_DSP_APPLE_LLM=1)
else()
    target_sources(guitar_dsp_ai PRIVATE ai/AppleLlmClient.cpp)   # stub: "not on this platform"
endif()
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
