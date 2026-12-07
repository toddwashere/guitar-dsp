# Plans

The work queue for people and AI agents. Rules for agents: [AGENTS.md](../../AGENTS.md). Decisions already made: [DECISIONS.md](DECISIONS.md). New plans use [PLAN-TEMPLATE.md](PLAN-TEMPLATE.md).

**Priorities** live in the "Guitar Speech and Fret Bard roadmap" Sheet (https://claude.ai/artifact/G24fjDuXfoABjLRWd1hmto): every roadmap item with ID, phase, priority, size and dependencies. This file lists only items that have a written plan.

**Statuses:** Draft (being discussed) · Ready (an agent can start once dependencies are Done) · In progress · In review · Done.

## Plan groups and order

| Group | Items | State |
|---|---|---|
| 1. Foundation | F01, F02, F03, F05 (F04 already done) | Plans written |
| 2. Rebrand | B01–B05 | Next to discuss |
| 3. Restructure | F06, F07, F08, F11, F15 | To discuss |
| 4. iPhone experience | G24, G25, G03, G02 | To discuss |
| 5. Detection and theory | F09, F10, T01–T03, Q08, Q09 | To discuss |

## Plans

| ID | Plan | Status | Depends on | Branch |
|---|---|---|---|---|
| F01 | [Phase 0 cleanup](F01-phase0-cleanup.md) | Ready | Todd commits his Talk composer work | `F01-phase0-cleanup` |
| F02 | Plan scaffolding (this folder, AGENTS.md, DECISIONS.md) | Done | | |
| F03 | [CI: required checks and plan lint](F03-ci.md) | Ready | F01 | `F03-ci` |
| F04 | Kit player in the repo | Done (KeyedPlayer, PackStore already committed) | | |
| F05 | [Keep big binaries lean (Git LFS)](F05-lean-binaries.md) | Ready | F01 | `F05-lean-binaries` |

Earlier plans and designs: `docs/superpowers/plans/`, `docs/superpowers/specs/`.
