# Onboarding: wire the local CMake gate and reconcile the existing Actions workflow — factory report
Card: gds-002 · Branch: `factory/gds-002-onboarding-wire-the-local-cmake-gate-and` · Lane: full · Preview: not available

## What changed and why
AGENTS.md now ends with a `## Commands` table that Fabrica reads as this repo's local merge gate: submodule install, a
Release build, a Python lint, and a Test that runs the Release suite and then the ASan/UBSan Debug suite. A new
`scripts/dev/init_submodules.sh` clones JUCE, Catch2 and whisper.cpp from the primary checkout's local objects, so a
fresh worktree is ready in about 25 seconds without the network. Nothing on GitHub changed, and the workflow files are
untouched.

## What to check
- [ ] Read the new `## Commands` section at the end of AGENTS.md; §1–§10 are unchanged.
- [ ] Delete the temporary `/Users/user/GIT/guitar-dsp/.fabrica.json`, then run `fabrica jobs run baseline --project guitar-dsp --force` so the stored baseline uses the committed AGENTS.md gate (criterion 9).
- [ ] Note that the gate takes about 30 minutes cold (Typecheck 458 s plus Test 1267 s in a clean worktree).
- [ ] F02-plans still merges cleanly onto main (checked read-only below).

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---|---|
| blind-tests | pass | 3 | |
| test-integrity | pass | 3 | |
| scope (soft) | pass | 3 | |
| references | pass | 3 | |
| dependencies | pass | 3 | |
| self-check | pass | 3 | Round 2 ran the full gate: 1273 s, Release and ASan/UBSan both 561/561. Round 3 reused that result after a rebase that only brought in gds-007 ledger commits. Fabrica reported the five slowest tests as unavailable (CTest emitted no durations it could parse). |
| push | pass | 0 | prepared locally at 87472ae (local delivery) |
| preview (soft) | skipped | 0 | preview is off |

Earlier rounds: self-check round 0 failed on 7 C++ tests already red on main. gds-019 fixed them, and this card was
rebased onto the repaired main. Round 1 failed because the worktree had no gitignored whisper model. With the
temporary `.fabrica.json` setting `GUITAR_DSP_AUTO_FETCH_ASSETS=OFF`, the Standalone post-build copy of
`Resources/whisper` fails. The model was copied into the worktree from the primary checkout (untracked) and round 2
passed. Round 2's first attempt was refused with `resource.busy` while gds-006 and gds-007 held both heavy-job slots,
so it waited for `fabrica load wait` and retried.

### Clean-checkout run of the committed commands (criterion 7)
A detached worktree of HEAD, with no prior `build/` or `build-asan/`, ran the AGENTS.md commands in baseline order. It
used the committed commands, so the asset and WORLD fetches came from the network.

| Command | Exit | Wall clock |
|---|---|---|
| Install (`scripts/dev/init_submodules.sh`) | 0 | 25 s (JUCE, Catch2, whisper.cpp all `local`) |
| Typecheck | 0 | 458 s |
| Lint | 0 | 3 s (11 tests OK) |
| Test | 0 | 1267 s (561/561 Release, 561/561 ASan/UBSan Debug) |

The temporary worktree was removed afterwards.

### Parse check (criterion 3)
`fabrica project infer <worktree> --json` reports install, typecheck, lint, test, build and dev from AGENTS.md. Its
note reads: `AGENTS.md ## Commands sets install, typecheck, lint, test, build, dev`.

### Merge checks (criterion 8), before delivery, base `9803813`
- `git diff <base> HEAD -- AGENTS.md`: one hunk (`@@ -105,3 +105,20 @@`), added lines only, after §10.
- `git merge-tree --write-tree HEAD F02-plans`: exit 0, no conflicts.
- `git diff --stat <base> HEAD -- .github`: empty.
- `git diff --name-only <base> HEAD`: does not list `.fabrica.json`.
- After delivery, `git merge-tree --write-tree main F02-plans` in the project repo: to be re-run by Todd (manual step below).

### Baseline (criterion 9)
Not run by this build. It runs after delivery, and while `/Users/user/GIT/guitar-dsp/.fabrica.json` exists it would use
that file's commands, not the AGENTS.md table. See the manual steps.

Blind tests: off
Break-it: off

## Fixed
none (gates: yolo, so there was no review panel; the pre-merge review runs at delivery)

## Found, not fixed (with reasons)
- With `GUITAR_DSP_AUTO_FETCH_ASSETS=OFF` (the temporary `.fabrica.json`), a fresh worktree fails the Standalone build
  because the whisper model `Resources/whisper` is gitignored and its post-build copy has no source. The committed
  AGENTS.md commands keep the fetch ON, so they are not affected. Changing CMake options is out of scope for this card.

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
- CMake warnings during configure: the `FetchContent_Populate(world)` deprecation, the whisper.cpp
  `cmake_minimum_required` deprecation, and OpenMP not found.

## Soft gates
preview: skipped (preview is off)

## How to try it
```
git -C /Users/user/GIT/guitar-dsp log --oneline -5 main   # after local delivery
rm /Users/user/GIT/guitar-dsp/.fabrica.json                # retire the temporary gate
node /Users/user/GIT/fabrica/packages/core/dist/cli.js jobs run baseline --project guitar-dsp --force
git -C /Users/user/GIT/guitar-dsp merge-tree --write-tree main F02-plans   # expect exit 0
```
Dev command: `true` (no browser app). Check criteria 1–9 in the plan; criterion 9 is the baseline command above.

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| blind-tests (optional) | hard | pass | 3 |  |
| test-integrity (optional) | hard | pass | 3 |  |
| scope (optional) | soft | pass | 3 |  |
| references (optional) | hard | pass | 3 |  |
| dependencies (optional) | hard | pass | 3 |  |
| self-check | hard | pass | 3 | test-selection: requested=full effective=full changed=6 selected=unknown fallback=none head=d9bf71848716fe0e402cfe637faf5088666caa9e test-reuse: reused result from 5be365a19524 at 2026-12-07T20:45:26.514Z |
| push | hard | pass | 0 | 87472ae4292a8e28684d6f493dcdb5dee0724e53 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | `AGENTS.md` has a `## Commands` section whose first table has exactly these rows, each with one backticked command, no `\|` character inside… | not-run | — |  |
| 2 | The Test command is the local merge gate. It runs the Release build (sanitizers explicitly OFF) and CTest, then the sanitizer Debug build (… | not-run | — |  |
| 3 | `fabrica project infer <worktree> --json` reports all six commands from AGENTS.md (its notes say `AGENTS.md ## Commands sets install, typec… | not-run | — |  |
| 4 | `scripts/dev/init_submodules.sh`, run inside a linked worktree of a repo whose primary checkout has initialized submodules, checks out ever… | not-run | — |  |
| 5 | `.gitignore` ignores `build-asan/`, so the sanitizer build folder never shows in `git status`. | not-run | — |  |
| 6 | The `## Commands` section is the last level-2 section of `AGENTS.md` (after §10). Its text says the table is the gate Fabrica runs locally,… | not-run | — |  |
| 7 | In a clean detached worktree of the branch (`git worktree add --detach <tmp> HEAD`, no prior `build/` or `build-asan/`), running Install, T… | not-run | — |  |
| 8 | Before delivery, `git diff <base> HEAD -- AGENTS.md` shows only added lines after the last line of §10, `git merge-tree --write-tree HEAD F… | not-run | — |  |
| 9 | After delivery, `fabrica jobs run baseline --project guitar-dsp --force` writes `~/.fabrica/baselines/guitar-dsp.json` with `source.ref` `r… | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing
