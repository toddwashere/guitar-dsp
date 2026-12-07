# AGENTS.md: clean-worktree Whisper model requirement — factory report
Card: gds-021 · Branch: `factory/gds-021-retro-change-agents-md-states-the-clean` · Lane: express · Preview: not available

## What changed and why
The agent rules now say that a fresh worktree lacks the Whisper model the Mac app needs, so build commands should leave asset fetching on unless an earlier step provides it. This stops a repeat of gds-001, which parked with nothing delivered.

## What to check
- [ ] Read the new paragraph under "Build and test (Mac)" in AGENTS.md.
- [ ] Look at gds-028: a test command failed once and passed on retry during the first self-check.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---|---|
| self-check | pass | 1 | full suite, 1162.6s; slowest tests unavailable (no per-test durations) |
| flaky-test | fail (soft) | 0 | failed then passed on retry; quarantined in gds-028 |
| test-integrity, references, dependencies, scope | pass | 1 | |
| push | pass | 0 | local only |

Blind tests: off
Break-it: off

## Fixed
none

## Found, not fixed (with reasons)
none

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
- One test command was flaky in the first self-check (gds-028).

## Soft gates
preview: skipped (preview is off)

## How to try it
`git checkout factory/gds-021-retro-change-agents-md-states-the-clean`, then `python3 -m unittest discover -s scripts/tests` (criteria 1-3).

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| flaky-test (optional) | soft | fail | 0 | flaky fail-then-pass during self-check command failure 05a8867372f9c768 |
| blind-tests (optional) | hard | pass | 1 |  |
| test-integrity (optional) | hard | pass | 1 |  |
| scope (optional) | soft | pass | 1 |  |
| references (optional) | hard | pass | 1 |  |
| dependencies (optional) | hard | pass | 1 |  |
| self-check | hard | pass | 1 | test-selection: requested=full effective=full changed=3 selected=unknown fallback=none head=c1f2cd9f81709e4f9ea2821daf955346dabda27b waited 10m for a test slot |
| push | hard | pass | 0 | 097e78719d600a9f8a307be347c893d242732d74 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | AGENTS.md section "## 3. Build and test (Mac)" contains, directly after the "Sanitizer build:" line, a paragraph stating that fresh worktre… | not-run | — |  |
| 2 | No command in the AGENTS.md `## Commands` table contains `GUITAR_DSP_AUTO_FETCH_ASSETS=OFF`, and a test fails if one is added. | not-run | — |  |
| 3 | The existing `## Commands` table parsing still passes: every existing test in `scripts/tests/test_agents_commands.py` stays green and the t… | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing
