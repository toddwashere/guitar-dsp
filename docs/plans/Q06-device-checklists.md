# Q06: Manual device checklists

**Status:** Approved
**Roadmap item:** Q06 · **Size:** S · **App:** Both
**Depends on:** none (grows as features land) · **Branch:** `Q06-device-checklists`

## Goal

Before any build goes to testers, Todd can run a short, clear checklist on real devices in about 15 minutes, and a longer one before an external beta, so what automated tests can't catch (audio routes, hardware, hosts, feel) is still checked every time.

## Context

- Direction doc §9: manual checks on real devices for latency, plugging hardware, pedals, feedback with the built-in mic, and tone; a human listening review gates sound changes.
- Each plan's "Manual checks (for Todd)" section is the raw material.
- G21 adds the host matrix (`docs/qa/hosts.md`).

## Decisions already made (don't re-decide)

- Checklists are Markdown in the repo, not a tool; results are recorded per build.
- External betas need the full checklist run on the uploaded build (G22).

## Scope

**In:** quick smoke checklist (every internal build); full checklist (external betas); results template; a short script that creates a results file for the current build; links from G22's release doc.
**Out:** automated UI tests, latency measurement (G02).

## Requirements

1. `docs/qa/smoke.md` (about 15 minutes): install from TestFlight, first launch and onboarding, feedback rule with speaker and headphones, play three kits, Talk, one rig, record and loop, plugin loads in one host, no crash.
2. `docs/qa/full.md`: everything in smoke plus audio routes (wired headphones, USB interface, Bluetooth warning, unplugging mid-play), interruptions (phone call, Siri, other audio apps), background and foreground, low battery mode, all kit categories, all factory rigs, looper with pedal, host matrix (G21), tone listening check, CPU and memory glance, the AI consent flow (L02), "Send diagnostics" (Q05).
3. Each item: steps, expected result, pass/fail/notes column.
4. `scripts/qa/new-results.sh [smoke|full]` copies the template to `docs/qa/results/<version>-<build>-<smoke|full>.md` with device and build filled in.
5. Plans that add user-visible features add their manual checks to the right checklist (AGENTS.md note added).

## Interfaces and files

Create: `docs/qa/smoke.md`, `docs/qa/full.md`, `docs/qa/results/.gitkeep`, `scripts/qa/new-results.sh`.
Modify: `AGENTS.md` (one line: add manual checks to `docs/qa/` checklists), `docs/release/beta.md` link (G22).

## Tasks

- [ ] Write both checklists from the existing plans' manual checks; results template and script; AGENTS.md line.

## Acceptance criteria

- [ ] Script creates a results file with build info (test in `scripts/tests`).
- [ ] Every Approved plan's manual checks appear in a checklist or are marked as one-time.
- [ ] Second-agent review approves.

## Manual checks (for Todd)

1. Run the smoke checklist once on Beta 0; trim anything that takes too long.

## Risks and notes

- Keep the smoke list short or it won't get run.

## Open questions

- None yet.
