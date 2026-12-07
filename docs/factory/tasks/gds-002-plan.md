# Onboarding: wire the local CMake gate (local-only delivery)
Card: gds-002 · Project: guitar-dsp · Lane: full (touches more than 3 files (5); sets the merge gate every later card runs, and the card requires independent review) · Type: feature

## Intent

Fabrica runs schema-default `pnpm install` / `pnpm test` against this JUCE/C++ repo (it has no `package.json`), so every
check fails with `ERR_PNPM_NO_PKG_MANIFEST`. Add an `AGENTS.md` `## Commands` table that Fabrica parses
(`packages/core/src/project/agentsmd.ts`: the first table under `## Commands`; first column is Install, Typecheck, Lint,
Test, Build or Dev; second column holds one command in backticks). Then self-check, the baseline and every later card
run the repo's real gate: submodules, CMake + Ninja, CTest, in Release and in the sanitizer Debug build (ASan + UBSan).

The project uses **local delivery** (`autonomy.delivery: "local"` in the registry). The build branches from local
`refs/heads/main` (today `25c4606`) in a Fabrica worktree. Delivery fast-forwards local `main`. Nothing is pushed. No pull
request is opened. No GitHub API, `gh` call or Actions run happens. Todd's checkout stays on `F02-plans`, and its
commit `f108cf1` (which edits AGENTS.md §3, §4 and §9 and is on no other branch) is never touched. To keep `F02-plans`
mergeable later without conflicts, this card does not edit AGENTS.md §1–§10. It appends the new section at the end of the
file. Workflow files under `.github/workflows/` are preserved unchanged.

The Install command uses the submodule objects already on this Mac when it can, so worktree builds need no network for
JUCE, Catch2 or whisper.cpp. After delivery the Fabrica baseline is refreshed from local `main`.

**Temporary `.fabrica.json`.** Until this card lands, `fabrica run start` cannot run the gate, because it would run the
schema default `pnpm install`. Todd put an **untracked** `.fabrica.json` in the primary checkout
(`/Users/user/GIT/guitar-dsp/.fabrica.json`). Its `commands` (install, typecheck, lint, test, build, dev) are a
machine-local form of the same gate: `git -c submodule.<name>.url=<local module path> submodule update --init --recursive --no-fetch`
for Install, `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF -DFETCHCONTENT_SOURCE_DIR_WORLD=/Users/user/GIT/guitar-dsp/build-tests/_deps/world-src`
and `--parallel 4` on every CMake command. Fabrica layers `.fabrica.json` over the AGENTS.md table, so while that file
exists the run's self-check and the baseline use its commands. The builder never commits, edits, copies or deletes
it. The committed AGENTS.md commands stay portable: no absolute paths and no `AUTO_FETCH_ASSETS=OFF`. Removing the
temporary file is Todd's step after delivery, listed in the report.

## Acceptance criteria
1. `AGENTS.md` has a `## Commands` section whose first table has exactly these rows, each with one backticked command, no `|` character inside any command, and no machine path (`/Users/`) in any command:
   - Install: `scripts/dev/init_submodules.sh`
   - Typecheck: `cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF && cmake --build build --target guitar_dsp_app_Standalone guitar_dsp_tests`
   - Lint: `python3 -m unittest scripts.tests.test_agents_commands scripts.tests.test_init_submodules`
   - Test: `cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF && cmake --build build --target guitar_dsp_app_Standalone guitar_dsp_tests && ctest --test-dir build --output-on-failure --timeout 300 && cmake -B build-asan -S . -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGUITAR_DSP_ASAN=ON -DGUITAR_DSP_UBSAN=ON && cmake --build build-asan --target guitar_dsp_app_Standalone guitar_dsp_tests && ctest --test-dir build-asan --output-on-failure --timeout 300`
   - Build: the same command as Typecheck
   - Dev: `true` (there is no browser app; the apps are checked by hand per AGENTS.md)
2. The Test command is the local merge gate. It runs the Release build (sanitizers explicitly OFF) and CTest, then the sanitizer Debug build (ASan + UBSan, in `build-asan/`) and CTest. Steps are joined only with `&&`, so it exits non-zero if any step fails.
3. `fabrica project infer <worktree> --json` reports all six commands from AGENTS.md (its notes say `AGENTS.md ## Commands sets install, typecheck, lint, test, build, dev`), and no command contains `pnpm` or `npm`.
4. `scripts/dev/init_submodules.sh`, run inside a linked worktree of a repo whose primary checkout has initialized submodules, checks out every submodule at the commit recorded in `HEAD` by cloning from the primary checkout's local module repository (`<git-common-dir>/modules/<name>`), with the `.gitmodules` URL unreachable. When the local module repository lacks the recorded commit, it falls back to the configured submodule URL (`submodule.<name>.url` in `.git/config`, which `git submodule init` seeds from `.gitmodules`). It leaves the shared `<git-common-dir>/config` byte-identical. Run in a primary checkout whose submodules are already at the recorded commits, it changes nothing and exits 0.
5. `.gitignore` ignores `build-asan/`, so the sanitizer build folder never shows in `git status`.
6. The `## Commands` section is the last level-2 section of `AGENTS.md` (after §10). Its text says the table is the gate Fabrica runs locally, that Test is the Release + sanitizer Debug merge gate, and that the Test row switches to `scripts/ci/local.sh` when plan F03 lands. The lines of AGENTS.md before `## Commands` are identical to local `main`'s AGENTS.md.
7. In a clean detached worktree of the branch (`git worktree add --detach <tmp> HEAD`, no prior `build/` or `build-asan/`), running Install, Typecheck, Lint and Test in that order (the order Fabrica's baseline uses) each exits 0. Install clones all three submodules from local objects. The wall-clock time of each command is recorded in the factory report.
8. Before delivery, `git diff <base> HEAD -- AGENTS.md` shows only added lines after the last line of §10, `git merge-tree --write-tree HEAD F02-plans` (read-only) exits 0 with no conflicts, `git diff --stat <base> HEAD -- .github` is empty, and `git diff --name-only <base> HEAD` does not list `.fabrica.json`. After delivery, `git merge-tree --write-tree main F02-plans` in the project repo also exits 0.
9. After delivery, `fabrica jobs run baseline --project guitar-dsp --force` writes `~/.fabrica/baselines/guitar-dsp.json` with `source.ref` `refs/heads/main` at the delivered sha, and install, typecheck, lint and test are green. The report records the result and says which command source the baseline ran: the temporary `.fabrica.json` (expected while it exists) or the AGENTS.md table. If it ran the `.fabrica.json` commands, the report's manual steps tell Todd to delete `/Users/user/GIT/guitar-dsp/.fabrica.json` and re-run the same baseline command so the stored baseline reflects the committed AGENTS.md gate.

## Criteria tests
| # | Test |
|---|---|
| 1 | scripts/tests/test_agents_commands.py > test_commands_table_has_every_fabrica_row |
| 1 | scripts/tests/test_agents_commands.py > test_no_command_contains_a_pipe |
| 1 | scripts/tests/test_agents_commands.py > test_no_command_has_a_machine_path |
| 2 | scripts/tests/test_agents_commands.py > test_test_command_runs_release_then_sanitizer_debug |
| 3 | scripts/tests/test_agents_commands.py > test_no_command_uses_pnpm |
| 4 | scripts/tests/test_init_submodules.py > test_worktree_clones_submodule_from_local_objects_offline |
| 4 | scripts/tests/test_init_submodules.py > test_falls_back_to_gitmodules_url_when_local_lacks_commit |
| 4 | scripts/tests/test_init_submodules.py > test_shared_config_unchanged |
| 4 | scripts/tests/test_init_submodules.py > test_primary_checkout_is_a_no_op |
| 5 | scripts/tests/test_agents_commands.py > test_sanitizer_build_dir_is_gitignored |
| 6 | scripts/tests/test_agents_commands.py > test_commands_section_is_last_and_points_at_f03 |
| 7 | scripts/tests/test_agents_commands.py > test_commands_table_has_every_fabrica_row |
| 8 | scripts/tests/test_agents_commands.py > test_commands_section_is_last_and_points_at_f03 |
| 9 | scripts/tests/test_agents_commands.py > test_no_command_uses_pnpm |

## Approach

All work happens in the Fabrica worktree branched from local `main`. Never check out, rebase, reset or commit on
`F02-plans` or in `/Users/user/GIT/guitar-dsp` itself. Read-only git commands against the project repo are fine.
Never `git add` `.fabrica.json`, and never edit, copy or delete `/Users/user/GIT/guitar-dsp/.fabrica.json`. Do not
copy its absolute paths or `AUTO_FETCH_ASSETS=OFF` into AGENTS.md.

1. **Tests first: AGENTS.md table.** Add `scripts/tests/test_agents_commands.py`. It uses the Python 3 standard
   library `unittest`, like the existing `scripts/tests/test_build_developers_clip.py`. It reads `AGENTS.md` and
   `.gitignore` from the repo root (`Path(__file__).resolve().parents[2]`). It parses the table with the same rule as
   Fabrica's `commandsFromAgentsMd`: the first `## Commands` heading, then the first run of `|` lines, stopping at the
   next `#`/`##` heading. Cells are split on `|`, the label is lowercased, and the command is the first backticked span.
   Tests:
   - `test_commands_table_has_every_fabrica_row`: the labels are exactly install, typecheck, lint, test, build and dev, each with a non-empty command; Build equals Typecheck.
   - `test_no_command_contains_a_pipe`: no command contains `|`. Fabrica splits cells on `|`, so `||` or a pipe would silently truncate a command.
   - `test_test_command_runs_release_then_sanitizer_debug`: the test command contains these, in order: `-DCMAKE_BUILD_TYPE=Release -DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF` (so a reused `build/` cache with sanitizers ON cannot pass as Release), `ctest --test-dir build `, `-DCMAKE_BUILD_TYPE=Debug -DGUITAR_DSP_ASAN=ON -DGUITAR_DSP_UBSAN=ON`, `ctest --test-dir build-asan`. Steps are joined only with `&&` (no `;`).
   - `test_no_command_has_a_machine_path`: no command contains `/Users/`, so the committed gate works in any checkout and never depends on the temporary `.fabrica.json` paths.
   - `test_no_command_uses_pnpm`: no command mentions `pnpm` or `npm`.
   - `test_sanitizer_build_dir_is_gitignored`: `.gitignore` has a `build-asan/` line.
   - `test_commands_section_is_last_and_points_at_f03`: `## Commands` is the last line starting with `## ` in AGENTS.md, and its section text mentions `scripts/ci/local.sh` and `F03`.
   Run `python3 -m unittest scripts.tests.test_agents_commands` from the repo root and see it fail.
2. **Tests first: submodule script.** Add `scripts/tests/test_init_submodules.py` (standard library only; `tempfile`,
   `subprocess` running `git`). Fixture: make an "upstream" repo with one commit. Make a superproject that adds it as a
   submodule named `sub` at path `ext/sub` (`git -c protocol.file.allow=always submodule add --name sub <upstream> ext/sub`),
   and commit. The explicit `--name` makes name and path differ, so the fixture asserts `.git/modules/sub` exists and the
   tests prove the script looks up the module repository by name (git's layout), not by path. In this repo name and
   path are equal (`external/JUCE` and so on), so either would work here, but only the name is correct in general. Then:
   - `test_worktree_clones_submodule_from_local_objects_offline`: rename the upstream directory away (so the `.gitmodules` URL is unreachable), `git worktree add --detach <tmp>/wt HEAD`, run the script in the worktree, and assert `git -C ext/sub rev-parse HEAD` equals the gitlink sha (`git ls-tree HEAD ext/sub`).
   - `test_falls_back_to_gitmodules_url_when_local_lacks_commit`: add a new upstream commit, update the superproject's gitlink to it with a plain commit (without fetching it into `.git/modules/sub`), make a worktree, run the script, and assert the submodule is at the new sha.
   - `test_shared_config_unchanged`: the bytes of `<superproject>/.git/config` are the same before and after running the script in a worktree.
   - `test_primary_checkout_is_a_no_op`: running the script in the primary superproject exits 0 and leaves `git status --porcelain`, `.git/config` and the submodule HEAD unchanged.
   Each test passes `env` with `GIT_CONFIG_GLOBAL=/dev/null`, `GIT_CONFIG_NOSYSTEM=1`, `GIT_AUTHOR_*` / `GIT_COMMITTER_*`
   set, so the user's git config cannot change the result. Git blocks file-transport submodule clones by default, and the
   fixture's upstream is a local path, so the fixture setup and the fallback test (only) also set `GIT_CONFIG_COUNT=1`,
   `GIT_CONFIG_KEY_0=protocol.file.allow`, `GIT_CONFIG_VALUE_0=always` in the env. The offline test must not set it, and
   the script's fallback path must not add `protocol.file.allow` (real URLs are https). See them fail.
3. **`scripts/dev/init_submodules.sh`** (bash, `set -euo pipefail`, executable bit set). It `cd`s to
   `git rev-parse --show-toplevel` and sets `common` to the absolute `git rev-parse --git-common-dir`. Then, for each
   `submodule.<name>.path` in `git config -f .gitmodules --get-regexp '^submodule\..*\.path$'`:
   - It skips the submodule when `git submodule status -- <path>` starts with a space (already at the recorded commit).
   - Otherwise it reads `sha` from `git ls-tree HEAD -- <path>`. If `git -C "$common/modules/<name>" cat-file -e "$sha^{commit}"`
     succeeds, it runs `git -c protocol.file.allow=always -c submodule.<name>.url="$common/modules/<name>" submodule update --init -- <path>`.
     The URL override is passed with `-c` only, so no config file is written.
   - Else it runs `git submodule update --init -- <path>` (network, via the configured submodule URL).
   Finally it runs `git submodule update --init --recursive` for any nested submodules (a no-op today). It prints one
   line per submodule: `local`, `remote` or `ok`. Make step 2's tests pass.
4. **AGENTS.md.** Append a `## Commands` section after §10 (unnumbered, so §1–§10 are untouched; the parser matches
   `^##\s+Commands`). Table header `| Command | Run |`, then the six rows from criterion 1. Below the table, add short
   lines in the AGENTS.md §10 style:
   - This table is the gate Fabrica runs locally. Test is the merge gate: the Release build and the sanitizer Debug build, each with CTest.
   - It runs on this Mac only, never on GitHub.
   - When plan F03 lands, the Test row becomes `scripts/ci/local.sh`.
   - Typecheck and Build are the Release compile (C++ has no separate type check). Dev is `true` because there is no browser app.
   - Install clones submodules from local objects when the primary checkout has them.
   Do not edit any other line of AGENTS.md.
5. **.gitignore.** Add `build-asan/` next to `build/` under "Build artifacts".
6. Run the Lint command; it passes.
7. **Clean-checkout verification (criterion 7).** Run `git worktree add --detach "$(mktemp -d)/c" HEAD` from the
   Fabrica worktree. In it, run the four commands in order with `/usr/bin/time -p`; each must exit 0. Check Install's
   output says `local` for all three submodules. CMake configure runs `scripts/fetch_*.sh` for missing gitignored assets
   (`GUITAR_DSP_AUTO_FETCH_ASSETS` defaults ON) and `external/CMakeLists.txt` FetchContent clones WORLD from GitHub,
   both of which need network; leave those defaults as-is. This step is the only place the committed AGENTS.md commands
   run end to end during the build, because self-check uses the temporary `.fabrica.json`. Record the times, then
   `git worktree remove --force` the temporary worktree.
8. **Fabrica parse check (criterion 3).** Run `fabrica project infer <worktree> --json` and paste the commands and notes into the report.
9. **Merge check (criterion 8), before delivery.** In the Fabrica worktree, with `<base>` the run's base sha: confirm
   `git diff <base> HEAD -- AGENTS.md` has one hunk of added lines only, after the last line of §10; run
   `git merge-tree --write-tree HEAD F02-plans` (read-only; writes no ref, touches no checkout) and expect exit 0; confirm
   `git diff --stat <base> HEAD -- .github` is empty; confirm `git diff --name-only <base> HEAD` does not list
   `.fabrica.json`. If any check fails, fix the branch, or park with `needs-you` if it
   cannot be fixed without touching §1–§10. Do not edit `F02-plans`. After delivery, repeat the merge-tree check as
   `git -C /Users/user/GIT/guitar-dsp merge-tree --write-tree main F02-plans` and record both results in the report.
10. **Baseline (criterion 9).** After delivery, run `fabrica jobs run baseline --project guitar-dsp --force` and record
    the stored baseline's `source` and per-check status in the report. Check `fabrica config validate --project
    /Users/user/GIT/guitar-dsp --json`: if its `sources` still include `.fabrica.json`, the baseline ran the temporary
    commands; say so and add Todd's manual step (delete the untracked `.fabrica.json`, re-run the baseline). If the CLI
    refuses (`home.guarded`), leave the whole baseline as the post-delivery step for Todd under the report's manual checks.

This change sets the project configuration Fabrica reads (the commands it runs) and adds a developer script. It does
not change any GitHub workflow file, CI service configuration, authentication, authorization or migration. It reads no
environment variables. It makes no network call except the `.gitmodules` fallback clone and the existing configure-time
fetches (assets and WORLD).

## Files likely touched
- `AGENTS.md`
- `.gitignore`
- `scripts/dev/init_submodules.sh` (new)
- `scripts/tests/test_agents_commands.py` (new)
- `scripts/tests/test_init_submodules.py` (new)

## Test strategy
- 1: test-after — prevents: an AGENTS.md edit dropping a row or adding a pipe, so Fabrica silently falls back to `pnpm` and every card's self-check fails with `ERR_PNPM_NO_PKG_MANIFEST`.
- 2: test-after — prevents: the sanitizer Debug leg falling out of the gate, so ASan/UBSan bugs (audio-thread overruns) merge unseen.
- 3: test-after — prevents: Fabrica running `pnpm` against a C++ repo (today's red checks).
- 4: strict — prevents: the Install step rewriting the shared `.git/config` (redirecting Todd's submodule URLs), touching the primary checkout, or needing the network for every worktree build.
- 5: test-after — prevents: a stray `build-asan/` folder appearing in `git status` and being committed.
- 6: test-after — prevents: the gate docs drifting from the table, or a §1–§10 edit that conflicts with `F02-plans`.
- 7: none — prevents: nothing new beyond criteria 1 and 4; the clean-checkout run is a one-time check recorded in the report, because a test that builds JUCE twice cannot run inside the Lint command.
- 8: none — prevents: nothing new beyond criterion 6's "section is last" test; the diff and merge-tree checks are a one-time pre-delivery gate (Approach step 9) recorded in the report.
- 9: none — prevents: nothing new beyond criterion 3's `pnpm` test; the baseline refresh is a one-time post-delivery step recorded in the report.

## Test changes

## Dependencies

## Reference exceptions
- `scripts/ci/local.sh`: named in the AGENTS.md `## Commands` section as the future gate; plan F03 creates it.

## Out of scope
- Anything on GitHub: pushing, pull requests, `gh` login or calls, checking or changing Actions settings. Todd chose local-only delivery.
- Editing, disabling or deleting `.github/workflows/ci.yml` or any workflow file. They are preserved as-is; plan F01, task 0 owns `ci.yml`.
- The `F02-plans` branch, its commit `f108cf1`, and Todd's checkout at `/Users/user/GIT/guitar-dsp`: not checked out, rebased, merged or edited. Merging `F02-plans` into `main` is Todd's call; criterion 8 only checks it will merge cleanly.
- Editing AGENTS.md §1–§10, including §3's interim "Release and sanitizer Debug" wording that lives on `F02-plans`: left to `F02-plans` to avoid conflicts.
- Creating `scripts/ci/local.sh`, plan lint and the workflow guard: plan F03. Suggested follow-up card (a dispatched run cannot create cards): "Point AGENTS.md ## Commands Test row at scripts/ci/local.sh", blocked by F03.
- A `testAffected` command (run only the tests related to changed files): CTest has no file-to-test map today, so self-check runs the full Test command.
- iPhone builds and `apps/ios/` checks: by hand, per AGENTS.md.
- Changing `GUITAR_DSP_AUTO_FETCH_ASSETS`, the universal2 architecture setting, or any other CMake option.
- `docs/plans/README.md`: this card is not one of the listed plans.

## Environment and setup
- Toolchain (present on this Mac): Xcode command-line tools, CMake 4.3.3, Ninja, Python 3, git 2.54.
- Registry (already set, verify only): `fabrica config validate --project /Users/user/GIT/guitar-dsp --json` shows `budgets.testSeconds` 7200 and `fullMinutes` 180, and `fabrica project get guitar-dsp --json` shows `autonomy.delivery` `local`. If either differs, park with `needs-you`; do not change the registry.
- The primary checkout's submodule repos exist at `/Users/user/GIT/guitar-dsp/.git/modules/external/{JUCE,Catch2,whisper.cpp}` at the recorded commits (JUCE 8.0.15 `91ad83a`, Catch2 v3.7.1 `fa43b77`, whisper.cpp v1.7.4 `8a9ad78`).
- Network is needed only for the configure-time fetches with the committed commands (`scripts/fetch_*.sh` assets, WORLD via FetchContent), as today.
- Temporary, untracked `/Users/user/GIT/guitar-dsp/.fabrica.json` (Todd's, not committed): it supplies the run's commands until this card lands. `fabrica config validate --project /Users/user/GIT/guitar-dsp --json` lists `.fabrica.json` in `sources` while it exists. Leave it in place.

## Risks
- Run time: a cold Release + Debug ASan/UBSan build of JUCE and whisper.cpp is long, and `CMakeLists.txt` builds universal2 (arm64;x86_64) on macOS, which roughly doubles compile time. The baseline runs Test twice (flake detection). If the 7200 s test budget or the 180-minute run budget is hit, the builder records the measured time and parks with `needs-you`; it does not trim the gate.
- While the temporary `.fabrica.json` exists, self-check and the baseline run its commands, not the committed table, so a mistake in the AGENTS.md commands would not show there. Criterion 7's clean-checkout run and the Lint tests are what exercise the committed table.
- The configure-time asset and WORLD fetches need network and could flake; a failure shows as a red Typecheck, not a code problem.
- A submodule cloned from local objects has its `origin` remote pointing at the local module path. That is fine for build worktrees, and `git submodule sync` restores the `.gitmodules` URL if ever needed.
- The fallback clones from the URL in the shared `.git/config`, not `.gitmodules` directly; if Todd ever edits that URL locally, the fallback follows his edit. That is git's normal behavior and is what Todd's checkout does too.
- `git -c submodule.<name>.url=` precedence: if git ignored the `-c` override, it would fetch from the network. Criterion 4's offline test catches that.
- Local delivery is a fast-forward of `refs/heads/main` while Todd's checkout stays on `F02-plans`. Fabrica's `updateInstead` push only rewrites a checked-out branch's files, so his working tree is untouched.

## Plan review
Reviewer: codex (round 2)
- [blocker] Fixture places submodule `sub` at `ext/sub`, so git would store it at `.git/modules/ext/sub` and the script's `$common/modules/<name>` lookup would miss → changed: git keys module repos by name, which is `ext/sub` only when `--name` is omitted; Approach step 2 now adds it with `submodule add --name sub ... ext/sub` and asserts `.git/modules/sub` exists, so the tests pin lookup-by-name with name ≠ path.

## Open questions
