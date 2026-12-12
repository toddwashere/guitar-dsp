# Product (display) name — used for the bundle name AND the installed-component
# asset path below, so they can never desync.
set(GUITAR_DSP_PRODUCT_NAME "Guitar Speech")   # same as src/util/ProductName.h

# Mac: Standalone app + AU (Logic). iPhone: the same plugin as an AUv3 inside a
# small iOS app (the JUCE standalone, which also hosts it), so other iOS hosts
# (and the GuitarSpeak SwiftUI app) can load it.
if(GUITAR_DSP_IOS)
    set(GUITAR_DSP_FORMATS AUv3 Standalone)
    set(GUITAR_DSP_BUNDLE_ID com.toddbfisher.guitarspeech)   # D66: the app; its AUv3 gets .auv3 below
    # iOS masks the corners itself, so the icon is a full-bleed square.
    set(GUITAR_DSP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/brand/app-icon/app-icon-ios.png")
    set(GUITAR_DSP_IOS_OPTIONS
        REQUIRES_FULL_SCREEN TRUE
        IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        STATUS_BAR_HIDDEN TRUE
        FILE_SHARING_ENABLED TRUE    # Documents (kits) visible in the Files app
        # Keep playing when the phone locks or the screen turns off (G26):
        # UIBackgroundModes audio, like other guitar-amp apps.
        BACKGROUND_AUDIO_ENABLED TRUE)
else()
    set(GUITAR_DSP_FORMATS Standalone AU)
    set(GUITAR_DSP_BUNDLE_ID com.toddbfisher.guitarspeech)   # D66: the app; the AU gets .component below
    # macOS shape (rounded square, margin, shadow) is baked into the artwork.
    set(GUITAR_DSP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/brand/app-icon/app-icon-macos.png")
    set(GUITAR_DSP_IOS_OPTIONS)
endif()

# .gspeak Speak Kits open with Guitar Speech from Finder / AirDrop / Files (design doc D23.2).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/GSpeakDocumentType.plist" GUITAR_DSP_DOC_PLIST)
if(GUITAR_DSP_IOS)
    # iPhone: copy opened files into Documents/Inbox (KitInbox picks them up).
    # macOS refuses this key, so it's added on iOS only.
    string(REPLACE "<!-- IOS_ONLY_KEYS -->" "<key>LSSupportsOpeningDocumentsInPlace</key><false/>"
           GUITAR_DSP_DOC_PLIST "${GUITAR_DSP_DOC_PLIST}")
endif()

juce_add_plugin(guitar_dsp_app
    PRODUCT_NAME "${GUITAR_DSP_PRODUCT_NAME}"
    COMPANY_NAME "Guitar Speech"   # Logic: Audio Units > Guitar Speech > Guitar Speech
    BUNDLE_ID ${GUITAR_DSP_BUNDLE_ID}
    PLUGIN_MANUFACTURER_CODE TdBF
    PLUGIN_CODE GtSp
    FORMATS ${GUITAR_DSP_FORMATS}
    ICON_BIG "${GUITAR_DSP_ICON}"   # app icon: assets/brand/app-icon/README.md
    ${GUITAR_DSP_IOS_OPTIONS}
    PLIST_TO_MERGE "${GUITAR_DSP_DOC_PLIST}"
    IS_SYNTH FALSE
    # NEEDS_MIDI_INPUT FALSE so JUCE sets AU_MAIN_TYPE to 'aufx' (Effect),
    # which is the type Logic exposes a Side Chain dropdown for. With
    # NEEDS_MIDI_INPUT TRUE we got 'aumf' (Music Effect) — no sidechain UI
    # in Logic, breaking the Scene 4 mic capture path. The FCB1010 still
    # works in both Standalone and AU via the direct CoreMIDI route in
    # MidiRouter (host MIDI delivery via AU was an extra path, not the
    # only path), so dropping the AU MIDI bus costs us nothing operationally.
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE "kAudioUnitType_Effect"
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE
    # macOS TCC privacy declarations. Required since macOS 14+ even though
    # this app never enumerates Bluetooth devices — JUCE's audio_devices
    # module links against the relevant frameworks, and TCC crashes any
    # app on launch that links them without a usage description.
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Guitar Speech listens to your guitar (and, in talk-box mode, your voice) through your audio input."
    BLUETOOTH_PERMISSION_ENABLED TRUE
    BLUETOOTH_PERMISSION_TEXT "Guitar Speech needs Bluetooth access only if you want to connect a Bluetooth MIDI foot controller."
)

# D66 bundle IDs for the plugin bundles. JUCE takes every format's ID from
# guitar_dsp_app (the AU would share the app's ID; the AUv3 would get
# ".guitarspeechAUv3"), so set the Xcode build setting and patch the Info.plist
# that juceaide wrote at configure time (rewritten on every configure, so the
# patch always applies). Logic finds the AU by its codes (D40), not this ID.
function(gs_set_plugin_bundle_id target new_id)
    if(NOT TARGET ${target})
        return()
    endif()
    set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${new_id})
    get_target_property(gen guitar_dsp_app JUCE_GENERATED_SOURCES_DIRECTORY)
    set(plist "${gen}/${target}/Info.plist")
    if(NOT EXISTS "${plist}")
        message(FATAL_ERROR "B03: no generated Info.plist at ${plist}")
    endif()
    file(READ "${plist}" body)
    string(REGEX REPLACE "(<key>CFBundleIdentifier</key>[ \t\r\n]*<string>)[^<]*(</string>)"
                         "\\1${new_id}\\2" patched "${body}")
    if(NOT patched MATCHES "<string>${new_id}</string>")
        message(FATAL_ERROR "B03: couldn't set CFBundleIdentifier in ${plist}")
    endif()
    if(NOT patched STREQUAL body)
        file(WRITE "${plist}" "${patched}")
    endif()
endfunction()
gs_set_plugin_bundle_id(guitar_dsp_app_AUv3 com.toddbfisher.guitarspeech.auv3)
gs_set_plugin_bundle_id(guitar_dsp_app_AU   com.toddbfisher.guitarspeech.component)

# Logic loads whichever component it finds first with our codes, so warn if an
# older build is still installed under the earlier name (we don't delete
# things outside the repo; remove it yourself).
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    file(GLOB gs_old_au "$ENV{HOME}/Library/Audio/Plug-Ins/Components/Guitar Spea[k].component")
    if(gs_old_au)
        message(WARNING "An older Guitar Speech AU is still installed at:\n  ${gs_old_au}\n"
                        "Logic may load it instead. Remove it with:\n  rm -rf \"${gs_old_au}\"")
    endif()
endif()

juce_generate_juce_header(guitar_dsp_app)

target_sources(guitar_dsp_app PRIVATE
    AssetLocator.cpp
    PluginState.cpp
    PluginProcessor.cpp
    PluginEditor.cpp
    SimpleView.cpp
    PackStore.cpp
    KitPreview.cpp
    KitInbox.cpp
    CaptureBar.cpp
    StandaloneApp.cpp
    FeedbackSafety.cpp
    SafetyBanner.cpp
    AudioRouteMonitor.mm
    MicPermission.mm
    TalkDemo.cpp
    KitDemo.cpp
    EditSlicesView.cpp
    KitEditorView.cpp
    RecorderView.cpp
    SfzImport.cpp
    DiagnosticPanel.cpp
    DiagToggleBar.cpp
    Oscilloscope.cpp
    MicScopeView.cpp
    WaveformView.cpp
    SceneIndicator.cpp
    SpectrumAnalyzer.cpp
    VocoderPanel.cpp
    RavePanel.cpp
    VoicePackPicker.cpp
    VowelMaskPills.cpp
    SungDirectPanel.cpp
    SayPanel.cpp
    MidiDevicePicker.cpp
    NoteReadout.cpp
    WordSyncSelector.cpp
    WordReadout.cpp
    TtsStatusBar.cpp
    StatePill.cpp
    ConversationPanel.cpp
    AiSettingsPanel.cpp
    SongStore.cpp
)

# The standalone shell handles Finder imports on Mac and safe areas on iOS.
target_compile_definitions(guitar_dsp_app PUBLIC JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

target_compile_definitions(guitar_dsp_app PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(guitar_dsp_app
    PRIVATE
        guitar_dsp_audio
        guitar_dsp_midi
        guitar_dsp_scenes
        guitar_dsp_ai
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
if(APPLE AND NOT GUITAR_DSP_IOS)
    target_link_libraries(guitar_dsp_app PRIVATE "-framework AVFoundation")   # MicPermission.mm
endif()

# Copy runtime assets into each built bundle's Resources directory.
#
# History: previously this used `add_custom_target(... ALL DEPENDS stamp)` —
# which only fired on a default build. `cmake --build build --target
# guitar_dsp_app_Standalone` (or _AU) would skip the copy and ship an empty
# bundle, breaking scene loading and STT. Switching to POST_BUILD on the format
# target itself makes the copy run whenever the target rebuilds, regardless of
# how the build was invoked.
#
# We wipe destination before copy so an asset removed/renamed at source
# also disappears from the bundle. `copy_directory` alone is additive and
# left stale carousel/old-scene JSON in the bundle for the live demo,
# causing SceneLibrary to load both sets and corrupt the presentation
# scene layout. Cost: copies all assets every build (<1 MB, negligible).
set(GUITAR_DSP_ASSETS_SRC  "${CMAKE_SOURCE_DIR}/assets")
set(GUITAR_DSP_WHISPER_SRC "${CMAKE_SOURCE_DIR}/Resources/whisper")

if(GUITAR_DSP_IOS)
    # iPhone bundle: assets/ at the top of the app (the AUv3 extension reads the
    # containing app's copy; see AssetLocator). Leave out what can't run on iOS
    # (piper/) and the raw VocalSet folder. Pre-baked Sung Direct voices
    # (prebake/, from tools/gspeak_bake) ship so Scene 12 is ready at once;
    # pick which with -DGUITAR_DSP_IOS_PREBAKE="<hash>.bake;..." (default: all).
    set(GUITAR_DSP_IOS_PREBAKE "" CACHE STRING "Pre-baked voices to ship on iPhone (empty = all in prebake/)")
    set(_ios_assets "${CMAKE_BINARY_DIR}/ios-bundle/assets")
    set(_prebake_source "${CMAKE_SOURCE_DIR}/prebake")
    file(REMOVE_RECURSE "${_ios_assets}")
    foreach(_dir scenes midi personas tts clips kits legal demo)
        if(EXISTS "${GUITAR_DSP_ASSETS_SRC}/${_dir}")
            file(COPY "${GUITAR_DSP_ASSETS_SRC}/${_dir}" DESTINATION "${_ios_assets}")
        endif()
    endforeach()
    file(MAKE_DIRECTORY "${_ios_assets}/prebake")
    if(GUITAR_DSP_IOS_PREBAKE)
        foreach(_bake ${GUITAR_DSP_IOS_PREBAKE})
            file(COPY "${_prebake_source}/${_bake}" DESTINATION "${_ios_assets}/prebake")
        endforeach()
    else()
        file(GLOB _bakes "${_prebake_source}/*.bake")
        if(_bakes)
            file(COPY ${_bakes} DESTINATION "${_ios_assets}/prebake")
        else()
            message(WARNING "No pre-baked voices in prebake/ — Scene 12 will render on first use "
                            "(minutes on iPhone). Run tools/gspeak_bake first (see its CMakeLists.txt).")
        endif()
    endif()
    juce_add_bundle_resources_directory(guitar_dsp_app_Standalone "${_ios_assets}")
    return()   # everything below is macOS-only (bundle copies, ONNX dylib, AU install)
endif()

function(guitar_dsp_post_build_copy format_target src_dir dest_subdir)
    set(dest "$<TARGET_FILE_DIR:${format_target}>/../Resources/${dest_subdir}")
    add_custom_command(TARGET ${format_target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${dest}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${src_dir}" "${dest}"
        COMMENT "Copying ${dest_subdir}/ into ${format_target} bundle (clean)"
        VERBATIM)
endfunction()

guitar_dsp_post_build_copy(guitar_dsp_app_Standalone "${GUITAR_DSP_ASSETS_SRC}"  assets)
guitar_dsp_post_build_copy(guitar_dsp_app_Standalone "${GUITAR_DSP_WHISPER_SRC}" whisper)

# ── ONNX Runtime dylib bundling ───────────────────────────────────────────────
# The dylib's install name is @rpath/libonnxruntime.<version>.dylib (versioned).
# We copy the versioned file next to each binary and set @rpath / @loader_path
# so the dynamic linker finds it without an absolute path.
# Version is controlled by GUITAR_DSP_ONNX_VERSION (set in external/CMakeLists.txt).
#
# Per-target locations:
#   Standalone → Contents/MacOS/libonnxruntime.<version>.dylib   (@executable_path)
#   AU         → Contents/MacOS/libonnxruntime.<version>.dylib   (@loader_path)
#
# The unversioned symlink (libonnxruntime.dylib → libonnxruntime.<version>.dylib)
# resolves the install name only because macOS dyld follows symlinks; copying
# the versioned file directly is cleaner and avoids symlink-across-filesystem
# issues in CMake's copy_if_different.
# GUITAR_DSP_ONNX_DYLIB points at the unversioned symlink (.../libonnxruntime.dylib).
# The dylib's actual install name is @rpath/libonnxruntime.<version>.dylib, so we
# must bundle the VERSIONED file so the dynamic linker finds it by that name.
# Derive the versioned path by replacing the filename in the same directory.
if(GUITAR_DSP_USE_ONNX)
get_filename_component(_onnx_dylib_dir "${GUITAR_DSP_ONNX_DYLIB}" DIRECTORY)
set(_onnx_versioned_dylib "${_onnx_dylib_dir}/libonnxruntime.${GUITAR_DSP_ONNX_VERSION}.dylib")

foreach(_rpath_target guitar_dsp_app_Standalone guitar_dsp_app_AU)
    if(TARGET ${_rpath_target})
        add_custom_command(TARGET ${_rpath_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_onnx_versioned_dylib}"
                "$<TARGET_FILE_DIR:${_rpath_target}>/libonnxruntime.${GUITAR_DSP_ONNX_VERSION}.dylib"
            COMMENT "Copying ONNX Runtime dylib next to ${_rpath_target}"
            VERBATIM)
    endif()
endforeach()

# Set rpath so the binary resolves @rpath/libonnxruntime.<version>.dylib at
# runtime without knowing the absolute path. BUILD_WITH_INSTALL_RPATH applies
# the rpath even in non-install (local build) invocations.
set_target_properties(guitar_dsp_app_Standalone PROPERTIES
    INSTALL_RPATH          "@executable_path"
    BUILD_WITH_INSTALL_RPATH TRUE)

if(TARGET guitar_dsp_app_AU)
    # AU bundles are loaded by the host via dlopen; the binary sits in
    # Contents/MacOS/ so @loader_path refers to that same directory.
    set_target_properties(guitar_dsp_app_AU PROPERTIES
        INSTALL_RPATH          "@loader_path"
        BUILD_WITH_INSTALL_RPATH TRUE)
endif()

# Also copy the dylib into the installed AU component (written to
# ~/Library/Audio/Plug-Ins/Components/ by JUCE's COPY_PLUGIN_AFTER_BUILD).
if(TARGET guitar_dsp_app_AU)
    set(_au_installed_macos
        "$ENV{HOME}/Library/Audio/Plug-Ins/Components/${GUITAR_DSP_PRODUCT_NAME}.component/Contents/MacOS")
    add_custom_command(TARGET guitar_dsp_app_AU POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_onnx_versioned_dylib}"
            "${_au_installed_macos}/libonnxruntime.${GUITAR_DSP_ONNX_VERSION}.dylib"
        COMMENT "Copying ONNX Runtime dylib into the installed AU .component/MacOS"
        VERBATIM)
endif()

endif()  # GUITAR_DSP_USE_ONNX

if(TARGET guitar_dsp_app_AU)
    guitar_dsp_post_build_copy(guitar_dsp_app_AU "${GUITAR_DSP_ASSETS_SRC}"  assets)
    guitar_dsp_post_build_copy(guitar_dsp_app_AU "${GUITAR_DSP_WHISPER_SRC}" whisper)

    # COPY_PLUGIN_AFTER_BUILD installs the .component into ~/Library/Audio/
    # Plug-Ins/Components/ as a separate POST_BUILD step inside juce_add_plugin.
    # Our POST_BUILD commands are declared AFTER that block, so they run after
    # the installed bundle exists — copy assets + whisper into it too.
    set(GUITAR_DSP_AU_INSTALLED_ROOT
        "$ENV{HOME}/Library/Audio/Plug-Ins/Components/${GUITAR_DSP_PRODUCT_NAME}.component/Contents/Resources")
    add_custom_command(TARGET guitar_dsp_app_AU POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${GUITAR_DSP_AU_INSTALLED_ROOT}/assets"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${GUITAR_DSP_AU_INSTALLED_ROOT}/whisper"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${GUITAR_DSP_ASSETS_SRC}" "${GUITAR_DSP_AU_INSTALLED_ROOT}/assets"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${GUITAR_DSP_WHISPER_SRC}" "${GUITAR_DSP_AU_INSTALLED_ROOT}/whisper"
        COMMENT "Copying assets/ + whisper/ into the installed AU .component (clean)"
        VERBATIM)
endif()

# Optional: sign the Mac standalone with a real identity after everything is
# copied in, e.g. -DGUITAR_DSP_MAC_SIGN_IDENTITY="Apple Development". The
# linker's ad-hoc signature changes on every build, so macOS treats each build
# as a new app and asks for the microphone again; a stable identity keeps the
# answer. Empty (the default, and CI) keeps the ad-hoc signature.
set(GUITAR_DSP_MAC_SIGN_IDENTITY "" CACHE STRING "codesign identity for the Mac standalone (empty = ad-hoc)")
if(APPLE AND NOT GUITAR_DSP_IOS AND GUITAR_DSP_MAC_SIGN_IDENTITY)
    add_custom_command(TARGET guitar_dsp_app_Standalone POST_BUILD
        COMMAND codesign --force --deep --timestamp=none --sign "${GUITAR_DSP_MAC_SIGN_IDENTITY}"
                "$<TARGET_BUNDLE_DIR:guitar_dsp_app_Standalone>"
        COMMENT "Signing the standalone with ${GUITAR_DSP_MAC_SIGN_IDENTITY}"
        VERBATIM)
endif()
