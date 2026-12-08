# gds-016 self-review

## Lifecycle
- `score.py` runs clips in a `ProcessPoolExecutor` inside a `with` block, so workers are joined on success and on an
  exception. A detector that raises on a clip is caught in `detectors.run` and becomes a failed clip, so one bad clip
  can no longer break the pool (found during the first full run: `fastlane_reference` raised on a NaN pitch).
- `glnotes` runs as a subprocess with `capture_output` and a 900 s timeout; nothing is left running after a timeout
  (`subprocess.run` kills the child).
- `fetch_archive` (copied) downloads to a `.part` temp file and always unlinks it in `finally`.
- `prepare.py` writes the WAV and contour first and the label last; a crash mid-clip leaves no valid label, so the
  next run redoes that clip (`_is_prepared` needs a label that loads plus every sidecar).
- Tests use `tempfile.TemporaryDirectory()` for every cache, output and baseline folder.

## Concurrency
- Two worktrees each write their own `benchmark/out/` and `benchmark/.venv/`; nothing is shared except the dataset
  cache, which gate runs only read.
- Two `prepare.py` runs on the same cache at once could both rewrite the same clip, with identical content. The
  `prepared.json` read-modify-write could lose one archive entry; re-running `prepare.py` repairs it. Preparation is a
  manual, one-time step, so this is accepted and not locked.
- `--save-baseline` writes inside the worktree only.

## Hangs and timeouts
- `glnotes detect`: 900 s timeout per clip. Git calls in `score.py`: 10 s and 30 s timeouts. Downloads: `urlopen`
  60 s socket timeout (copied code). The CI tests' subprocesses: 30–60 s timeouts.
- `scripts/ci/benchmark.sh` has no timeout of its own; `uv` has its own network timeouts and the quick score is pure
  computation over a fixed ≤ 180 s of audio (measured 21 s with 4 jobs).

## Stale state
- Prepared clips are reused when their label validates; a change to the label conversion needs a fresh cache
  (`rm -rf ~/.cache/guitar-speech-bench/labels`). Documented by the idempotency note in `prepare.py`.
- `report.md`/`scores.json` in `--out` are overwritten on every run. The baseline compared with is the committed
  one of the same kind (`full` vs `quick`), and each baseline records its git commit, date and archive MD5s.
- The full baseline's `gitCommit` is the commit the run started from (committed before running, so not `-dirty`).

## Config source
- Cache: `$GUITAR_SPEECH_BENCH_CACHE`, default `~/.cache/guitar-speech-bench`. guitar-live-notes: `$GLNOTES_ROOT`,
  default `~/GIT/guitar-live-notes`. Archives: `--glnotes-data`, default `~/GIT/guitar-live-notes/data` when present.
- Every target value comes from `benchmark/targets.json`; only the mapping from target to judged sources is in
  `score.py` (`TARGET_SOURCES`).
- Tests that run `score.main` set `GUITAR_SPEECH_BENCH_CACHE` to a temp folder (and `GLNOTES_ROOT` to an empty one
  where glnotes must be missing) and pass temp `--out`, `--baseline-dir` and `--lab-expectations`, so they never read
  or write the real cache or the committed baselines.
- The gate change is in the committed AGENTS.md Test row; the untracked machine-local `.fabrica.json` overrides that
  row and was not edited, so Todd's own gate does not run the benchmark until he adds `&& scripts/ci/benchmark.sh`.
