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

## Plans

| ID | Plan | Status | Depends on | Branch | Fabrica card |
|---|---|---|---|---|---|
| F01 | [Phase 0 cleanup](F01-phase0-cleanup.md) | Approved | | `F01-phase0-cleanup` | gds-003 |
| F02 | Plan scaffolding (this folder, AGENTS.md, DECISIONS.md) | Done | | |  |
| F03 | [Local CI script and plan lint](F03-ci.md) | Approved | F01 | `F03-local-ci` | gds-004 |
| F04 | Kit player in the repo | Done (KeyedPlayer, PackStore already committed) | | |  |
| F05 | [Keep big binaries lean (Git LFS)](F05-lean-binaries.md) | Approved | F01 | `F05-lean-binaries` | gds-005 |
| B01, B04 | [Brand update: docs and wordmark](B01-B04-brand-update.md) | Approved | | `B01-brand-update` | gds-006 |
| B02 | [Name and trademark check](B02-name-check.md) | Approved | | `B02-name-check` | gds-007 |
| B03 | [Rename to Guitar Speech in the apps](B03-rename-in-code.md) | Approved | F01 | `B03-rename-in-code` | gds-008 |
| B05 | Landing page | Later (D43) | | |  |
| F06 | [Folder restructure (pure move)](F06-folder-restructure.md) | Approved | F01, F03, B03 | `F06-folder-restructure` | gds-009 |
| F07 | [Engine modules (golden renders first)](F07-engine-modules.md) | Approved | F06 | `F07a-golden-renders`, then `F07b`… | gds-010 |
| F08 | [Platform interfaces](F08-platform-interfaces.md) | Approved | F06 (alongside F07 after F07b) | `F08-platform-interfaces` | gds-011 |
| F11 | [`.gspeak` format contract](F11-gspeak-format-contract.md) | Approved | F06 | `F11-gspeak-format` | gds-012 |
| F15 | Per-app switches | Deferred until Fret Bard (D45) | | |  |
| G24 (+G03) | [iPhone UI fix pass and native feel](G24-iphone-ui-native-feel.md) | Approved (needs Todd's walkthrough list) | F06 | `G24a-ui-walkthrough`, then `G24b`… | gds-013 |
| G25 | [Onboarding and feedback safety](G25-onboarding-feedback-safety.md) | Approved | F06 (G24b preferred) | `G25-onboarding` | gds-014 |
| G02 | Latency measurement | Deferred until the iRig arrives | | |  |
| T01, T03 | [music-theory-core: shared data and test vectors](T01-T03-theory-kit-data.md) | Approved | | in `~/GIT/music-theory-core`: `T01-data-and-vectors` | mtc-002 |
| T01b | guitar-dsp adds music-theory-core as a submodule (in the T01 plan) | Approved (after T01) | T01, F01 | `T01b-theory-submodule` | gds-015 |
| T02 | helpcalc reads the JSON (in the helpcalc repo; see the T01 plan) | Approved (after T01) | T01 | in helpcalc |  |
| Q08, Q09 | [Detection benchmark and accuracy targets](Q08-Q09-detection-benchmark.md) | Approved | F01 | `Q08a-benchmark-harness` | gds-016 |
| F09 | [Port the fast lane to C++](F09-listen-fast-lane-cpp.md) | Approved | F06, F08, Q08a preferred | `F09-listen-fast-lane` | gds-017 |
| F10 | [Port fretboard, chord shapes and takes to C++](F10-takes-fretboard-cpp.md) | Approved | F09 | `F10-takes-fretboard` | gds-018 |

**CI is local only** (`scripts/ci/local.sh`, D39). Nothing runs on GitHub Actions. `RUNNER-PROMPT.md` is the older single-agent runner; Fabrica replaces it (D52).

Earlier plans and designs: `docs/superpowers/plans/`, `docs/superpowers/specs/`.
