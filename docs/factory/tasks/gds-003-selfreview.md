# gds-003 self-review (F01 Phase 0 cleanup)

Diff reviewed: `git diff main...HEAD` (CI trigger, MP3 move, `.gitignore`, README,
guard tests, AGENTS.md Lint row, F01 plan ticks/status, plus any test fixes the gate needed).

## Lifecycle

`scripts/tests/test_phase0_cleanup.py` and the changed check in
`scripts/tests/test_agents_commands.py` start only short `git` subprocesses through
`subprocess.run` (waited on, no handles kept). They create no files, temp dirs or
watchers. The gate's `build/` and `build-asan/` folders are ignored build output,
not created by the change. Conclusion: nothing left running or behind.

## Concurrency

The guard tests only read the working tree and the git index; two runs at once
(e.g. two worktrees, or Lint during a build) cannot interfere. `git mv` and the
`.gitignore` change are plain commits. The `git rm --cached` of the stray
`.clone/.../test_http_transport_smoke.cpp` copy deletes that file from the main
checkout when local `main` fast-forwards; it is byte-identical to
`tests/unit/ai/test_http_transport_smoke.cpp` and stays in history. Conclusion: no shared state.

## Hangs and timeouts

Every `subprocess.run` in the new and changed tests has `timeout=` (60 s and 30 s).
No network calls. Directory scans are bounded to `tests/` and `git ls-files`.
Conclusion: no unbounded wait.

## Stale state

The guards read the files as they are now; nothing is cached. The ignore checks use
`git check-ignore --no-index`, so a folder present or absent on disk (or a stale
build dir from an earlier attempt) does not change the result. The "before" gate
run used fresh `build/`/`build-asan/` dirs inside this worktree, not the main
checkout's. The skip baseline is an exact match, so it must be updated by hand when a
skip is intentionally removed; that is the plan's design (AC 4). Conclusion: no stale reads.

## Config source

The test command is the `.fabrica.json` `test` entry (AGENTS.md Test row plus
`-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF` and the local `FETCHCONTENT_SOURCE_DIR_WORLD`),
as the plan says. The README's app path reads the product name the way the guard test
does, from `GUITAR_DSP_PRODUCT_NAME` in `src/app/CMakeLists.txt`. The repo root in the
tests comes from `__file__`, not the cwd. Conclusion: values come from the sources the plan names.
