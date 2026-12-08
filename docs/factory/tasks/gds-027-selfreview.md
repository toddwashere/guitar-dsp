# gds-027 self-review

## Lifecycle
The script starts no background process, lock or temp file. The tests use one TemporaryDirectory per test, removed by addCleanup.

## Concurrency
Two runs of new-results.sh for the same build and kind at the same moment could both pass the exists check. It is a hand-run tool for one person, so this is accepted. Tests write to separate temp dirs.

## Hangs and timeouts
The script runs only local git, sed, date and cat. The tests give every subprocess a timeout (30 s git, 60 s script).

## Stale state
An existing results file is never overwritten (tested). Version, build and commit are read on each run. The commit is HEAD, so uncommitted edits are not reflected; checklist runs are for uploaded builds.

## Config source
Version: VERSION if present, else the project() line in CMakeLists.txt. Build: git rev-list --count HEAD. Output: QA_RESULTS_DIR, else docs/qa/results. The repo root comes from the script location (tested from another cwd).
