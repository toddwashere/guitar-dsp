#!/usr/bin/env bash
# Builds gspeak_bake with plain g++ (no CMake, no JUCE GUI deps). For headless
# Linux boxes; on a Mac use the CMakeLists.txt in this folder.
# Usage: tools/gspeak_bake/build_linux.sh [out-binary]   (run from the repo root)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${1:-$ROOT/build-bake/gspeak_bake}"
JUCE="${JUCE_DIR:-$ROOT/external/JUCE}"
WORK="$(dirname "$OUT")"
mkdir -p "$WORK"
WORLD="${WORLD_DIR:-$WORK/world}"
if [ ! -d "$WORLD/src/world" ]; then
  git clone -q https://github.com/mmorise/World.git "$WORLD"
  git -C "$WORLD" checkout -q d625e7608ca23a870018f01e7c562ac683d9847f   # v1.0.1, same pin as external/CMakeLists.txt
fi
DEFS="-DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0 -DNDEBUG=1 -DJUCE_MODULE_AVAILABLE_juce_core=1 -DJUCE_MODULE_AVAILABLE_juce_audio_basics=1 -DJUCE_MODULE_AVAILABLE_juce_audio_formats=1"
INC="-I$JUCE/modules -I$ROOT/src -I$ROOT/src/audio -I$ROOT/src/util -I$WORLD/src"
CXX="${CXX:-g++}"
JOBS="$(nproc 2>/dev/null || echo 2)"
objs=()
compile() {  # src obj flags...
  local src="$1" obj="$2"; shift 2
  [ "$obj" -nt "$src" ] || "$@" -c "$src" -o "$obj"
}
pids=()
for f in "$WORLD"/src/*.cpp; do
  o="$WORK/world_$(basename "${f%.cpp}").o"; objs+=("$o")
  compile "$f" "$o" $CXX -O2 -w -I"$WORLD/src" & pids+=($!)
done
for m in juce_core juce_audio_basics juce_audio_formats; do
  o="$WORK/$m.o"; objs+=("$o")
  compile "$JUCE/modules/$m/$m.cpp" "$o" $CXX -std=c++20 -O2 -w $DEFS $INC & pids+=($!)
done
o="$WORK/juce_core_CompilationTime.o"; objs+=("$o")
compile "$JUCE/modules/juce_core/juce_core_CompilationTime.cpp" "$o" $CXX -std=c++20 -O2 -w $DEFS $INC
for f in "$ROOT/tools/gspeak_bake/main.cpp" "$ROOT"/src/audio/{GspeakBundle,PrerenderCache,FormantShifter,GrainAnalyser,Phoneme,Syllabifier}.cpp "$ROOT/src/util/PluginLogger.cpp"; do
  o="$WORK/$(basename "${f%.cpp}").o"; objs+=("$o")
  compile "$f" "$o" $CXX -std=c++20 -O2 $DEFS $INC & pids+=($!)
  while [ "$(jobs -r | wc -l)" -ge "$JOBS" ]; do sleep 0.2; done
done
for p in "${pids[@]}"; do wait "$p"; done
$CXX -o "$OUT" "${objs[@]}" -lpthread -ldl
echo "built $OUT"
