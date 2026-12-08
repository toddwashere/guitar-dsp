# Q08a foundation: benchmark label format, targets, and synthetic fixtures — factory report
Card: gui-001 · Branch: `factory/gui-001-q08a-foundation-benchmark-label-format-t` · Lane: full · Preview: not available

## What changed and why
A new `benchmark/` folder is the base for the detection benchmark (Q08/Q09). It has a written label format for note events and chord segments, a small standard-library Python loader and validator for that format, the exact Q09 targets as `targets.json`, and tiny hand-written fixtures with 13 unit tests. It adds only new files and changes no app code. The note field names match guitar-live-notes, so the parent card gds-016 can reuse that dataset code without translating anything.

## What to check
- [ ] `benchmark/targets.json`: the seven Q09 numbers and comparisons are the ones you agreed on 2026-12-06
- [ ] `benchmark/labels/FORMAT.md` is readable and states the rules you expect (string 0 = low E, chord overlap rejected, `chordId` reserved)
- [ ] Run `python3 -m unittest discover -s benchmark/tests -t benchmark -v`: 13 tests, all OK
- [ ] Nothing under `src/`, CI, `.gitignore` or the plan docs changed

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---|---|
| blind-tests | pass | 5 | mode off |
| test-integrity | pass | 5 | |
| scope | pass | 5 | |
| references | pass | 5 | round 0 failure fixed in an earlier round |
| dependencies | pass | 5 | |
| flaky-test | fail (soft) | 3 | flaky fail-then-pass in the native suite during an earlier round; escalated as "flaky tests quarantined in gds-043". Not in this card's files |
| self-check | pass | 5 | full suite (Release + ASan/UBSan ctest) on the head rebased onto local main `fc73d83`; 2303 s of 21600 s budget; waited 6 min for a test slot |
| push | pass | 0 | prepared locally at `f5567b3` |
| preview | skipped | 0 | preview is off |

Benchmark tests (the configured gate does not discover them until gds-016 wires them in), run on the rebased head:

```
$ python3 -m unittest discover -s benchmark/tests -t benchmark -v
... 13 tests ... ok
Ran 13 tests in 0.010s
OK
```

Slowest tests: unavailable (runner emitted no parseable per-test durations).

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| flaky-test (optional) | soft | fail | 3 | flaky fail-then-pass during self-check command failure 8bce36015401dc8b |
| blind-tests (optional) | hard | pass | 5 |  |
| test-integrity (optional) | hard | pass | 5 |  |
| scope (optional) | soft | pass | 5 |  |
| references (optional) | hard | pass | 5 |  |
| dependencies (optional) | hard | pass | 5 |  |
| self-check | hard | pass | 5 | test-selection: requested=full effective=full changed=26 selected=unknown fallback=none head=89eea40f322844ddd04dd316ffa83b2d62b662dd waited 6m for a test slot |
| push | hard | pass | 0 | f5567b3f025acb4e9833200352c406b9fb293841 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | `benchmark/labels/FORMAT.md` specifies the clip label file: top-level `schemaVersion` (integer, `1`), `clip` (non-empty string id), `source… | not-run | — |  |
| 2 | `benchmark/label_format.py` `load_clip(path)` reads a label file and returns a dict with notes sorted by `(onset, midi, string)` with a `nu… | not-run | — |  |
| 3 | `validate_clip(data)` raises `LabelError` (a `ValueError` subclass) whose message names the clip and the offending field for each of these,… | not-run | — |  |
| 4 | A note list in the exact shape guitar-live-notes produces (float `midi`, integer `string`, no other keys) validates unchanged, and a note w… | not-run | — |  |
| 5 | `benchmark/targets.json` holds exactly the seven Q09 targets, each `{"id", "feature", "metric", "comparison", "value", "unit"}`, with `sche… | not-run | — |  |
| 6 | `benchmark/labels/fixtures/` holds small hand-written label files, no audio and no downloads: `valid/single_notes.json` (three sustained si… | not-run | — |  |
| 7 | `benchmark/README.md` says what the folder is, points to `labels/FORMAT.md` and `targets.json`, gives the test command `python3 -m unittest… | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing

Blind tests: off
Break-it: off

## Fixed
none (gates are `yolo`, so there was no review panel; the pre-merge review runs at delivery)

## Found, not fixed (with reasons)
none

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
- A flaky native test (fail-then-pass) seen during an earlier self-check round is tracked in gds-043; this card touches no C++.

## Soft gates
- preview: skipped (preview is off)

## How to try it
```
git checkout factory/gui-001-q08a-foundation-benchmark-label-format-t
python3 -m unittest discover -s benchmark/tests -t benchmark -v
```
No dev server (`dev` is `true`). Read `benchmark/README.md`, `benchmark/labels/FORMAT.md` and `benchmark/targets.json` for criteria 1, 5 and 7.
