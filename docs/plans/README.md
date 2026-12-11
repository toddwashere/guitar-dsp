# Plans

The work queue for people and AI agents. Rules for agents: [AGENTS.md](../../AGENTS.md). Decisions already made: [DECISIONS.md](DECISIONS.md). New plans use [PLAN-TEMPLATE.md](PLAN-TEMPLATE.md).

**Priorities** live in the "Guitar Speech and Fret Bard roadmap" Sheet (https://claude.ai/artifact/G24fjDuXfoABjLRWd1hmto): every roadmap item with ID, phase, priority, size and dependencies. This file lists only items that have a written plan.

**Statuses:** Draft (being discussed) · Approved (Todd approved it; Fabrica can start once dependencies are Done) · In progress · In review · Done.

**Approved 2026-12-07 (D52):** every plan in groups 1–5 below, except B05, F15 and G02 (deferred). **Fabrica** runs them from its board (card IDs in the table) with local delivery: each card lands on local `main` as soon as it passes the gate and review.

## Plan groups and order

| Group | Items | State |
|---|---|---|
| 1. Foundation | F01, F02, F03, F05 (F04 already done) | Approved |
| 2. Rebrand | B01–B04 (B05 later, D43) | Approved |
| 3. Restructure | F06, F07, F08, F11 (F15 deferred, D45) | Approved |
| 4. iPhone experience | G24 (+ G03, SimpleView split), G25 (G02 deferred until the iRig arrives) | Approved |
| 5. Detection and theory | F09, F10, T01–T03, Q08, Q09 | Approved |
| 6. Core sound | G08–G10 rig engine, effects, editor, NAM; G05 kit player v2; G07 looper; G12 talk box | Approved 2026-12-07 |
| 7. Detection quality | Q10 single notes, Q11 chords, R05/R06 Guitar Live Notes (R07 held) | Approved 2026-12-07 |
| 8. Get it to real users | G22 TestFlight (Beta 0 after B03 + G25), G21 AUv3, L02 privacy and store rules, Q05 diagnostics, Q06 device checklists, G06 kit library (F14, G15 later) | Approved 2026-12-07 |
| 9. Websites | `guitar-speech-web` W01 (static V1), `fret-bard-web` FW01 (coming soon); plans live in those repos | Approved 2026-12-07 |
| 10. Automated QA | Q13 (with Q01–Q04, K02): render sweep, real-time safety, listening regression, fuzzing, app and plugin smoke tests, screen checks, licence ledger, QA report with bug cards | Approved 2026-12-07 |

## Plans

| ID | Plan | Status | Depends on | Branch | Fabrica card |
|---|---|---|---|---|---|
| F01 | [Phase 0 cleanup](F01-phase0-cleanup.md) | Done | | `F01-phase0-cleanup` | gds-003 |
| F02 | Plan scaffolding (this folder, AGENTS.md, DECISIONS.md) | Done | | |  |
| F03 | [Local CI script and plan lint](F03-ci.md) | Approved | F01 | `F03-local-ci` | gds-004 |
| F04 | Kit player in the repo | Done (KeyedPlayer, PackStore already committed) | | |  |
| F05 | [Keep big binaries lean (Git LFS)](F05-lean-binaries.md) | Approved | F01 | `F05-lean-binaries` | gds-005 |
| B01, B04 | [Brand update: docs and wordmark](B01-B04-brand-update.md) | Done | | `B01-brand-update` | gds-006 |
| B02 | [Name and trademark check](B02-name-check.md) | Done | | `B02-name-check` | gds-007 |
| B03 | [Rename to Guitar Speech in the apps](B03-rename-in-code.md) | Approved | F01 | `B03-rename-in-code` | gds-008 |
| B05 | Landing page | Later (D43) | | |  |
| F06 | [Folder restructure (pure move)](F06-folder-restructure.md) | Approved | F01, F03, B03 | `F06-folder-restructure` | gds-009 |
| F07 | [Engine modules (golden renders first)](F07-engine-modules.md) | Approved | F06 | `F07a-golden-renders`, then `F07b`… | gds-010 |
| F08 | [Platform interfaces](F08-platform-interfaces.md) | Approved | F06 (alongside F07 after F07b) | `F08-platform-interfaces` | gds-011 |
| F11 | [`.gspeak` format contract](F11-gspeak-format-contract.md) | Approved | F06 | `F11-gspeak-format` | gds-012 |
| F15 | Per-app switches | Deferred until Fret Bard (D45) | | |  |
| G24 (+G03) | [iPhone UI fix pass and native feel](G24-iphone-ui-native-feel.md) | Approved (needs Todd's walkthrough list) | F06 | `G24a-ui-walkthrough`, then `G24b`… | gds-013 |
| G25 | [Onboarding and feedback safety](G25-onboarding-feedback-safety.md) | Approved | G25a: none (today's layout); G25b: F06 (G24b preferred) | `G25a-feedback-safety`, then `G25b-onboarding` | gds-014 |
| G26 | [Playing feedback (Todd's 2026-12-10 list)](G26-playing-feedback.md) | In progress | G25a | `G26-playing-feedback` | gds-014 (with G25) |
| G02 | Latency measurement | Deferred until the iRig arrives | | |  |
| T01, T03 | [music-theory-core: shared data and test vectors](T01-T03-theory-kit-data.md) | Approved | | in `~/GIT/music-theory-core`: `T01-data-and-vectors` | mtc-002 |
| T01b | guitar-dsp adds music-theory-core as a submodule (in the T01 plan) | Approved (after T01) | T01, F01 | `T01b-theory-submodule` | gds-015 |
| T02 | helpcalc reads the JSON (in the helpcalc repo; see the T01 plan) | Approved (after T01) | T01 | in helpcalc |  |
| Q08, Q09 | [Detection benchmark and accuracy targets](Q08-Q09-detection-benchmark.md) | Q08a + Q09 Done; Q08b (guided recorder) to come | F01 | `Q08a-benchmark-harness` | gds-016 |
| F09 | [Port the fast lane to C++](F09-listen-fast-lane-cpp.md) | Approved | F06, F08, Q08a preferred | `F09-listen-fast-lane` | gds-017 |
| F10 | [Port fretboard, chord shapes and takes to C++](F10-takes-fretboard-cpp.md) | Approved | F09 | `F10-takes-fretboard` | gds-018 |
| G08–G10 | [Rig engine, effect blocks, rig editor and NAM](G08-G10-rig-engine.md) | Approved | F07b, F11; G09 also G24c | `G08a-rig-format-and-blocks`, then `G08b`, `G10a`, `G10b`, `G09`, `G08c` | gds-031 |
| G05 | [Kit player v2: finish and harden](G05-kit-player-v2.md) | Approved | F07e, F09, Q08a | `G05-kit-player-v2` | gds-032 |
| G07 | [Capture and loop: a real looper](G07-capture-loop.md) | Approved | F07f; F10 for saving | `G07a-looper-core`, then `G07b`… | gds-033 |
| G12 | [Digital talk box](G12-talk-box.md) | Approved | G08a; G12b also G25 | `G12a-vowel-talk-box`, then `G12b-mic-talk-box` | gds-034 |
| Q10 | [Single-note detection to target](Q10-note-detection.md) | Approved | F09, Q08a | `Q10a-note-baseline`, then one per fix | gds-035 |
| Q11 | [Theory-informed chord detection](Q11-chord-detection.md) | Approved | F09, Q08a, T01b | `Q11a-chord-baseline`, then `Q11b`… | gds-036 |
| R05, R06 | [Guitar Live Notes: operating point and saved-take transcription](R05-R07-live-notes-model.md) | Approved (R06b after G07d and F10) | gln-002, Q08a | in `~/GIT/guitar-live-notes`: `R05-operating-point`, `R06a-offline-transcription`; here: `R06b-take-transcription` | gln-004 (R05, R06a), gds-037 (R06b) |
| R07 | Live model-assisted pitch (in the R05–R07 plan) | Held until Q10's final report | Q10 | | |
| G01, G04 | iOS app shell; Mac app and AU on the new structure | Covered by F06, F07, G24, G25 (D58) | | | |
| K01 | [Content licence policy](K01-content-licence.md) | Approved | | `K01-content-licence` | gds-025 |
| G22 | [TestFlight beta pipeline](G22-testflight-beta.md) | Approved | B03, G25 (Beta 0); L02, Q05, Q06, G06 (external) | `G22a-release-script`, then `G22b`… | gds-038 |
| G21 | [AUv3 on Mac and iPhone, tested in real hosts](G21-auv3-mac-ios.md) | Approved | F06, F07, B03 | `G21-auv3` | gds-039 |
| L02 | [Privacy policy and App Store privacy rules](L02-privacy-and-store-rules.md) | Approved | | `L02-privacy` | gds-026 |
| Q05 | [Crash reports and diagnostics (swappable)](Q05-diagnostics.md) | Approved | F08 | `Q05-diagnostics` | gds-040 |
| Q06 | [Manual device checklists](Q06-device-checklists.md) | Done | | `Q06-device-checklists` | gds-027 |
| G06 | [Kit library: every kit bundled](G06-kit-library.md) | Approved | F05, F11; G24c for the browser | `G06a-bundle-all-kits`, then `G06b-kit-browser` | gds-041 |
| Q13 (Q01–Q04, K02) | [Automated QA that runs without Todd](Q13-automated-qa.md) | Approved | per step: F03, F07a/b, F09, Q08a, F11, F05, G24b/c | `Q13a-render-sweep`, then `Q13b`… | gds-042 |
| F14, G15 | Live/Songs to JUCE; set mode and foot control | Later (after the first beta) | | | |

**CI is local only** (`scripts/ci/local.sh`, D39). Nothing runs on GitHub Actions. `RUNNER-PROMPT.md` is the older single-agent runner; Fabrica replaces it (D52).

Earlier plans and designs: `docs/superpowers/plans/`, `docs/superpowers/specs/`.
