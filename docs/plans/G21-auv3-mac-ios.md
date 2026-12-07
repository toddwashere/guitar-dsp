# G21: AUv3 on Mac and iPhone, tested in real hosts

**Status:** Approved
**Roadmap item:** G21 · **Size:** M · **App:** Guitar Speech
**Depends on:** F06, F07 (engine), B03 (bundle IDs) · **Branch:** `G21-auv3`

## Goal

Guitar Speech works as a plugin wherever Apple users make music: as an AUv3 inside the Mac app (Logic, GarageBand, MainStage) and inside the iPhone app (GarageBand, AUM, Logic for iPad), sharing kits and rigs with the app, and remembering its settings in each host's saved project.

## Context

- Today: iPhone builds Standalone + AUv3; Mac builds Standalone + AU (v2) (`src/app/CMakeLists.txt`).
- The App Store (and TestFlight) only distributes plugins as AUv3 app extensions inside an app; AU v2 components, VST3 and CLAP can't go through it.
- D44 (container role: the host owns audio inside a host), D46 (compact layout for plugin windows).

## Decisions already made (don't re-decide)

- D59: the Mac plugin ships as an AUv3 inside the Mac app on the TestFlight/App Store channel. AU v2 stays in development builds (and for a future direct-download channel).
- Kits, rigs and user files are shared between app and plugin through the App Group container.

## Scope

**In:** Mac AUv3 format; App Group container paths through `IPlatformPaths` for app and extensions; state save/restore in hosts; compact layout sizing; host test matrix and fixes.
**Out:** VST3/CLAP/AAX and Windows (P01), MIDI out (G17), the looper in plugins (D55).

## Requirements

1. Mac builds Standalone + AUv3 (+ AU v2 in development configuration); the AUv3 is embedded in the Mac app bundle with its own bundle ID under the app's.
2. App and extensions read and write kits, rigs, takes and settings in the App Group container; a kit imported in the app appears in the plugin without restarting the host (refresh on open).
3. Host state: the plugin saves and restores its full state (mode, kit, rig, parameters) in the host project; loading a project made with an older build restores or migrates without crashing.
4. Compact layout fits host plugin windows (iPhone AUv3 views in GarageBand and AUM, Mac Logic window sizes), resizable where the host allows.
5. Plugin role shows no onboarding, audio setup, looper or feedback screens (D46, D55).
6. Host test matrix (in `docs/qa/hosts.md`, used by Q06): Mac Logic Pro, GarageBand, MainStage; iPhone GarageBand, AUM, Logic Pro for iPad (on iPad if available). Each: loads, plays, saves/restores, parameter automation, offline bounce sounds the same as real time.

## Interfaces and files

Modify: `apps/guitar-speech/plugin/CMakeLists.txt` (formats, App Group entitlements), `IPlatformPaths` Apple implementation, state serialisation, editor layout.
Create: `docs/qa/hosts.md`, state migration tests.

## Tasks

- [ ] Mac AUv3 target embedded in the Mac app; entitlements and App Group. Deliver.
- [ ] App Group paths for app and extensions; refresh on open; tests with a fake container. Deliver.
- [ ] State save/restore and migration tests (round-trip old and new state blobs). Deliver.
- [ ] Host matrix pass; fix what fails; record results. Deliver.

## Acceptance criteria

- [ ] State round-trip and migration tests pass.
- [ ] Offline render of a fixed input through the plugin equals the real-time render (test with the JUCE plugin host or a render harness).
- [ ] Host matrix results recorded in `docs/qa/hosts.md`.
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Logic on the Mac: insert Guitar Speech (AUv3) on a guitar track, pick a kit and a rig, save, reopen.
2. GarageBand and AUM on the iPhone: same.
3. Import a kit in the app; open the plugin in a host and find it there.

## Risks and notes

- Some Mac hosts don't load AUv3 well; that's why AU v2/VST3 belong to a later direct-download channel.

## Open questions

- None yet.
