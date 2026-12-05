cmake_minimum_required(VERSION 3.22)

# iPhone: only an optimised-with-symbols configuration. Xcode's Debug config runs
# JUCE at -O0 (5-10x slower audio code; ~200% CPU at idle on the phone) and stops
# on every JUCE assertion; RelWithDebInfo is -O2 -g with assertions off, still
# debuggable. Must be set before project().
# Same on the Mac when building from Xcode: the Debug standalone ran at ~100%
# CPU and broke the audio up (choppy, "underwater", late).
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_GENERATOR STREQUAL "Xcode")
    set(CMAKE_CONFIGURATION_TYPES "RelWithDebInfo" CACHE STRING "" FORCE)
endif()
project(guitar_dsp VERSION 0.1.0 LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# iPhone build: cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS (see apps/ios/README.md,
# "Plugin on iPhone"). Builds the plugin as an AUv3 inside a small iOS app; the
# Mac-only pieces (Piper, whisper.cpp, ONNX/RAVE) are swapped for stand-ins.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(GUITAR_DSP_IOS ON)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "27.0" CACHE STRING "iOS deployment target")
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "iOS architectures")
    set(GUITAR_DSP_AUTO_FETCH_ASSETS OFF CACHE BOOL "" FORCE)
    add_compile_definitions(GUITAR_DSP_IOS=1)
else()
    set(GUITAR_DSP_IOS OFF)
    # macOS deployment target — must support AVSpeechSynthesizer neural voices
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "macOS deployment target")

    # Build the universal2 binary on macOS for portability
    if(APPLE)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
    endif()
endif()

# Optional sanitizers for debug builds
option(GUITAR_DSP_ASAN "Build with AddressSanitizer" OFF)
option(GUITAR_DSP_UBSAN "Build with UndefinedBehaviorSanitizer" OFF)

if(GUITAR_DSP_ASAN)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()

if(GUITAR_DSP_UBSAN)
    add_compile_options(-fsanitize=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=undefined)
endif()

# Auto-fetch runtime assets that are gitignored (too large to commit).
# Set GUITAR_DSP_AUTO_FETCH_ASSETS=OFF to skip — useful in CI or when assets
# have been mounted from a cache.
option(GUITAR_DSP_AUTO_FETCH_ASSETS
       "Run scripts/fetch_*.sh during configure if required assets are missing" ON)

if(GUITAR_DSP_AUTO_FETCH_ASSETS)
    # Piper TTS binary + en_US-amy-medium voice (~65 MB total). Required for
    # scene 7 (Speaking — Piper word-by-word). The fetched tarball from
    # rhasspy/piper may currently be missing the .dylib runtime libs on macOS;
    # if scene 7 fails to speak, build the missing dylibs from source — see
    # docs/ for instructions.
    if(NOT EXISTS "${CMAKE_SOURCE_DIR}/assets/piper/piper"
       OR NOT EXISTS "${CMAKE_SOURCE_DIR}/assets/piper/voices/en_US-amy-medium.onnx")
        message(STATUS "Piper assets missing — running scripts/fetch_piper.sh")
        execute_process(
            COMMAND "${CMAKE_SOURCE_DIR}/scripts/fetch_piper.sh"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            RESULT_VARIABLE _piper_fetch_rc)
        if(NOT _piper_fetch_rc EQUAL 0)
            message(WARNING "Piper fetch failed (exit ${_piper_fetch_rc}). "
                "Scene 7 (Speaking — Piper) won't work until you run "
                "scripts/fetch_piper.sh manually and resolve the cause.")
        endif()
    endif()

    # Whisper STT model (~150 MB). Required for the conversational-AI feature.
    if(NOT EXISTS "${CMAKE_SOURCE_DIR}/Resources/whisper/ggml-base.en.bin")
        message(STATUS "Whisper model missing — running scripts/fetch_whisper.sh")
        execute_process(
            COMMAND "${CMAKE_SOURCE_DIR}/scripts/fetch_whisper.sh"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            RESULT_VARIABLE _whisper_fetch_rc)
        if(NOT _whisper_fetch_rc EQUAL 0)
            message(WARNING "Whisper fetch failed (exit ${_whisper_fetch_rc}). "
                "Conversational-AI STT won't work until you run "
                "scripts/fetch_whisper.sh manually.")
        endif()
    endif()
endif()

# Set before add_subdirectory(external), which fetches ONNX Runtime only when on.
# RAVE neural voice (scene 5, unfinished) needs ONNX Runtime downloaded at
# configure time. Off by default: the 1.18.0 download link has gone away and the
# scene isn't part of the demo. Turn on with -DGUITAR_DSP_RAVE=ON.
option(GUITAR_DSP_RAVE "Build the RAVE neural voice (scene 5) with ONNX Runtime" OFF)
if(GUITAR_DSP_RAVE AND NOT GUITAR_DSP_IOS)
    set(GUITAR_DSP_USE_ONNX ON)
else()
    set(GUITAR_DSP_USE_ONNX OFF)
endif()

# Pull in FetchContent-managed externals (WORLD, etc.)
add_subdirectory(external)

# Pull in JUCE
add_subdirectory(external/JUCE)

# Pull in Catch2 (tests are Mac/desktop only)
if(NOT GUITAR_DSP_IOS)
add_subdirectory(external/Catch2)
endif()

# Pull in whisper.cpp (STT). Skip its examples + tests + server — we only need the lib.
# Disable native-arch optimisation: we build universal2 (arm64 + x86_64) so -march=native
# would pick the host arch and break the fat binary.
set(WHISPER_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER   OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS      OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE            OFF CACHE BOOL "" FORCE)
# Disable GPU backends — we need CPU transcription only, and the Metal backend
# has narrowing-conversion errors that break compilation with our Clang flags.
set(GGML_METAL             OFF CACHE BOOL "" FORCE)
set(GGML_BLAS              OFF CACHE BOOL "" FORCE)
if(NOT GUITAR_DSP_IOS)   # iPhone: SpeechAnalyzer later; WhisperTranscriberStub.cpp meanwhile
add_subdirectory(external/whisper.cpp)
endif()

# Application source tree
add_subdirectory(src)

if(NOT GUITAR_DSP_IOS)
# Tools (fixture generators, offline test harnesses)
add_subdirectory(tools)

# Test tree. The RAVE/ONNX tests are only included with GUITAR_DSP_RAVE=ON.
enable_testing()
add_subdirectory(tests)
endif()
