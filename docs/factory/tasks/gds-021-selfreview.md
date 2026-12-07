# gds-021 self-review

Diff: one paragraph in `AGENTS.md` §3 and two tests in `scripts/tests/test_agents_commands.py`.

## Lifecycle
n/a: no process, file, lock or temp dir is started. The tests only read `AGENTS.md`.

## Concurrency
n/a: documentation and read-only tests.

## Hangs and timeouts
n/a: no spawn, network or git call is added.

## Stale state
The `## Commands` table is unchanged and still the last section. The new paragraph matches the current `.gitignore` rule (`Resources/whisper/*.bin`) and the default of `GUITAR_DSP_AUTO_FETCH_ASSETS`.

## Config source
The untracked `.fabrica.json` sets fetching OFF, but its Install step copies the model first, which the paragraph allows. It was not edited (out of scope).
