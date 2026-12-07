# Plans

The work queue for people and AI agents. Rules for agents: [AGENTS.md](../../AGENTS.md). Decisions already made: [DECISIONS.md](DECISIONS.md). New plans use [PLAN-TEMPLATE.md](PLAN-TEMPLATE.md).

**Priorities** live in the "Guitar Speech and Fret Bard roadmap" Sheet (https://claude.ai/artifact/G24fjDuXfoABjLRWd1hmto): every roadmap item with ID, phase, priority, size and dependencies. This file lists only items that have a written plan.

**Statuses:** Draft (being discussed) · Ready (an agent can start once dependencies are Done) · In progress · In review · Done.

## Plan groups and order

| Group | Items | State |
|---|---|---|
| 1. Foundation | F01, F02, F03, F05 (F04 already done) | Plans written |
| 2. Rebrand | B01–B04 (B05 later, D43) | Plans written |
| 3. Restructure | F06, F07, F08, F11 (F15 deferred, D45) | Plans written |
| 4. iPhone experience | G24 (+ G03, SimpleView split), G25 (G02 deferred until the iRig arrives) | Plans written |
| 5. Detection and theory | F09, F10, T01–T03, Q08, Q09 | Plans written |

## Plans

| ID | Plan | Status | Depends on | Branch |
|---|---|---|---|---|
| F01 | [Phase 0 cleanup](F01-phase0-cleanup.md) | Ready | Todd commits his Talk composer work | `F01-phase0-cleanup` |
| F02 | Plan scaffolding (this folder, AGENTS.md, DECISIONS.md) | Done | | |
| F03 | [Local CI script and plan lint](F03-ci.md) | Ready | F01 | `F03-local-ci` |
| F04 | Kit player in the repo | Done (KeyedPlayer, PackStore already committed) | | |
| F05 | [Keep big binaries lean (Git LFS)](F05-lean-binaries.md) | Ready | F01 | `F05-lean-binaries` |
| B01, B04 | [Brand update: docs and wordmark](B01-B04-brand-update.md) | Ready | | `B01-brand-update` |
| B02 | [Name and trademark check](B02-name-check.md) | Ready | | `B02-name-check` |
| B03 | [Rename to Guitar Speech in the apps](B03-rename-in-code.md) | Ready | F01 | `B03-rename-in-code` |
| B05 | Landing page | Later (D43) | | |
| F06 | [Folder restructure (pure move)](F06-folder-restructure.md) | Ready | F01, F03, B03 | `F06-folder-restructure` |
| F07 | [Engine modules (golden renders first)](F07-engine-modules.md) | Ready | F06 | `F07a-golden-renders`, then `F07b`… |
| F08 | [Platform interfaces](F08-platform-interfaces.md) | Ready | F06 (alongside F07 after F07b) | `F08-platform-interfaces` |
| F11 | [`.gspeak` format contract](F11-gspeak-format-contract.md) | Ready | F06 | `F11-gspeak-format` |
| F15 | Per-app switches | Deferred until Fret Bard (D45) | | |
| G24 (+G03) | [iPhone UI fix pass and native feel](G24-iphone-ui-native-feel.md) | Ready (needs Todd's walkthrough list) | F06 | `G24a-ui-walkthrough`, then `G24b`… |
| G25 | [Onboarding and feedback safety](G25-onboarding-feedback-safety.md) | Ready | F06 (G24b preferred) | `G25-onboarding` |
| G02 | Latency measurement | Deferred until the iRig arrives | | |
| T01, T03 | [music-theory-core: shared data and test vectors](T01-T03-theory-kit-data.md) | Ready | | in `~/GIT/music-theory-core`: `T01-data-and-vectors` |
| T01b | guitar-dsp adds music-theory-core as a submodule (in the T01 plan) | Ready after T01 | T01, F01 | `T01b-theory-submodule` |
| T02 | helpcalc reads the JSON (in the helpcalc repo; see the T01 plan) | Ready after T01 | T01 | in helpcalc |
| Q08, Q09 | [Detection benchmark and accuracy targets](Q08-Q09-detection-benchmark.md) | Ready | F01 | `Q08a-benchmark-harness` |
| F09 | [Port the fast lane to C++](F09-listen-fast-lane-cpp.md) | Ready | F06, F08, Q08a preferred | `F09-listen-fast-lane` |
| F10 | [Port fretboard, chord shapes and takes to C++](F10-takes-fretboard-cpp.md) | Ready | F09 | `F10-takes-fretboard` |

**CI is local only** (`scripts/ci/local.sh`, D39). Nothing runs on GitHub Actions.

Earlier plans and designs: `docs/superpowers/plans/`, `docs/superpowers/specs/`.
