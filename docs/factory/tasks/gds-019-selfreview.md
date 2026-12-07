# gds-019 self-review

Diff: five test files under `tests/unit/`. No `src/`, build, config or dependency changes.

## Lifecycle
n/a: the diff starts no process, file, lock, temp dir or watcher. The fixtures are only read.

## Concurrency
n/a: no shared state is added. The tests only read the fixtures.

## Hangs and timeouts
n/a: no spawn, network or wait added. The AI client tests use the fake HTTP transport. The longer silent gaps add a few thousand samples.

## Stale state
Fixture paths now come from `GUITAR_DSP_TEST_FIXTURES` (the source tree), so the working directory no longer matters. Local setup: this worktree needed an untracked copy of the gitignored `Resources/whisper/ggml-base.en.bin` for the app target to link.

## Config source
The onset arithmetic in the test comments uses the production defaults (0.010 re-arm, 30 ms release). No thresholds are pinned or changed. The model default matches `ceb2ed2`.
