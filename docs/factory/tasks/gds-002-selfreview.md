# gds-002 self-review

Diff: `AGENTS.md` (appended `## Commands`), `.gitignore` (`build-asan/`), `scripts/dev/init_submodules.sh` (new),
`scripts/tests/test_agents_commands.py` and `scripts/tests/test_init_submodules.py` (new).

## Lifecycle

- `init_submodules.sh` starts no background process, lock or temp file. Each `git submodule update` it runs either
  finishes or fails, and `set -euo pipefail` stops the script on the first failure (the `while` loop runs in a
  pipeline subshell; a failure there fails the pipeline and so the script).
- A failed clone can leave a partial `<gitdir>/modules/<name>` in the worktree's own git dir. Re-running the script
  goes through `git submodule update`, which handles that state; nothing is written to the shared config.
- `test_init_submodules.py` creates every fixture under one `tempfile.mkdtemp` dir removed by `addCleanup` on every
  path, including the linked worktree. The fixture's worktree metadata lives inside that temp superproject, so it goes
  with it.
- The clean-checkout verification worktree (criterion 7) is removed with `git worktree remove --force` after the run.

## Concurrency

- Two cards running Install at once in different worktrees each clone into their own per-worktree module dir
  (`<common>/worktrees/<wt>/modules/<name>`) and only read `<common>/modules/<name>`. The URL override is passed with
  `-c`, so no shared config write can race. `test_shared_config_unchanged` pins this.
- Running Install in the primary checkout while a worktree clones from it: the primary is a no-op when already at the
  recorded commits (`test_primary_checkout_is_a_no_op`); reads of the object store are safe alongside it.
- The Test command writes only `build/` and `build-asan/` inside its own checkout.

## Hangs and timeouts

- The script's git calls have no timeout of their own. The local path needs no network. The fallback is a normal
  network `git submodule update`, as before this card. Fabrica wraps each command in its own run/test budget.
- Every subprocess in the tests has `timeout=60` (git) or `timeout=120` (script), and `GIT_TERMINAL_PROMPT=0` stops a
  credential prompt from blocking.
- CTest runs with `--timeout 300` per test in both legs.

## Stale state

- The Test command passes `-DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF` explicitly on the Release configure, so a
  `build/` cache left from a sanitizer configure cannot pass as Release; `test_test_command_runs_release_then_sanitizer_debug`
  pins it. The sanitizer leg uses its own `build-asan/`, now gitignored.
- The script decides per submodule from `git submodule status` (leading space = at recorded commit) and the gitlink in
  `HEAD`, not from any cached file, so a moved main is read fresh.
- A local module repo that lacks the recorded commit is detected with `cat-file -e "$sha^{commit}"` and falls back to
  the URL (`test_falls_back_to_gitmodules_url_when_local_lacks_commit`).

## Config source

- The module repo is looked up by submodule name under `git rev-parse --git-common-dir` (git's layout), not by path;
  the fixture uses name `sub` at path `ext/sub` to prove it.
- The fallback URL is git's configured `submodule.<name>.url` (seeded from `.gitmodules` by `submodule init`).
- The committed table has no machine path and no `AUTO_FETCH_ASSETS=OFF` (`test_no_command_has_a_machine_path`). The
  run's self-check used the temporary untracked `.fabrica.json` commands, which override the table while that file
  exists; the committed table was exercised end to end in a clean detached worktree (criterion 7, see the report).
- `.fabrica.json` is not in the diff, and was not read, edited or copied by the builder.
- Tests set `GIT_CONFIG_GLOBAL=/dev/null` and `GIT_CONFIG_NOSYSTEM=1`, so the user's git config cannot change results;
  only fixture setup and the fallback test allow `protocol.file`.
