# Guitar Speech

Guitar Speech makes a guitar talk, sing and become other instruments. It is a
JUCE/C++ app built for the conference talk *While My Guitar Gently Speaks*: live
guitar audio drives a vocoder fed by text-to-speech, word by word as you pluck,
and pedal-style effect chains turn the guitar into piano, choir, synth or drums.
Scenes switch from a Behringer FCB1010 MIDI foot controller.

It ships as:

- **Mac standalone app**: the live instrument.
- **AU plugin for Logic Pro**: the same code as an AUv2 Music Effect.
- **iPhone build**: a SwiftUI app plus an iOS build of the plugin.
- **Speak Kits**: `.gspeak` bundles of sampled and synthesized voices and
  instruments that the app plays from the guitar.

The built products are called **Guitar Speech** (plan B03). Older builds kept their
settings and kits in folders under the earlier name; nothing moves them automatically (D42).

## Quick start (Mac)

Prerequisites: macOS 13+, Xcode with its command-line tools, CMake 3.22+ and
Ninja (`brew install cmake ninja`), Python 3 for the scripts.

```bash
git clone <repo-url> guitar-dsp
cd guitar-dsp
scripts/dev/init_submodules.sh   # JUCE, Catch2, whisper.cpp
```

Configure and build (Release):

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF
cmake --build build --target guitar_dsp_app_Standalone guitar_dsp_tests
```

Run the standalone app:

```bash
open "build/src/app/guitar_dsp_app_artefacts/Release/Standalone/Guitar Speech.app"
```

Test (the local merge gate: Release, then the sanitizer Debug build with ASan
and UBSan in `build-asan/`):

```bash
ctest --test-dir build --output-on-failure --timeout 300
cmake -B build-asan -S . -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGUITAR_DSP_ASAN=ON -DGUITAR_DSP_UBSAN=ON
cmake --build build-asan --target guitar_dsp_app_Standalone guitar_dsp_tests
ctest --test-dir build-asan --output-on-failure --timeout 300
```

These are the Build and Test rows of the `## Commands` table in
[AGENTS.md](AGENTS.md); that table is the source of truth. CI runs on this Mac
only: the GitHub Actions workflow runs only when started by hand.

To regenerate golden-file fixtures after an intentional DSP change:

```bash
GUITAR_DSP_REGENERATE_GOLDENS=1 ctest --test-dir build --output-on-failure -R golden
```

Optional assets that are not committed: the Piper TTS binary and voice
(`scripts/fetch_piper.sh`) and the Whisper model in `Resources/whisper/`.
Scenes that need a missing asset fall back to prebaked clips.

## Repo map

```
src/audio/   DSP: vocoder, pitch tracking, onsets, kit player, TTS sources, effects
src/ai/      LLM clients, speech-to-text, conversation engine
src/app/     JUCE plugin processor, editor and panels, Speak Kit store
src/scenes/  scene JSON engine      src/midi/  FCB1010 and MIDI routing
src/ml/      RAVE (optional)        src/util/  logging
apps/ios/    iPhone app and the iOS build of the plugin
tests/       Catch2 unit, integration and golden tests
tools/       kit builder, kit checker, simulators and other utilities
assets/      scenes, kits, clips, brand
```

Agents and contributors: read [AGENTS.md](AGENTS.md) first. It holds the build
commands, the real-time audio rules and the definition of done.

## Audio Unit (Logic Pro)

`cmake --build build` also builds the AUv2 plugin and installs
`Guitar Speech.component` into `~/Library/Audio/Plug-Ins/Components/`. In Logic it
is a MIDI-capable Music Effect under **Todd B Fisher > Guitar Speech**; insert it
on a guitar track. Program Change *n* from the FCB1010 selects scene *n*.

Validate without Logic: `auval -v aumf GtSp TdBF`. Logic caches the plugin, so
restart Logic after a rebuild. Sidechain mic routing and AI setup are in
[docs/au-logic-setup.md](docs/au-logic-setup.md).

## iPhone

The iPhone app and the iOS plugin build are in [apps/ios/](apps/ios/); see
[apps/ios/README.md](apps/ios/README.md) for Xcode setup and signing.

## Speak Kits

The bundled Speak Kits are built from our own synthesis and CC0 sample libraries
by the kit builder: see [tools/kitbuilder/README.md](tools/kitbuilder/README.md).

## Plans and history

- What to build next: [docs/plans/README.md](docs/plans/README.md) (the plan
  index) and [docs/plans/DECISIONS.md](docs/plans/DECISIONS.md).
- Demo and operator detail (pitch singing on CC#80, Sing mode, word-sync
  modes, Rewind, syllable timings, TTS fallback, the "Developers!" clip,
  pluginval): [docs/operator-notes.md](docs/operator-notes.md).
- Earlier designs, plans and manual test checklists:
  [docs/superpowers/](docs/superpowers/).
