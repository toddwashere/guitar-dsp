# G22: TestFlight beta pipeline (Beta 0 internal, then external)

**Status:** Approved
**Roadmap item:** G22 · **Size:** M · **App:** Guitar Speech
**Depends on:** B03 (name and bundle IDs), G25 (feedback safety) for Beta 0; L02, Q05, Q06, G06 for the external beta · **Branch:** `G22a-release-script`, then `G22b`…

## Goal

Getting a build of `main` onto testers' iPhones and Macs is one local command, so Todd and a few friends always play the newest good version, and an external beta can open as soon as the supporting pieces land.

## Context

- iPhone build: JUCE standalone app with the AUv3 inside (D44); Mac: standalone app and AU, plus the AUv3 from G21.
- Bundle IDs (D66): `com.toddbfisher.guitarspeech` (the app on iPhone and Mac, one App Store record with universal purchase), `com.toddbfisher.guitarspeech.auv3` (the AUv3 extension, same ID on iPhone and Mac), `com.toddbfisher.guitarspeech.component` (Mac AU v2, development and direct-download builds only), `com.toddbfisher.guitarspeech.lab` (GS Lab, never shipped); Fret Bard: `com.toddbfisher.fretbard` (D66). The App Store record "Guitar Speech Talking Synth" (D65) covers iPhone and Mac.
- Todd has an **individual** Apple Developer account and sets up App Store Connect, certificates, identifiers and the App Group himself (Manual checks).
- CI is local only (D39): uploads run on Todd's Mac, never on GitHub.

## Decisions already made (don't re-decide)

- D59 (Todd, 2026-12-07): **Beta 0 is internal TestFlight right after B03 and G25**, before the restructure and UI work finish. External TestFlight follows once L02, Q05, Q06 and G06 land and the core sound work is usable.
- D59: Mac and iPhone both go through TestFlight and, later, the App Store; the Mac plugin ships as an AUv3 inside the Mac app on that channel. A direct-download channel (website, VST3/CLAP/AU installers) is planned with the website group, not here.
- Secrets (App Store Connect API key, signing identities) live in Todd's Keychain or a git-ignored local file, never in the repo.

## Scope

**In:** `scripts/release/` to archive, sign, upload iPhone and Mac builds to TestFlight; version and build numbering; release notes from the plan log; a release checklist that links Q06; beta app information text.
**Out:** App Store submission and screenshots (G23), the direct-download channel, any GitHub-hosted automation.

## Requirements

1. `scripts/release/testflight.sh [ios|mac|all] [--internal|--external]`: runs the local gate (`scripts/ci/local.sh --quick` once F03 exists), archives with `xcodebuild`, exports with an `ExportOptions.plist` for App Store Connect, uploads (App Store Connect API key from the Keychain or `~/.config/guitar-speech/asc.env`, never committed), and prints the build number and the TestFlight link.
2. Version: marketing version from one file (`VERSION`); build number = `git rev-list --count HEAD` so every upload is unique and traceable to a commit; the commit hash is shown in Settings > About.
3. Refuses to run with uncommitted changes or when not on `main` (override flag for testing).
4. Release notes: generated from `docs/plans/LOG.md` / commits since the last uploaded build, editable before upload.
5. `docs/release/beta.md`: beta app description, what to test, feedback email, the "What to Test" text per build, and the internal tester list process (TestFlight groups).
6. External beta readiness checklist in the same doc: privacy policy URL live (L02), App Privacy answers entered, export compliance set, Q06 checklist run on the build, crash reporting on (Q05).

## Interfaces and files

Create: `scripts/release/testflight.sh`, `scripts/release/ExportOptions-ios.plist`, `scripts/release/ExportOptions-mac.plist`, `VERSION`, `docs/release/beta.md`.
Modify: CMake/Xcode settings for version and build number, `.gitignore` (local release secrets), Settings > About (version, build, commit).

## Tasks

- [ ] G22a. Version and build numbering; About shows version, build, commit. Deliver.
- [ ] G22b. Release script for iPhone with a `--dry-run` that archives and exports without uploading (testable without credentials). Deliver.
- [ ] G22c. Mac (app + AUv3) in the same script once G21 lands. Deliver.
- [ ] G22d. `docs/release/beta.md` and the external readiness checklist. Deliver.

## Acceptance criteria

- [ ] `testflight.sh ios --dry-run` produces a signed-for-upload archive and `.ipa` locally (when Todd's signing is set up) or fails with a clear message naming the missing setup step.
- [ ] Build numbers increase with every commit; About shows the commit.
- [ ] No secret, key or team-specific private value is committed (reviewer checks; a test greps for key patterns).
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. One-time setup: the App Store Connect record (done: one record for iPhone and Mac); App IDs for the app, the AUv3 extensions and GS Lab; an App Group (e.g. `group.com.toddbfisher.guitarspeech`); an App Store Connect API key saved locally as `docs/release/beta.md` says.
2. Run `scripts/release/testflight.sh ios --internal`, install from TestFlight, play.
3. Add a few friends as internal testers.

## Risks and notes

- Individual accounts show your personal name as the seller; switching to an organisation later is possible (Apple supports moving to an organisation account or transferring apps).

## Open questions

- None yet.
