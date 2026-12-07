# B03: Rename to Guitar Speech in the apps

**Status:** Ready
**Roadmap item:** B03 · **Size:** M · **App:** Guitar Speech
**Depends on:** F01 (clean baseline). Not blocked by F06: internal names wait for F06 (D42). · **Branch:** `B03-rename-in-code`

## Goal

Everywhere a user sees the product name (Mac app, AU in Logic, iPhone app, the app's own text, logs and data folders), it says Guitar Speech, with new bundle IDs, so nothing has to change again at launch.

## Context

- Name settings live in `src/app/CMakeLists.txt`: `GUITAR_DSP_PRODUCT_NAME "Guitar Speak"`, `COMPANY_NAME "Todd B Fisher"`, `GUITAR_DSP_BUNDLE_ID` = `com.toddbfisher.guitarspeak.plugin` (iOS plugin build) / `com.toddbfisher.guitarspeak`, `PLUGIN_MANUFACTURER_CODE TdBF`, `PLUGIN_CODE GtSp`, and a post-build install into `~/Library/Audio/Plug-Ins/Components/${GUITAR_DSP_PRODUCT_NAME}.component`.
- The SwiftUI iPhone app: `apps/ios/GuitarSpeak/` with bundle ID `com.toddbfisher.guitarspeak.ios` (in `project.pbxproj`) and `Info.plist`.
- "Guitar Speak" appears in about 45 places in `src/` and `apps/` (e.g. `PackStore`, `PluginProcessor`, `SimpleView`, `CaptureBar`, `KitInbox`, `KitDemo`, `TalkDemo`, `PluginLogger`, `PrerenderCache`, `AppPreferences`, `GSpeakDocumentType.plist`, and Swift files `RootView`, `GuitarSpeakApp`, `SpeakView`, `LiveListener`, `InputRecorder`, `ReportView`). Some are user-facing text, some are folder paths, some are internal names.
- Data folders: `~/Library/Application Support/Guitar Speak/` (kits in `Sounds/`, settings) and logs in `~/Library/Logs/` on the Mac; app container on iPhone.

## Decisions already made (don't re-decide)

- D26 name; `.gspeak` and "Speak Kit" stay.
- D40: AU codes stay `TdBF` / `GtSp`; don't change them.
- D66 (replaces D41's IDs) + D44: bundle IDs `com.toddbfisher.guitarspeech` (the app on iPhone and Mac, one App Store record with universal purchase), `com.toddbfisher.guitarspeech.auv3` (the AUv3 extension, same ID on iPhone and Mac), `com.toddbfisher.guitarspeech.component` (Mac AU v2, development and direct-download builds only), `com.toddbfisher.guitarspeech.lab` (GS Lab, never shipped); Fret Bard: `com.toddbfisher.fretbard` (D66). The SwiftUI app in `apps/ios/GuitarSpeak` gets the `.lab` ID and display name "GS Lab", internal only.
- D42: rename what users see and folder paths on disk now; source folders, targets, class and file names (e.g. `apps/ios/GuitarSpeak`, `GuitarSpeakApp.swift`, `guitar_dsp_*` targets) stay until F06. No migration code: the data folder is renamed and moved once (Todd is fine losing old data).

## Scope

**In:** product name, company/product shown in Logic, bundle IDs, iPhone display name and bundle ID, user-facing strings, on-disk folder names (Application Support, Logs, caches), the document type name for `.gspeak` if it shows the product name, install step cleanup, README mentions.
**Out:** renaming source folders, targets, classes or files (F06); `.gspeak` format; the repo name; historical docs in `docs/superpowers/`.

## Requirements

1. Logic lists the plugin as "Todd B Fisher > Guitar Speech"; the standalone app is "Guitar Speech.app"; on the iPhone, the JUCE app shows "Guitar Speech" and the SwiftUI lab shows "GS Lab".
2. `PLUGIN_MANUFACTURER_CODE` `TdBF` and `PLUGIN_CODE` `GtSp` are unchanged.
3. Bundle IDs are as in D41/D44: CMake (Mac and iOS builds) and the SwiftUI lab's Xcode project. The lab's home-screen name is "GS Lab" so the two iPhone apps can't be confused.
4. Every user-visible "Guitar Speak" string says "Guitar Speech" (window titles, About, menus, dialogs, onboarding text, file dialogs, error messages, Talking Pick lines). Strings that mean the file type (`.gspeak`, "Speak Kit") stay.
5. On-disk folders use "Guitar Speech": `~/Library/Application Support/Guitar Speech/`, logs and caches likewise. The folder name comes from one constant (product name), not repeated literals.
6. The Mac install step removes `~/Library/Audio/Plug-Ins/Components/Guitar Speak.component` if present, so Logic doesn't list both, and prints a note to rescan plugins.
7. A test asserts that no user-facing source file still contains "Guitar Speak" (allow-list: historical docs, this plan, comments that explain the rename). Simple grep-based test or a `scripts/ci` check.
8. README and `apps/ios/README.md` use the new name and IDs, and include the one-time step (an agent on Todd's Mac may run it; losing old data is acceptable): `mv ~/Library/Application\ Support/Guitar\ Speak ~/Library/Application\ Support/Guitar\ Speech` (and the Logs folder if it exists).

## Interfaces and files

Modify: `src/app/CMakeLists.txt`, the ~45 files with the old name (each classified as user-facing, path, or internal; internal identifiers stay), `src/app/GSpeakDocumentType.plist`, `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj`, `apps/ios/GuitarSpeak/Info.plist` (display name), `README.md`, `apps/ios/README.md`.
Create: the name check (test or `scripts/ci/check_name.py`, added to local CI if F03 has landed).

## Tasks

- [ ] 1. `grep -rn "Guitar Speak\|guitarspeak\|GuitarSpeak" src apps tools scripts assets --include=*` and classify every hit (user-facing / path / internal) in a table in the PR.
- [ ] 2. Introduce or reuse one product-name constant for folder paths; update path code to use it.
- [ ] 3. Change CMake product name and bundle IDs (not the AU codes); add the old-component cleanup to the install step.
- [ ] 4. Change the Xcode project bundle ID and display name.
- [ ] 5. Update user-facing strings; leave internal identifiers.
- [ ] 6. Add the name check; update the READMEs with the one-time folder rename.
- [ ] 7. Run full local CI; build the iPhone app by hand once if possible and say so in the PR.

## Acceptance criteria

- [ ] Local CI passes, including the name check.
- [ ] PR has the classification table and lists every internal name left for F06.
- [ ] Built Mac app and AU show "Guitar Speech"; `auval -a` lists the plugin with codes `GtSp` / `TdBF` under Todd B Fisher.

## Manual checks (for Todd)

1. Rename your data folder once (command in the README), then open Guitar Speech.app: your kits and settings are there.
2. In Logic: rescan plugins (Logic Pro -> Settings -> Plug-in Manager -> Reset & Rescan), insert Guitar Speech on a track, and check it plays. Old projects keep finding it (the AU codes didn't change); it now shows as Guitar Speech.
3. On the iPhone: install the JUCE build ("Guitar Speech") and the lab ("GS Lab"); both are new apps (new bundle IDs). Delete the old "Guitar Speak" apps.

## Risks and notes

- The new bundle ID makes the iPhone app a new app: data inside the old app doesn't carry over. Fine pre-launch (D41).
- Logic caches Audio Units; a rescan or `killall -9 AudioComponentRegistrar` may be needed.

## Open questions

(none yet)
