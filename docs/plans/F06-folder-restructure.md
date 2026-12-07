# F06: Folder restructure (pure move)

**Status:** Ready
**Roadmap item:** F06 · **Size:** L · **App:** Infra
**Depends on:** F01, F03, B03 (so names are settled before files move) · **Branch:** `F06-folder-restructure`

## Goal

Put the code in the long-term layout (shared core, platform code, apps) with **no change in behaviour**, so later work lands in the right place and internal names match Guitar Speech. Files move once.

## Context

- Today: `src/{util,audio,scenes,midi,ai,ml,app}`, each a static library in `src/CMakeLists.txt` (`guitar_dsp_util`, `guitar_dsp_audio`, `guitar_dsp_scenes`, `guitar_dsp_ai`, ...); `src/app` is the JUCE plugin (processor, editor, panels, `SimpleView`, `PackStore`); `apps/ios/GuitarSpeak` is the SwiftUI lab app; tests in `tests/{unit,integration,golden,harness}`.
- Target layout: `docs/plans/DECISIONS.md` D27–D29, D42, D44; the project doc "product-and-architecture-direction" §6.
- F07 (modules) and F08 (platform interfaces) come after this; don't do their work here.

## Decisions already made (don't re-decide)

- D45: pure move plus D42's internal renames; behaviour identical.
- D42: internal names that say "GuitarSpeak" become "GuitarSpeech" here (folders, Xcode project/target names, Swift app type). C++ namespace `guitar_dsp` and CMake target prefix `guitar_dsp_` stay (the repo is `guitar-dsp`).
- D44: one shipping iPhone app (JUCE); the SwiftUI app is the lab.

## Scope

**In:** moving folders and files with `git mv`, CMake paths, include paths, Xcode project paths, the internal renames, tests mirroring the new layout, docs that give paths (`AGENTS.md` §2, READMEs).
**Out:** splitting files or classes (F07), new interfaces (F08), behaviour changes, formatting changes to moved files.

## Requirements

1. New layout:
   ```
   core/util/      <- src/util
   core/audio/     <- src/audio   (minus Apple/Mac-only files, see 2)
   core/scenes/    <- src/scenes
   core/midi/      <- src/midi
   core/ai/        <- src/ai      (minus Apple/Mac-only files)
   core/ml/        <- src/ml      (portable parts)
   platform/apple/ <- AppleTTSSource.h/.mm, AppleLlmBridge.swift/.h, AppleLlmClient.*, other Apple-framework files
   platform/mac/   <- Mac-only: PiperTTSSource.*, WhisperTranscriber.*, ONNX/RAVE runtime glue
   apps/guitar-speech/plugin/  <- src/app (JUCE processor, editor, panels, standalone)
   apps/gs-lab-ios/            <- apps/ios (SwiftUI lab), renamed GuitarSpeak -> GuitarSpeechLab inside
   tests/                      mirrors core/ and apps/ (tests/core/audio, tests/apps/plugin, ...)
   ```
   Stubs that replace Mac-only code on iOS (`*Stub.cpp`) sit next to what they replace.
2. A file goes to `platform/` only if it includes Apple or Mac-only frameworks or runs external programs; everything else stays in `core/`.
3. `git mv` keeps history; the PR is moves plus the minimum edits (paths, includes, CMake, Xcode references). No reformatting.
4. Library targets keep their names and contents (the split into modules is F07); CMake paths change.
5. Mac build, AU, tests and the iPhone JUCE build (CMake `-DCMAKE_SYSTEM_NAME=iOS`) all configure and build; the lab builds in Xcode.
6. A local CI check (`scripts/ci/check_layout.py`) fails if `core/` includes Apple framework headers (`<Foundation/…>`, `<AVFoundation/…>`, `.mm` files, Swift) or anything from `apps/`.

## Interfaces and files

Moves as above. Modify: `CMakeLists.txt` files, `#include` paths, Xcode project of the lab, `AGENTS.md` §2, `README.md`, `apps/*/README.md`, `tools/` scripts with hard-coded paths, `scripts/ci/local.sh` (add the layout check).

## Tasks

- [ ] 1. Run local CI on `main`; save the summary (baseline).
- [ ] 2. Classify every file in `src/` as core / platform-apple / platform-mac / app (table in the PR).
- [ ] 3. Move in small commits per area (util, audio, scenes, midi, ai, ml, app, lab, tests), fixing paths so each commit builds.
- [ ] 4. Do the D42 internal renames in the lab and anywhere else "GuitarSpeak" remains in names.
- [ ] 5. Add `check_layout.py` to local CI.
- [ ] 6. Update docs with the new paths; grep for old paths (`src/`, `apps/ios/`) in scripts and docs.
- [ ] 7. Full local CI; build the iPhone JUCE target and the lab once by hand and say so.

## Acceptance criteria

- [ ] Local CI passes (same test count as the baseline, or more).
- [ ] `git log --follow` works on a sample of moved files.
- [ ] No `src/` folder left; layout check passes.
- [ ] The PR diff is moves plus path edits only (reviewer checks with `git diff -M --stat`).

## Manual checks (for Todd)

- Open the Mac app and the AU in Logic; Sing, Talk, Synth and a kit sound as before.
- Install the iPhone build; it opens and plays.

## Risks and notes

- The lab's Xcode project references files by path; move them in Xcode or edit `project.pbxproj` carefully.
- Merge conflicts: land F06 quickly and avoid other code PRs while it's open.

## Open questions

(none yet)
