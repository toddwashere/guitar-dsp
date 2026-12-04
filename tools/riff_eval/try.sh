#!/bin/bash
# try.sh SAL SHARE FUND RES
cd $HOME/mnt/guitar-dsp; J=build-kits/jc
DEFS="-DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 -DNDEBUG=1 -DJUCE_MODULE_AVAILABLE_juce_core=1 -DJUCE_MODULE_AVAILABLE_juce_audio_basics=1 -DJUCE_MODULE_AVAILABLE_juce_audio_formats=1"
g++ -std=c++20 -O2 -w $DEFS -DNND_SAL=$1 -DNND_SHARE=$2 -DNND_FUND=$3 -DNND_RES=$4 $5 -Iexternal/JUCE/modules -Isrc tools/riff_eval/main.cpp src/app/PackStore.cpp src/audio/KeyedPlayer.cpp src/audio/NewNoteDetector.cpp src/audio/OnsetDetector.cpp src/audio/PitchTrackedCarrier.cpp $J/*.o -o build-kits/re_try -lpthread -ldl || exit 1
for f in one_ringing final_countdown_chords fast_fingerpicking_bm nothing_else_matters karma_police; do build-kits/re_try build-kits/takes/$f.wav 1 > build-kits/eval/${f}_1.csv & done; wait
echo "sal $1 share $2 fund $3 res $4 [$5]: $(python3 build-kits/score2.py 1)"
