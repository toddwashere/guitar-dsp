# Fix the 7 C++ tests failing on main — factory report
Card: gds-019 · Branch: `factory/gds-019-c-test-repairs-clean` · Lane: full · Preview: not available

## What changed and why
The seven C++ tests that failed on main were stale tests, not app bugs, and are now fixed. The app's behaviour is unchanged. The full suite passes in both the Release and sanitizer builds, so gds-002 can be re-run.

## What to check
- [ ] The saved model default stays `ollama:llama3.2`; the two tests now expect it.
- [ ] Two onset tests use longer silent gaps so the detector can re-arm; its thresholds are unchanged.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---|---|
| blind-tests | pass | 1 | mode off |
| test-integrity | pass | 1 | |
| scope | pass | 1 | |
| references | pass | 1 | |
| dependencies | pass | 1 | |
| self-check | pass | 1 | full suite, 1040 s |
| push | pass | 0 | prepared locally, nothing sent to GitHub |
| preview | skipped | 0 | preview is off |

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| blind-tests (optional) | hard | pass | 1 |  |
| test-integrity (optional) | hard | pass | 1 |  |
| scope (optional) | soft | pass | 1 |  |
| references (optional) | hard | pass | 1 |  |
| dependencies (optional) | hard | pass | 1 |  |
| self-check | hard | pass | 1 | test-selection: requested=full effective=full changed=6 selected=unknown fallback=none head=0702cd778ea5e1bd2f5eeaf86b6df3541507755d |
| push | hard | pass | 0 | afa05afe7d6a72096f4823d3cbb7cc6a3afb9f63 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | `ClipBankPlayer anchor mode picks closest pitch within bankKey` passes under `ctest` with the production `OnsetDetector` defaults. Its seco… | not-run | — |  |
| 2 | `PhonemeSteppedTTSPlayer: second onset during Sustain → Coda then advance` passes under `ctest`. It still drives Sustain → Coda through a s… | not-run | — |  |
| 3 | The AnthropicClient and OllamaClient tests read their JSON fixtures through `GUITAR_DSP_TEST_FIXTURES`, the absolute path the tests target … | not-run | — |  |
| 4 | Both PluginState tests expect `selectedModelId == "ollama:llama3.2"`, and they pass. Product code keeps that default. | not-run | — |  |
| 5 | No product source under `src/` changes. No test is deleted, skipped, tagged hidden, or loosened beyond the expected-value updates listed un… | not-run | — |  |
| 6 | The project test command passes from a clean worktree based on local `main`. That command is the Release build plus `ctest`, then the Debug… | not-run | — |  |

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
- Two onset tests: longer silent gaps for the current re-arm threshold.
- AI client tests: fixtures are read through `GUITAR_DSP_TEST_FIXTURES`.
- Two PluginState tests: expect the current model default.

## Found, not fixed (with reasons)
none

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
- `build-asan/` is not in `.gitignore`; it is excluded only in this machine's `.git/info/exclude`. An earlier attempt committed build output because of this.
- A fresh worktree needs a copy of the gitignored `Resources/whisper/ggml-base.en.bin` before the app target links.

## Soft gates
preview: skipped (off)

## How to try it
`git checkout factory/gds-019-c-test-repairs-clean`, then run the project test command from `.fabrica.json` (Release and ASan/UBSan `ctest`). There is no dev server.
