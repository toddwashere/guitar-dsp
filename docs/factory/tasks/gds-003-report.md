# F01: Phase 0 cleanup — factory report
Card: gds-003 · Branch: `factory/gds-003-f01-phase-0-cleanup` · Lane: full · Preview: not available

## What changed and why
The repository is now ready for the next restructure: automatic GitHub Actions triggers are disabled, legacy audio is stored under `assets/audio/legacy/`, local build and scratch output is ignored, and the README reflects the current Mac, AU, iPhone, and kit workflow. The cleanup also adds guard tests and preserves the operator notes that were moved out of the shortened README.

## What to check
- [ ] Confirm the standalone opens and Sing, Talk, and Synth still play.
- [ ] Load the AU in Logic and confirm it appears and plays.
- [ ] Check that `ci.yml` can only be started with `workflow_dispatch`.
- [ ] Check the README quick-start commands and links.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---:|---|
| blind-tests | pass | 3 | No uncovered criteria reported. |
| test-integrity | pass | 3 | Clean after correcting the earlier unrelated deleted-file detection. |
| scope | soft fail | 3 | `docs/operator-notes.md` and `scripts/tests/test_agents_commands.py` are reported as outside the executable plan file list; both are directly related to preserving operator documentation and updating the lint guard. |
| references | pass | 3 | Earlier missing runtime Piper paths were re-homed as documented runtime-fetched files. |
| dependencies | pass | 3 |  |
| self-check | pass | 3 | Full Release and sanitizer Debug gate passed; 1,322.758 seconds, no failing tests. |
| evals | pass | 0 | No affected eval cases. |
| push | pass | 0 | Prepared locally at `e7d92648f950de919a7497558f1968586db17178`. |
| preview | skipped | 0 | Preview is off for this project. |

## Fixed
- Review finding f1: moved the dropped README operator material into `docs/operator-notes.md` and linked it from the README.
- Review finding f2: made the root-audio guard cover the full `.aif*` filename family.
- Corrected the tracked `.clone/` test copy handling and updated the plan/report guards.

## Found, not fixed (with reasons)
none

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
- Review nit f3: a duplicate `build-asan/` assertion and incomplete brit-2 documentation assertion in the new guard test. This is a minor test-quality concern and does not affect the acceptance criteria.
- Review finding f4: some guard assertions pin literal README wording. This is a minor maintainability concern and preserves the current plan's required project wording.

## Soft gates
Preview was skipped because the project preview setting is off. The scope soft gate reports the two directly related support-file changes listed above.

## Verification evidence
## Verification evidence

Trust: 30/100 (Low) · gates 10/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| blind-tests (optional) | hard | pass | 3 |  |
| test-integrity (optional) | hard | pass | 3 |  |
| scope (optional) | soft | fail | 3 | docs/operator-notes.md scripts/tests/test_agents_commands.py |
| references (optional) | hard | pass | 3 |  |
| dependencies (optional) | hard | pass | 3 |  |
| self-check | hard | pass | 3 | test-selection: requested=full effective=full changed=14 selected=unknown fallback=none head=1d12e0af2f0f570c2d241dc24ee72cbdd84d4d1a |
| push | hard | pass | 0 | e7d92648f950de919a7497558f1968586db17178 |
| preview (optional) | soft | skipped | 0 | preview is off |
| review:craftsman | hard | not-run | — |  |
| review:product | hard | not-run | — |  |
| review:security | hard | not-run | — |  |
| review:ops | hard | not-run | — |  |
| review:crossmodel | hard | not-run | — |  |
| verify | hard | not-run | — |  |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | CI workflow trigger | not-run | — |  |
| 2 | Root audio and legacy MP3 paths | not-run | — |  |
| 3 | Build and scratch ignore rules | not-run | — |  |
| 4 | Release and sanitizer test gate | not-run | — |  |
| 5 | Current README and links | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 2, nit 0

### Gaps

- verify.json: missing

## How to try it
```bash
git checkout factory/gds-003-f01-phase-0-cleanup
true
```
The project has no browser dev server. Review acceptance criteria 1–5 in `docs/plans/F01-phase0-cleanup.md`; run the Release and sanitizer commands in `AGENTS.md` for a fresh local verification, then perform the standalone and Logic checks listed above.
