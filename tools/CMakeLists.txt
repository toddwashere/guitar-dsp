add_subdirectory(fixtures)

add_executable(shift_test shift_test.cpp)
target_link_libraries(shift_test PRIVATE world)
target_compile_features(shift_test PRIVATE cxx_std_17)

# Speak Kit checks (PackStore + KeyedPlayer). Small console programs; run them
# directly, e.g.  build-tests/tools/kit_check "assets/kits/Drums"/*.gspeak
#   kit_check       loads kits through PackStore::read and prints what the app sees
#   pack_test       settings packs: ids, save/read, unique names, rename, import
#   kit_pack_test   kit packs with audio survive save -> read
#   kit_share_test  untrusted .gspeak files, KitInbox
#   keyed_test      KeyedPlayer note picking and guitar pass-through
function(guitar_dsp_kit_tool name)
    juce_add_console_app(${name} PRODUCT_NAME "${name}")
    target_sources(${name} PRIVATE ${ARGN})
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_compile_definitions(${name} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(${name} PRIVATE guitar_dsp_audio
        juce::juce_core juce::juce_audio_basics juce::juce_audio_formats
        juce::juce_recommended_config_flags)
endfunction()
guitar_dsp_kit_tool(kit_check      kit_check/main.cpp ${CMAKE_SOURCE_DIR}/src/app/PackStore.cpp)
guitar_dsp_kit_tool(pack_test      pack_test/main.cpp ${CMAKE_SOURCE_DIR}/src/app/PackStore.cpp)
guitar_dsp_kit_tool(kit_pack_test  pack_test/kit_test.cpp ${CMAKE_SOURCE_DIR}/src/app/PackStore.cpp)
guitar_dsp_kit_tool(kit_share_test kit_share_test/main.cpp ${CMAKE_SOURCE_DIR}/src/app/PackStore.cpp
                                   ${CMAKE_SOURCE_DIR}/src/app/KitInbox.cpp)
guitar_dsp_kit_tool(keyed_test     keyed_test/main.cpp)
