# gspeak_bake — pre-renders Sung Direct (Scene 12) voice packs offline.
#
# Runs the plugin's own code (GspeakBundle → grain split → WORLD analysis →
# FormantShifter::preRenderGrain → PrerenderCache::write), so the .bake it writes
# is byte-for-byte what the plugin would cache on first activation. Ship the .bake
# next to the .gspeak and the voice is ready instantly (no ~5 min first-load).
#
# Build (from the repo root, macOS or Linux):
#   cmake -S tools/gspeak_bake -B build-bake -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-bake -j
#   build-bake/gspeak_bake_artefacts/Release/gspeak_bake --rate 48000 --out assets/prebake \
#       assets/clips/gspeak/scene11_sung_*.gspeak
cmake_minimum_required(VERSION 3.22)
project(gspeak_bake VERSION 1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "guitar-dsp repo root")
set(JUCE_DIR  "${REPO_ROOT}/external/JUCE" CACHE PATH "JUCE 8.0.4 source")
set(SRC_DIR   "${REPO_ROOT}/src" CACHE PATH "guitar-dsp src/")
set(WORLD_DIR "" CACHE PATH "WORLD source (empty = fetch the pinned v1.0.1)")

add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)

if(WORLD_DIR)
    add_subdirectory(${WORLD_DIR} world EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(world
        GIT_REPOSITORY https://github.com/mmorise/World.git
        GIT_TAG        d625e7608ca23a870018f01e7c562ac683d9847f)  # same pin as external/CMakeLists.txt
    FetchContent_GetProperties(world)
    if(NOT world_POPULATED)
        FetchContent_Populate(world)
        add_subdirectory(${world_SOURCE_DIR} ${world_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
endif()
if(TARGET world)
    target_compile_options(world PRIVATE -w)
endif()

juce_add_console_app(gspeak_bake PRODUCT_NAME "gspeak_bake")
target_sources(gspeak_bake PRIVATE
    main.cpp
    ${SRC_DIR}/audio/GspeakBundle.cpp
    ${SRC_DIR}/audio/PrerenderCache.cpp
    ${SRC_DIR}/audio/FormantShifter.cpp
    ${SRC_DIR}/audio/GrainAnalyser.cpp
    ${SRC_DIR}/audio/Phoneme.cpp
    ${SRC_DIR}/audio/Syllabifier.cpp
    ${SRC_DIR}/util/PluginLogger.cpp)
target_include_directories(gspeak_bake PRIVATE ${SRC_DIR} ${SRC_DIR}/audio ${SRC_DIR}/util)
target_compile_definitions(gspeak_bake PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(gspeak_bake PRIVATE
    juce::juce_core juce::juce_audio_basics juce::juce_audio_formats world
    juce::juce_recommended_config_flags)
find_package(Threads REQUIRED)
target_link_libraries(gspeak_bake PRIVATE Threads::Threads)
