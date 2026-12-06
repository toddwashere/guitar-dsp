# app_check

Loading kits through the app's own `PackStore::read` now lives in the repo as
`tools/kit_check` (built by CMake with the other tools):

    cmake --build build-tests --target kit_check
    build-tests/tools/kit_check_artefacts/RelWithDebInfo/kit_check assets/kits/*/*.gspeak

`juce_mods.cpp` and `ctime.cpp` are how the kit builder compiled it on Linux,
outside the repo's build (one translation unit per JUCE module plus the
compile-date symbols JUCE expects). On a Mac use the CMake target above: there
JUCE's modules must be compiled as Objective-C++, which this shortcut doesn't do.
