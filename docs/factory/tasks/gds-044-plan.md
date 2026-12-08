# Stabilize the SungDirectPath sanitizer regression
Card: gds-044 · Project: guitar-dsp · Lane: express (small, no risky surfaces) · Type: bug

## Intent

The Catch2 case `SungDirectPath produces non-silent output after an onset` (`tests/unit/audio/test_sung_direct_path.cpp`) sometimes fails in the ASan/UBSan Debug build and passes on other runs. Find which assertion fails, reproduce it under a bounded CPU load, show whether the failure is the WORLD pre-render setup running out of time or wrong audio output, and fix the smallest cause. The onset, non-silence and NaN/Inf checks stay, and the case keeps running in the sanitizer build. The fix must not skip the case or just hide the failure.

## Intake notes
- Card type: bug
- Reproduction (from card body): K01's unrelated ASan suite failed at this case; the same case passed on other runs.
- Expected: the case passes on every run of the local Release and ASan gate on a loaded Mac.
- Actual: it fails sometimes in the ASan build; the exact assertion was not captured.
- Assumed (not asked): the most likely cause is the setup deadline, not the audio. Evidence from planning on 2026-12-08: the existing ASan Debug binary (`build/f02-ci-t484HD/debug/guitar_dsp_tests`) ran this one case in 33.99 s (29.2 s user CPU) at load average 112 on an 8-core Mac (6 performance + 2 efficiency cores). Nearly all of that time is `setGrainsForBank` work on a background thread: WORLD Harvest/CheapTrick/D4C on a 1 s grain, then `FormantShifter::preRenderGrain` renders `kNumRatios` = 37 ratio variants. The test polls `loadState()` with `REQUIRE(now < deadline)` and a 60 s deadline, so less than half a core of CPU share is enough to time out. The audio part (21 blocks of 256 samples) is deterministic once the state is `Ready` (acquire/release on `loadState_`), and the test never calls `process()` while the worker runs.
- Assumed (not asked): the fix is in the test, not in `SungDirectPath`, if the reproduction confirms the deadline. Production loads use the on-disk `.bake` cache and a load indicator, and this case exists to cover onset → non-silent output, not pre-render speed.
- Assumed (non-interactive): if the reproduction shows a different assertion failing (the energy `CHECK` or a NaN/Inf `REQUIRE`), the approach below is wrong. The builder stops and parks the card with what it captured instead of guessing a fix.

## Acceptance criteria
1. Before any fix, with only the test file changed, the repro command in **Environment and setup** (the fixed load profile, up to 3 runs of the case, exit nonzero if any run fails) exits nonzero, and the failing output names the failed assertion. The report records the exact failing assertion (file:line and expression), the command, how many of the 3 runs failed, and the elapsed time / progress printed. If all 3 runs pass, nothing has been reproduced: the build parks (see Approach step 2) with the 3 durations as evidence instead of shipping a fix.
2. If the pre-render does not reach `LoadState::Ready` before the setup deadline, the case fails with a message that says it is a setup timeout and includes the elapsed seconds and `loadProgressPercent()`. Output failures (NaN/Inf `REQUIRE`, energy `CHECK`) stay separate assertions after the wait, so the log alone shows which kind of failure happened.
3. After the fix, the case passes 10 times in a row in the ASan/UBSan Debug build under the same fixed load profile. The report records the grain length chosen (0.25 s or 0.5 s), the setup seconds each run printed, and the longest one.
4. Coverage is unchanged. The case still loads a grain through `setGrainsForBank`, waits for `Ready`, strikes one onset (`in[0] = 1.0f` once), `REQUIRE`s no NaN/Inf on every output sample, and `CHECK`s `energy > 1e-4` (same threshold). It keeps its title and `[sung-direct-path]` tag, is not hidden (`[.]`), skipped or `[!mayfail]`, and still runs in both `build/` and `build-asan/` CTest. The 60 s deadline is not raised.
5. The full local gate (the project's Test command: Release build + CTest, then ASan/UBSan Debug build + CTest) passes on the branch rebased on the latest local `main`, and the report records its summary.

## Criteria tests
| # | Test |
|---|---|
| 1 | tests/unit/audio/test_sung_direct_path.cpp > SungDirectPath produces non-silent output after an onset |
| 2 | tests/unit/audio/test_sung_direct_path.cpp > SungDirectPath produces non-silent output after an onset |
| 3 | tests/unit/audio/test_sung_direct_path.cpp > SungDirectPath produces non-silent output after an onset |
| 4 | tests/unit/audio/test_sung_direct_path.cpp > SungDirectPath produces non-silent output after an onset |
| 5 | tests/unit/audio/test_sung_direct_path.cpp > SungDirectPath produces non-silent output after an onset |

## Approach

Work in the Fabrica worktree. Build only the ASan Debug test target while you investigate (`cmake --build build-asan --target guitar_dsp_tests`). Run the single case straight from the binary with Catch2 duration output: `build-asan/tests/guitar_dsp_tests "SungDirectPath produces non-silent output after an onset" -d yes` (find the binary path with `find build-asan -name guitar_dsp_tests -type f`).

1. **Make the failure readable (test-only, uncommitted).** In `tests/unit/audio/test_sung_direct_path.cpp`, replace the per-iteration `REQUIRE(std::chrono::steady_clock::now() < deadline)` in the wait loop with a check that runs once the deadline passes and fails with `FAIL("SungDirectPath pre-render setup timed out after " << secs << " s at " << p.loadProgressPercent() << "% (state " << int(p.loadState()) << ")")`. Keep the 60 s deadline and the 20 ms poll. Leave the NaN/Inf `REQUIRE`s and the energy `CHECK` as they are, after the wait. Add `INFO` with the measured setup seconds before the audio loop so an output failure also shows how long setup took.
2. **Reproduce (bug-repro gate).** Save the repro script from **Environment and setup** outside the repo (for example `/tmp/gds-044-repro.sh`) and run it once by hand to capture the failing output. Then run `fabrica run bug-repro gds-044 --test "bash /tmp/gds-044-repro.sh <build-asan test binary>"`. The uncommitted change must be the test file alone. If all 3 runs pass, or if a run fails on an output assertion instead of the setup timeout, stop: `fabrica card ask gds-044` with the captured output and two options (deeper investigation of the output path, or close as not reproducible). Do not guess a fix.
3. **Fix the smallest cause (setup timeout confirmed).** Cut the test's WORLD workload instead of raising the deadline: shorten the synthetic grain from 1 s (`sr` samples) to 0.25 s (`sr / 4` = 12000 samples), still a 0.3-amplitude 220 Hz sine with `anchorPitchHz = 220`. WORLD analysis and the 37-ratio pre-render both scale roughly linearly with grain length, so setup should take about a quarter of the time (about 8 s instead of 34 s at the measured load). 0.25 s is still 55 periods of 220 Hz for Harvest, and longer than the 21 × 256 = 5376 samples the audio loop plays. Run the case once without load first. It must reach `Ready` at 100% progress and pass the energy `CHECK`. If 0.25 s fails there, record which assertion failed and the setup message (a setup failure means WORLD returned no usable grain; an energy failure means the output is too quiet), then try 0.5 s the same way. Never go back to 1 s and never lower the threshold. If 0.5 s also fails without load, park the card with both outputs. No change to `src/audio/SungDirectPath.*`, `FormantShifter`, `GrainAnalyser` or any production code.
4. **Prove it.** Run the case 10 times in a row under the same bounded load and record the durations. Then run the full Test command from `.fabrica.json` (Release + ASan CTest) and record its summary.
5. Commit the test change (diagnostics + shorter grain) with a message that names the cause, for example `test(sung-direct-path): cut WORLD setup so the ASan case fits its 60 s deadline under load`.

This change touches no configuration, CI workflow, authentication, authorization or migration. It adds no dependency. It changes only test code, and no audio-thread code.

## Files likely touched
- tests/unit/audio/test_sung_direct_path.cpp
- docs/factory/tasks/gds-044-report.md (report, written by the pipeline)

## Test strategy
- 1: strict — prevents: a fix that does not address the failure we actually saw (bug-repro proves the case fails under load before any fix).
- 2: test-after — prevents: a later timeout that is again impossible to tell apart from an audio failure in the CTest log.
- 3: test-after — prevents: the sanitizer gate failing at random on a loaded Mac and blocking other cards' deliveries (as it blocked K01).
- 4: none — prevents: losing the onset / NaN-Inf / non-silence coverage; covered by the same case and checked in review against the diff.
- 5: none — prevents: a regression elsewhere; covered by the existing full Release + ASan CTest gate.

## Test changes
- `tests/unit/audio/test_sung_direct_path.cpp`: the in-loop `REQUIRE(std::chrono::steady_clock::now() < deadline)` → becomes a one-time `FAIL(...)` with elapsed seconds and progress when the deadline passes (same 60 s deadline, same pass/fail outcome, clearer message), because criterion 2 needs setup timeouts to read differently from output failures.
- `tests/unit/audio/test_sung_direct_path.cpp`: the synthetic grain length `sr` samples (1 s) → `sr / 4` (0.25 s, or `sr / 2` if needed), because criterion 3 needs the sanitizer setup to finish well inside the 60 s deadline under load. The onset, NaN/Inf and `energy > 1e-4` assertions do not change.

## Dependencies

## Reference exceptions

## Out of scope
- Making `setGrainsForBank` / WORLD pre-render faster in production, or changing the 60 s first-activation behaviour. That is a product performance topic and the `.bake` disk cache already covers repeat activations. Suggested follow-up card if wanted: "Profile SungDirectPath first-activation pre-render cost".
- The background worker in `SungDirectPath::setGrainsForBank` writes `currentAnchorHz_` (a plain float) and calls `shifter_.setSource` while the audio thread may be running `process()`. In live use that is a data race. It cannot cause this test's failure, because the test does not call `process()` until `loadState()` is `Ready` (release/acquire), and fixing it changes audio-thread code. Suggested follow-up card: "SungDirectPath: publish anchor pitch to the audio thread atomically".
- Other slow sanitizer tests and CTest-wide timeouts (`--timeout 600`), the licence card (K01, gds-025) and `docs/plans/README.md` / the roadmap: not touched, as the card says.

## Environment and setup
- Fixed load profile (macOS, the same for reproduction and the 10-run check): 8 shell busy loops (one per logical core), with the case run at background QoS (`taskpolicy -b`), which keeps it on the efficiency cores at low priority. Repro script (`/tmp/gds-044-repro.sh`, argument 1 = the build-asan test binary, argument 2 = number of runs, default 3):
  ```bash
  #!/bin/bash
  bin="$1"; runs="${2:-3}"; pids=(); rc=0
  for i in 1 2 3 4 5 6 7 8; do (while :; do :; done) & pids+=($!); done
  trap 'kill "${pids[@]}" 2>/dev/null' EXIT
  for r in $(seq 1 "$runs"); do
    taskpolicy -b "$bin" "SungDirectPath produces non-silent output after an onset" -d yes || rc=1
  done
  exit $rc
  ```
  Use it with 3 runs for reproduction and `bash /tmp/gds-044-repro.sh <binary> 10` for criterion 3. The `trap` always kills the busy loops. Do not add more load than this.
- The ASan build needs the same flags as the gate: `cmake -B build-asan -S . -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGUITAR_DSP_ASAN=ON -DGUITAR_DSP_UBSAN=ON -DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF -DFETCHCONTENT_SOURCE_DIR_WORLD=/Users/user/GIT/guitar-dsp/build-tests/_deps/world-src`.
- Run the project's Install command first in a fresh worktree (submodules and the Whisper model).

## Risks
- The Mac may already be loaded (load average 112 during planning), so reproduction and the 10-run check take wall-clock time. Each failing ASan run costs up to 60 s plus build time.
- Under `taskpolicy -b` with the busy loops, even 0.25 s might come close to 60 s on a very loaded Mac. If any of the 10 runs takes more than 30 s, report it and use 0.25 s anyway. Do not raise the deadline.
- A shorter grain changes what WORLD estimates (fewer frames). The non-silence threshold might then fail. Step 3 handles this with a 0.5 s fallback and never weakens the threshold.
- If the reproduction shows an output failure instead, this plan does not hold; step 2 parks the card instead of shipping a test-speed fix for an audio bug.

## Plan review
Reviewer: codex (round 0)
- [major] Criterion 1 had no deterministic reproduction condition; the case could pass every attempt and leave the criterion unmet → changed: one fixed load profile (8 busy loops + `taskpolicy -b`) in a repro script; reproduced = at least 1 of 3 runs fails; all 3 passing is an accepted, evidenced park outcome.
- [major] No check that the shorter grain still gives a valid WORLD analysis and non-silent output → changed: step 3 now runs the case once without load at 0.25 s, classifies any failure (setup vs energy) before trying 0.5 s, parks if both fail, and criterion 3 records the chosen length and per-run setup seconds.

## Open questions
