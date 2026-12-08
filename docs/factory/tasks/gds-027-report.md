# Q06: Manual device checklists — factory report
Card: gds-027 · Branch: `factory/gds-027-q06-manual-device-checklists` · Lane: full · Preview: not available

## What changed and why
Added short smoke and longer external-beta device checklists, a one-time-check list, and a script that creates a build-stamped results file without overwriting prior results. The checklists cover audio routes, interruptions, hosts, tone, AI consent, diagnostics, and the manual checks from the approved plans. Actual device execution was not run; it remains Todd's manual check.

## What to check
- [ ] Run `scripts/qa/new-results.sh smoke --device "<your iPhone>"` and confirm the header and checklist copy are useful.
- [ ] Run the smoke checklist once on Beta 0 and trim anything that takes too long.
- [ ] Confirm the full checklist's host, audio-route, interruption, tone, consent, and diagnostics rows match the current builds.
- [ ] Confirm Q13.1 is appropriately recorded as a one-time read of the first QA report.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---|---|
| blind-tests | pass | 5 | No blind-test changes required. |
| test-integrity | pass | 5 |  |
| scope | fail (soft) | 5 | `docs/plans/README.md` is the required Approved → Done plan-index update; Fabrica still reports it as unplanned. |
| references | pass | 5 |  |
| dependencies | pass | 5 |  |
| self-check | pass | 5 | Full configured Release and sanitizer gate passed; 951.954s, 34 Python tests and C++ suites green. |
| push | pass | 0 | Prepared local branch at `fa85006`. |
| preview | skipped | 0 | Preview is off for this project. |

## Fixed
- Added the missing `Q13.1` one-time checklist entry found by the post-rebase lint gate.
- Resolved the rebase conflicts in `AGENTS.md` and `docs/plans/README.md`, preserving newer main content and Q06's lint/status updates.

## Found, not fixed (with reasons)
- None.

## Conflicts for you to decide
- None.

## Declined as out of scope
- None.

## Noticed, pre-existing
- Fabrica's scope check classifies the required `docs/plans/README.md` status update as unplanned.
- Fabrica could not report per-test durations because the runner emitted none.

## Soft gates
- Preview skipped because preview is disabled.

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| blind-tests (optional) | hard | pass | 5 |  |
| test-integrity (optional) | hard | pass | 5 |  |
| scope (optional) | soft | fail | 5 | docs/plans/README.md |
| references (optional) | hard | pass | 5 |  |
| dependencies (optional) | hard | pass | 5 |  |
| self-check | hard | pass | 5 | test-selection: requested=full effective=full changed=10 selected=unknown fallback=none head=7afaee412826dd7f001956913ccf2b9a86255876 |
| push | hard | pass | 0 | fa850062628725156adfb657bbe319488faca1bd |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

The approved plan's seven acceptance criteria are implemented and exercised by the passing `scripts/tests` lint gate. The configured yolo project intentionally skips independent review and verify stages; actual device checks are not run by the factory.

## How to try it
```bash
git checkout factory/gds-027-q06-manual-device-checklists
true
scripts/qa/new-results.sh smoke --device "<your iPhone>"
```
Review acceptance criteria 1–7 in `docs/factory/tasks/gds-027-plan.md`. The app dev command is `true`; there is no browser preview.
