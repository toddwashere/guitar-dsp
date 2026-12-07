# gui-001 self-review

Diff: `git diff main...HEAD` — new files under `benchmark/` only (stdlib Python module, JSON fixtures, targets, docs, unittest tests).

## Lifecycle
Checked every file handle and temp path. `load_clip` opens with a `with` block; `dump_clip` uses `Path.write_text`. Tests use `tempfile.TemporaryDirectory()` context managers, cleaned on success and failure. No processes, locks or watchers are started. Conclusion: nothing leaks.

## Concurrency
n/a: pure functions over one file at a time; no shared state, no global caches. Two callers loading the same file at once only read it. `dump_clip` to the same path from two callers is the caller's concern (no different from any file write) and nothing in this card does that.

## Hangs and timeouts
n/a: no spawns, network, git or blocking waits. JSON parsing of small local files only.

## Stale state
Checked that tests read fixtures by path from `Path(__file__)` (no cwd dependency, no cached results), and that `test_every_invalid_fixture_is_rejected` asserts the exact set of invalid fixture names, so a leftover or renamed fixture fails the test instead of being silently skipped. `load_clip` returns a fresh normalized dict each call; it never mutates its input (`validate_clip` is read-only, `_normalize` builds new dicts). Conclusion: nothing stale is read as current.

## Config source
n/a: no config, env vars or base refs are read. The only external values are the Q09 numbers, checked by `test_targets_match_q09_table_exactly` against the table in `docs/plans/Q08-Q09-detection-benchmark.md`, and the guitar-live-notes field names, checked against `glnotes` at commit `315df73` (`parse_notes`, `midi_notes`).
