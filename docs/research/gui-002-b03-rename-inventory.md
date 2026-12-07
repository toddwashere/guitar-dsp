# B03 rename inventory

## Question

What app names, bundle IDs, install paths, persistence paths, and internal/content identifiers must B03 change from Guitar Speak to Guitar Speech, and which references must remain for D40–D42/D44 and the later F06 restructure?

This inventory is the preflight input for `gds-008`. It is a snapshot of the clean card worktree at commit `bf711f0dfb6a87d5285a61dfab2f97ceccd913c7` (the worktree's `main` ref was `b7b757f37c22b295ee8100ddb182ecfd399b04d5d`). It records the exact Task 1 search and a supplemental case-insensitive sweep before implementation changes move line numbers.

## Summary

- The exact B03 command returned 131 tracked matches. Every matching path was confirmed with `git ls-files`; there were no untracked or ignored hits in that result.
- User-visible Mac/iPhone strings, product/display names, Application Support, log, cache, recording, and install-component names are B03 rename work.
- CMake currently uses product name `Guitar Speak`, Mac bundle ID `com.toddbfisher.guitarspeak`, iOS JUCE bundle ID `com.toddbfisher.guitarspeak.plugin`, and SwiftUI lab bundle ID `com.toddbfisher.guitarspeak.ios`.
- `TdBF` and `GtSp` are already the AU manufacturer/product codes and stay unchanged (D40). `.gspeak` and “Speak Kit” stay unchanged (D26).
- Source folders, targets, classes, filenames, XML/internal identifiers, build-agent labels, and other stable internal names stay until F06 (D42). Do not add migration code: Todd approved a one-time folder move and accepts loss of old data.

## Findings

### Exact Task 1 inventory

Command run from the card worktree:

```sh
grep -rn 'Guitar Speak\|guitarspeak\|GuitarSpeak' src apps tools scripts assets --include='*'
```

The table records every matching line. Classification is the implementation disposition for `gds-008`; comments and generated/content metadata are retained here so they are not silently mistaken for app UI.

| Class | Tracked path and matching lines | Disposition |
|---|---|---|
| Persistence/install path | `src/ai/AppPreferences.cpp:122`; `src/app/PackStore.cpp:373`; `src/app/PackStore.h:116`; `src/app/PluginProcessor.h:219,830,833`; `src/audio/PrerenderCache.cpp:88`; `src/util/PluginLogger.cpp:43,44`; `src/util/PluginLogger.h:11`; `src/app/CaptureBar.cpp:177,180`; `src/app/PluginProcessor.cpp:666`; `scripts/dev/build-agent.sh:56,60,61,79` | Rename user data, logs, cache, recordings, and developer log lookup to Guitar Speech where applicable. Use one product-name source for runtime folders. Add old AU component cleanup/rescan note to the install step. The build-agent's old bundle/process references are operational support and should be updated with the new IDs/paths by B03 if it remains in scope. |
| User-facing product text | `src/app/CMakeLists.txt:3,64,66`; `src/app/SimpleView.cpp:618,1672,2661`; `src/app/CaptureBar.cpp:604`; `src/app/KitInbox.h:12`; `apps/ios/GuitarSpeak/GuitarSpeak/Speak/SpeakView.swift:29,42,243,401`; `apps/ios/GuitarSpeak/GuitarSpeak/RootView.swift:4,36`; `apps/ios/GuitarSpeak/GuitarSpeak/Audio/InputRecorder.swift:20`; `apps/ios/GuitarSpeak/GuitarSpeak/ReportView.swift:178`; `apps/ios/GuitarSpeak/GuitarSpeak/Live/LiveListener.swift:157`; `apps/ios/GuitarSpeak/GuitarSpeak/GuitarSpeakApp.swift:3,6`; `apps/ios/GuitarSpeak/GuitarSpeak/ContentView.swift:87,146`; `apps/ios/README.md:1,88`; `apps/ios/GuitarSpeak/GuitarSpeak/Speak/SpeakView.swift:6,12,177` | Change user-visible “Guitar Speak” to “Guitar Speech”. Keep “Speak Kit” and `.gspeak` as file/product terms. SwiftUI lab display name is the approved “GS Lab”, not Guitar Speech. |
| Bundle/document/install configuration | `src/app/CMakeLists.txt:7,10,21`; `src/app/GSpeakDocumentType.plist:5,12,14,37,44`; `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj:191,193,205,223,225,237`; `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/xcshareddata/xcschemes/GuitarSpeak.xcscheme:3,25,26,27,53,54,55,70,71,72` | Set the approved bundle IDs and display names. Keep the SwiftUI project/target/product filenames and scheme identifiers until F06. The `.gspeak` document identifier/name should be reviewed for user-visible naming, while the format and “Speak Kit” term remain. |
| Internal identifiers/content metadata | `src/app/StandaloneApp.cpp:54,56,183`; `src/ai/AppPreferences.h:78`; `tools/kitbuilder/README.md:1`; `tools/kitbuilder/build.py:1`; `tools/kitbuilder/gs_kits/common.py:1,346`; `tools/kitbuilder/gs_kits/melodic.py:122,261`; `scripts/starter_kits/comedy.py:119,124,140`; `scripts/starter_kits/demogorgon.py:133`; `scripts/starter_kits/kits2.py:85,103,124,145,197`; `assets/kits/CREDITS.md:13,16,17,18,19,24`; `assets/personas/session_qa.md:7,17`; `assets/brand/README.md:4`; `assets/brand/app-icon/README.md:25,42`; `scripts/fetch-rave-model.sh:3`; `src/CMakeLists.txt:2`; `src/app/KitDemo.h:11,41`; `src/app/TalkDemo.h:14`; `src/app/GSpeakDocumentType.plist:5`; `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj:10,14,16,35,43,51,53,64,66,69,70,88,102,248,257` | Preserve class/file/folder/target names, XML root `GuitarSpeakPrefs`, tool names, kit authorship/credits, historical/content text, and comments that document current internals unless the approved B03 user-facing scope explicitly requires a text update. F06 owns internal renames. |
| SwiftUI project path/internal name | `apps/ios/README.md:17,18,48,49,78,80`; `assets/brand/app-icon/README.md:25,42`; `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj:10,14,16,35,43,51,53,64,66,69,70,88,102,248,257`; scheme lines above | Keep `apps/ios/GuitarSpeak`, `GuitarSpeakApp`, target, scheme, and product-file names until F06. Change only the approved home-screen display name and bundle ID for the lab/JUCE app as applicable. |

### Supplemental case-insensitive sweep

Command:

```sh
rg -n -i 'guitar[ _-]?speak' src apps tools scripts assets
```

The exact command already covers most results. The following additional tracked hits were present only in the supplemental result and must be considered explicitly:

| Path and lines | Classification / keep rule |
|---|---|
| `tools/kitbuilder/upgrade_manifest.py:56`; `tools/kitbuilder/gs_kits/common.py:311,455`; `scripts/starter_kits/demogorgon.py:136` | Serialized `savedBy` values and the stable kit hash seed. Preserve for format compatibility and stable IDs. |
| `src/app/PackStore.cpp:595` | Serialized `savedBy` value. Preserve. |
| `src/app/StandaloneApp.cpp:112,114,115,123,124,132`; `src/app/TalkDemo.cpp:78`; `src/app/TalkDemo.h:26` | `GUITAR_SPEAK_*` developer environment variables. Preserve names as internal test controls; update only user-facing executable/path examples if B03 explicitly includes them. |
| `assets/brand/README.md:31`; `assets/personas/session_qa.md:28` | Brand tagline/content use of “speak”; not an app identifier. Preserve approved tagline language. |
| `tools/kitbuilder/README.md:1`; `scripts/dev/build-agent.sh:20`; all overlapping rows above | Internal tool/build-agent names and old bundle/process paths. F06 owns internal names; B03 may update operational paths/IDs needed to run the renamed app. |

### Approved app and bundle settings

| Surface | Current value | Approved B03 value | Notes |
|---|---|---|---|
| CMake product/display name | `Guitar Speak` (`src/app/CMakeLists.txt:3`) | `Guitar Speech` | Drives Mac app and installed AU component name. |
| Mac JUCE/AU bundle ID | `com.toddbfisher.guitarspeak` (`src/app/CMakeLists.txt:21`) | `com.toddbfisher.guitarspeech` | D41/D44. |
| JUCE iPhone build bundle ID | `com.toddbfisher.guitarspeak.plugin` (`src/app/CMakeLists.txt:10`) | `com.toddbfisher.guitarspeech` | D41: standalone iPhone app; AUv3 extension gets a child ID such as `.ios.auv3`. Confirm the exact extension-derived ID during implementation without changing the approved base. |
| SwiftUI lab bundle ID | `com.toddbfisher.guitarspeak.ios` (`project.pbxproj:205,237`) | `com.toddbfisher.guitarspeech.lab` | D44. Home-screen/display name is `GS Lab`. |
| SwiftUI JUCE app display name | `Guitar Speak` (`project.pbxproj:191,223`) | `Guitar Speech` | User-visible iPhone app. |
| AU manufacturer/product codes | `TdBF` / `GtSp` (`src/app/CMakeLists.txt:40,41`) | unchanged | D40; old Logic projects must continue to resolve. |
| Document type | `com.toddbfisher.guitarspeak.kit`, `Guitar Speak Kit` (`GSpeakDocumentType.plist:12,14,37,44`) | review visible label/identifier for approved name; retain `.gspeak` and “Speak Kit” | Do not change the file format. |
| Current install component | `~/Library/Audio/Plug-Ins/Components/Guitar Speak.component` via `GUITAR_DSP_PRODUCT_NAME` (`src/app/CMakeLists.txt:1,251-252,267-280`) | install `Guitar Speech.component`; remove old `Guitar Speak.component` if present and print a Logic rescan note | Required cleanup prevents duplicate AU entries. |

### Persistence and install locations

- Mac preferences: `~/Library/Application Support/Todd B Fisher/Guitar Speak/settings.xml` (`src/ai/AppPreferences.cpp:122`). B03 should make the approved user-facing folder rename once; no migration code is wanted.
- Mac kits: `~/Library/Application Support/Guitar Speak/Sounds/` (`src/app/PackStore.cpp:373`, `PackStore.h:116`). Target `Guitar Speech/Sounds/`.
- Mac named lyrics/songs: `~/Library/Application Support/Guitar Speak/songs/` (`src/app/PluginProcessor.h:830,833`). Target `Guitar Speech/songs/`.
- Mac prerender cache: `~/Library/Application Support/Guitar Speak/prebake/` (`src/audio/PrerenderCache.cpp:88`). Target `Guitar Speech/prebake/`.
- Mac logs: `~/Library/Logs/Guitar Speak/`, with `Guitar Speak <date>.log` (`src/util/PluginLogger.cpp:43-46`, `PluginLogger.h:11`). Target `~/Library/Logs/Guitar Speech/` and new file prefix.
- Mac recordings: `~/Documents/Guitar Speak/Recordings/` (`src/app/CaptureBar.cpp:177-180`). Target `~/Documents/Guitar Speech/Recordings/`.
- iPhone JUCE documents: app sandbox `Documents/`, with kits in `Documents/Sounds`, inbox handling in `src/app/CMakeLists.txt:30` and `KitInbox`; the app's Files-visible display/container name should be Guitar Speech after the new bundle/display settings.
- SwiftUI lab: Files-visible recordings currently use `Files → On My iPhone → GuitarSpeak → Recordings` and songs use `Files → GuitarSpeak → Takes` (`apps/ios/README.md:43,87`). The folder/project token `GuitarSpeak` is an internal name owned by F06 unless the iOS implementation explicitly changes the user-visible Files container as part of B03.
- Install cleanup: after the new component is installed, remove the old `Guitar Speak.component` if present and tell the user to reset/rescan Logic's Plug-in Manager. Do not run this cleanup in the research card.

Approved one-time data move for the implementation README/manual check:

```sh
mv ~/Library/Application\ Support/Guitar\ Speak ~/Library/Application\ Support/Guitar\ Speech
```

Move the old Logs folder if it exists. There is no migration code; old data loss is accepted by D42.

### F06 handoff and exceptions

Leave these for F06: `apps/ios/GuitarSpeak`, `GuitarSpeakApp.swift`, JUCE target names such as `guitar_dsp_*`, `GuitarSpeakStandaloneApp`, `GuitarSpeakPrefs`, project/scheme/product filenames, and other source identifiers. Leave `TdBF`/`GtSp` unchanged under D40. Leave `.gspeak`, “Speak Kit”, serialized `savedBy` values, and the `guitar-speak-kit:` stable-ID seed unchanged. Preserve approved marketing/tagline uses of “speak”.

## Recommendation

`gds-008` should implement in this order:

1. Introduce/reuse one product-name constant for user-facing folder paths, then update Application Support, logs, caches, recordings, and visible diagnostics.
2. Change CMake product name, Mac/JUCE iPhone bundle IDs, and the SwiftUI lab bundle ID/display name. Keep `TdBF`/`GtSp` and internal target/file names.
3. Update user-facing Mac and iPhone strings, permission text, document display text, and README instructions. Keep “Speak Kit” and `.gspeak`.
4. Add old-component removal to the Mac install step and print the Logic rescan instruction.
5. Add the approved one-time data-folder move to the README/manual checklist. Do not add migration code.
6. Add the name check with an allow-list for historical docs, this plan/inventory, approved comments, internal identifiers, stable serialized values, and content metadata.
7. Run the full local gate and perform the manual Mac/Logic/iPhone checks named in B03. This research card does not build or mutate any app, installed component, user data, or bundled content.

## Sources

- `docs/plans/B03-rename-in-code.md`, especially D40–D42/D44, Tasks 1–7, and the manual checks.
- `docs/factory/tasks/gui-002-plan.md`, approved acceptance criteria and exact search instructions.
- Exact command: `grep -rn 'Guitar Speak\\|guitarspeak\\|GuitarSpeak' src apps tools scripts assets --include='*'` (131 tracked matches).
- Supplemental command: `rg -n -i 'guitar[ _-]?speak' src apps tools scripts assets` (146 matches, including the additional stable-ID, `savedBy`, and environment-variable references listed above).
- Focused reads: `src/app/CMakeLists.txt`, `src/app/GSpeakDocumentType.plist`, `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj`, `apps/ios/GuitarSpeak/Info.plist`, `README.md`, `apps/ios/README.md`, `src/ai/AppPreferences.cpp`, `src/util/PluginLogger.cpp`, `src/audio/PrerenderCache.cpp`, `src/app/CaptureBar.cpp`, `src/app/PackStore.cpp`, and `scripts/dev/build-agent.sh`.
- Repository state: `git rev-parse HEAD`, `git rev-parse main`, `git status --porcelain=v1 --untracked-files=all`, and `git ls-files --error-unmatch` for each exact-search path.

## Open questions

None. The approved decisions and the B03 plan provide the values needed by `gds-008`; any implementation conflict should be parked rather than guessed.
