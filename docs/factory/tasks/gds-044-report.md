# Stabilize the SungDirectPath sanitizer regression — factory report
Card: gds-044 · Branch: `factory/gds-044-stabilize-the-sungdirectpath-sanitizer-r` · Lane: express · Preview: not available

## What changed and why
The SungDirectPath regression test now uses a 0.25-second synthetic grain, so WORLD analysis and its pre-render fit comfortably inside the existing 60-second sanitizer setup deadline. It also reports setup timeouts separately from audio-output failures, while preserving the onset, finite-output, non-silence, and sanitizer coverage.

## What to check
- [ ] Confirm the test still uses `setGrainsForBank`, waits for `Ready`, strikes one onset, checks every output sample, and requires non-silent energy.
- [ ] Review the captured pre-fix background-priority failure: setup timed out after 60.6605 s, 60.7316 s, and 60.5354 s at 0% progress.
- [ ] Review the ten fixed ASan runs under eight normal-priority busy loops: all passed; setup took 23.4273–26.8870 s.
- [ ] Confirm the full Release + ASan/UBSan local gate passed.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---:|---|
| bug-repro | pass | 0 | Pre-fix test-only repro failed under the original eight-loop `taskpolicy -b` profile. The exact assertion was `tests/unit/audio/test_sung_direct_path.cpp:41`, setup timeout at 0% progress; three runs failed. |
| blind-tests | pass | 1 | Off; no blind tests configured. |
| test-integrity | pass | 1 | Passed. |
| scope | pass | 1 | Passed. |
| references | pass | 1 | Passed. |
| dependencies | pass | 1 | Passed. |
| self-check | pass | 1 | Full configured Release + ASan/UBSan gate passed in 2016.24 s. Fabrica reported no parseable per-test durations. |
| evals | pass | 0 | No affected eval cases. |
| push | pass | 0 | Prepared local branch at `28c46b6448d94443f18d4f5cbb645d415fe153e2`. |

### Acceptance evidence

1. The original background-priority profile reproduced the setup failure in all three attempted runs. The output named the explicit failure at line 41: `SungDirectPath pre-render setup timed out after <elapsed> s at 0% (state 1)`. Elapsed times were 60.6605 s, 60.7316 s, and 60.5354 s.
2. The wait loop now emits a setup-timeout `FAIL` with elapsed seconds, progress, and state. NaN/Inf `REQUIRE`s and the energy `CHECK` remain after the wait.
3. Per Todd's answer, criterion 3 uses a bounded normal-priority profile of eight busy loops, with the original background-priority failure retained as bug evidence. Ten consecutive ASan/UBSan runs passed. Setup seconds: 23.4273, 25.4154, 24.3078, 24.5889, 24.4984, 24.2405, 24.6011, 25.5253, 26.7452, 26.8870. Longest: 26.8870 s.
4. The test title and tag are unchanged; it still loads through `setGrainsForBank`, waits for `Ready`, strikes one onset, checks every output sample for NaN/Inf, and checks `energy > 1e-4`. It remains an ordinary test and is included in both Release and sanitizer CTest runs.
5. The full local gate passed: Release build and CTest, then ASan/UBSan Debug build and CTest. The final Fabrica full checkpoint took 2016.24 s; no test failures were reported.

## Fixed
none

## Found, not fixed (with reasons)
none

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
none

## Soft gates
Preview: none

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| bug-repro | hard | pass | 0 | Test-only setup-timeout reproduction under the original background-priority profile. |
| blind-tests (optional) | hard | pass | 1 | Off. |
| test-integrity (optional) | hard | pass | 1 | Passed. |
| scope (optional) | soft | pass | 1 | Passed. |
| references (optional) | hard | pass | 1 | Passed. |
| dependencies (optional) | hard | pass | 1 | Passed. |
| self-check | hard | pass | 1 | Full Release + ASan/UBSan gate passed. |
| push | hard | pass | 0 | Local branch prepared. |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: none
- Fixed during review: none

### Gaps

- Fabrica's evidence snapshot did not recognize the plan's manually recorded criterion runs; the direct command output and acceptance evidence above are the source for those criteria.
- Per-test durations were unavailable from the runner.

## How to try it
```bash
git fetch && git checkout factory/gds-044-stabilize-the-sungdirectpath-sanitizer-r
true
```
There is no dev server or preview URL. To exercise the focused case, use:
```bash
build-asan/tests/guitar_dsp_tests "SungDirectPath produces non-silent output after an onset" -d yes
```
Criteria 1–4 are covered by the focused case and the bounded-load evidence above; criterion 5 is covered by the full local gate.
