# F01: Phase 0 cleanup
Card: gds-003 · Project: guitar-dsp · Lane: full (touches more than 3 files (9)) · Type: feature

## Intent

Leave local `main` clean and known-good before the folder restructure (F06–F08): GitHub Actions can no longer start on its own, the repo root has no loose audio, local build and scratch folders are ignored, the full test suite passes in Release and in the sanitizer Debug build, and a newcomer can configure, build and test on a Mac from `README.md` alone. Source plan: `docs/plans/F01-phase0-cleanup.md` (read it; this card plan is the executable version for Fabrica with local delivery, D52).

Intake notes:
- Card type: feature
- Assumed (not asked): no questions survived intake. The source plan records Todd's decisions (drop the leakage stash, keep the two MP3s moved out of root, no history rewrite, CI local only, D38/D39).
- Assumed (not asked): the precondition "Todd commits his Talk composer work" is met, because commit `dd5bd83` ("iPhone: portrait + safe areas, Talk composer layout") is on `main` and the main checkout's only untracked file is `.fabrica.json`.
- Assumed (not asked): requirement 1 (empty stash) is already met: `git stash list` printed nothing on 2026-12-07. The build re-checks it and records the output; it never drops any stash other than the one the source plan names.
- Assumed (not asked): the June test failures are already fixed on `main` by `5710b25` ("test: fix the 7 stale C++ tests failing on main", card gds-019). Task 5 is now "measure, then fix whatever still fails".
- Assumed (not asked): "push and open the PR" in the source plan's Task 7 is replaced by Fabrica local delivery (D52, AGENTS.md §4): the test results go in the card report, not a PR.

## Acceptance criteria
1. `.github/workflows/ci.yml` has `workflow_dispatch` as its only trigger (no `push`, `pull_request` or `schedule` key under `on:`) and a comment saying CI runs locally (D39). It is the first commit on the branch.
2. The repo root holds no audio files (`*.mp3`, `*.wav`, `*.aif*`, `*.m4a`, `*.flac`). `11labs-gently-speaks-brit-1.mp3` is at `assets/audio/legacy/11labs-gently-speaks-brit-1.mp3` and `11labs-gently-speaks-brit-2-yelling.mp3.mp3` is at `assets/audio/legacy/11labs-gently-speaks-brit-2-yelling.mp3` (moved with `git mv`, so history follows). No tracked file other than `docs/plans/F01-phase0-cleanup.md` and the new test still names the old root paths; the two `docs/superpowers` MP3-import docs point to the new paths.
3. `.gitignore` ignores every local build and scratch folder in use: `build*/` (covers `build/`, `build-asan/`, `build-bake/`, `build-ios/`, `build-kits/`, `build-mac/`, `build-tests/`), `cmake-build-*/`, `temp/` (today only in `.git/info/exclude`), `probe_out/`, `VocalSetRaw/`, `.clone/`, `prebake/*.bake`. No tracked file is ignored (`git ls-files --cached --ignored --exclude-standard` prints nothing).
4. The Test command (the `test` entry in `.fabrica.json`; the same command as the Test row of the `## Commands` table that `main`'s `AGENTS.md` gained in `2ff2768`, gds-002: Release build + CTest, then sanitizer Debug build with ASan+UBSan + CTest) passes on the branch rebased on local `main`. Every test that still fails is fixed (code or test), or, only if it needs a live network service, real hardware or a product decision, given the Catch2 hidden tag `[.network]` or `[.manual]` with a `// Hidden from CI: <reason>` comment on the line directly above its `TEST_CASE`. No test is deleted, and no other skip mechanism is added: no new `SKIP(` call, no `[!mayfail]` or `[!shouldfail]` tag, no `#if 0` under `tests/`, and no hidden tag other than `[.network]`, `[.manual]` and the existing `[.requires_model]`. The skips already on `main` stay as they are (each has a reason string): `SKIP(` in `tests/integration/test_apple_speaking_scene.cpp` (1), `tests/unit/app/test_pack_store_v2.cpp` (2), `tests/unit/audio/test_apple_tts_source.cpp` (2), `tests/unit/audio/test_piper_tts_source.cpp` (2), and `[.requires_model]` in `tests/integration/test_whisper_transcriber.cpp` (2).
5. `README.md` describes the project as it is now and is under 150 lines: what Guitar Speech is (Mac standalone app, AU plugin for Logic, iPhone build, Speak Kits); quick start (prerequisites, `scripts/dev/init_submodules.sh`, configure, build, run the standalone at its real `build/src/app/guitar_dsp_app_artefacts/Release/Standalone/<product>.app` path, test); a short repo map linking `AGENTS.md`; the iPhone build linking `apps/ios/README.md`; kit building linking `tools/kitbuilder/README.md`; links to `docs/plans/README.md` and `docs/superpowers/`. It no longer contains the text "Standalone macOS audio app" or "Phase 5a", and every relative link in it resolves to a file or folder in the repo.

## Criteria tests
| # | Test |
|---|---|
| 1 | scripts/tests/test_phase0_cleanup.py > test_ci_workflow_runs_only_on_workflow_dispatch |
| 2 | scripts/tests/test_phase0_cleanup.py > test_repo_root_has_no_audio_files |
| 2 | scripts/tests/test_phase0_cleanup.py > test_legacy_mp3s_live_in_assets_audio_legacy |
| 3 | scripts/tests/test_phase0_cleanup.py > test_gitignore_covers_local_build_and_scratch_folders |
| 3 | scripts/tests/test_phase0_cleanup.py > test_no_tracked_file_is_ignored |
| 4 | scripts/tests/test_phase0_cleanup.py > test_hidden_catch2_tests_state_a_reason |
| 4 | scripts/tests/test_phase0_cleanup.py > test_no_new_skip_mechanisms_in_tests |
| 5 | scripts/tests/test_phase0_cleanup.py > test_readme_is_current_and_its_links_resolve |

## Approach

Work in the Fabrica worktree branched from local `main` (branch `factory/gds-003-...`). Follow the source plan's tasks in order and tick its checkboxes in `docs/plans/F01-phase0-cleanup.md` as each lands (AGENTS.md §4.3). Commit per task (Todd wants granular commits).

0. **CI trigger (first commit).** Replace the `on:` block of `.github/workflows/ci.yml` with `on:\n  workflow_dispatch:` and a comment: `# CI runs locally (scripts/ci/local.sh, AGENTS.md §3, D39). This workflow only runs when started by hand.` Leave the jobs untouched. This changes **CI configuration**. Never start a GitHub Actions run, never push.
1. **Precondition and stash.** Record `git -C <main checkout> status --short` and `git stash list` in the ledger. The stash is shared across worktrees; if it is non-empty and `stash@{0}` is exactly "pre-merge: stale subagent leakage from main worktree", drop only that one; any other stash → park the card (`needs-you`) instead of touching it.
2. **MP3s.** `mkdir -p assets/audio/legacy`, then `git mv` both files to the clean names in AC 2. Update the five mentions in `docs/superpowers/plans/2026-06-19-mp3-import-and-gspeak-persistence.md` (lines ~1204, 1206, 1230) and `docs/superpowers/specs/2026-06-19-mp3-import-and-gspeak-persistence-design.md` (lines ~149, 362) to the new paths. Leave the F01 plan's own "Move:" line as the historical record. In a worktree the MP3s exist only if checked out (they are tracked, no LFS yet), so `git mv` works there.
3. **`.gitignore`.** Replace the scattered `build/`, `build-asan/`, `build-tests/`, `build-ios/`, `build-mac/`, `build-kits/`, `build-bake/` lines with one `build*/` line (check first with `git ls-files 'build*'` that nothing tracked matches), and add `temp/` and `.clone/`. Keep `probe_out/`, `VocalSetRaw/`, `prebake/*.bake` and the other entries. Run `git status --ignored --short` in the main checkout to find any other untracked tool output and add it.
4. **Tests.** Run the Test command (the `test` entry in `.fabrica.json`: AGENTS.md `## Commands` Test row plus `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF` and the local FETCHCONTENT path) in Release and sanitizer Debug. Record pass/fail counts and failing test names **before** any fix in the ledger/report. For each failure follow AC 4; fix real ASan/UBSan findings instead of turning sanitizers off. HTTP client tests use the existing `IHttpTransport` fake (`src/ai/IHttpTransport.h`), not a live service. Record counts **after**, plus a list of every test tagged out of CI with its reason.
5. **README.** Rewrite to AC 5. Take the product name from `GUITAR_DSP_PRODUCT_NAME` in `src/app/CMakeLists.txt` (today "Guitar Speak"; B03 renames it later, so say the app is being renamed to Guitar Speech rather than inventing a path). Use the `## Commands` rows of `main`'s `AGENTS.md` (added by gds-002; the worktree branches from `main`, so it is there) for configure/build/test so the two stay in step. Keep the `GUITAR_DSP_REGENERATE_GOLDENS=1` golden-regeneration note and the AU/Logic pointer to `docs/au-logic-setup.md`; drop the outdated conversational-AI "(new)" and phase status text.
6. **Guard tests.** Add `scripts/tests/test_phase0_cleanup.py` (stdlib `unittest` only, run by the Lint command `python3 -m unittest discover -s scripts/tests`). It finds the repo root from `__file__`, reads files, and calls `git` via `subprocess` (`git check-ignore -q`, `git ls-files -ci --exclude-standard`, `git ls-files`). `test_hidden_catch2_tests_state_a_reason` scans `tests/**/*.cpp` for `TEST_CASE` lines whose tags contain `[.network]` or `[.manual]` and asserts the previous line matches `// Hidden from CI: \S`. `test_no_new_skip_mechanisms_in_tests` counts, per file under `tests/`, `SKIP(` calls and hidden tags (`[.` followed by a name) other than `[.network]`/`[.manual]`, and asserts the result equals the baseline listed in AC 4 exactly (a new file or a higher count fails); it also asserts there is no `[!mayfail]`, `[!shouldfail]`, bare `[.]` tag, or `#if 0` line under `tests/`. `test_readme_is_current_and_its_links_resolve` checks the line count, the two banned phrases, the required links, and that every relative markdown link target exists. If main's `AGENTS.md` Lint row lists test modules explicitly (it names `scripts.tests.test_agents_commands scripts.tests.test_init_submodules`), add `scripts.tests.test_phase0_cleanup` to that row too and keep `scripts/tests/test_agents_commands.py` passing.
7. **Status.** In the same change set `docs/plans/README.md` F01 status to Done and the F01 plan's `**Status:**` to Done (AGENTS.md §4.9). Run the full gate once more on the branch rebased on latest local `main`; put the before/after results and the hidden-test list in the card report, plus Todd's manual checks (standalone starts and Sing/Talk/Synth play; AU loads and plays in Logic).

No auth, authorization, migration, route or dependency changes. The only configuration change is the CI workflow trigger and `.gitignore`.

## Files likely touched
- `.github/workflows/ci.yml`
- `.gitignore`
- `11labs-gently-speaks-brit-1.mp3` → `assets/audio/legacy/11labs-gently-speaks-brit-1.mp3` (rename)
- `11labs-gently-speaks-brit-2-yelling.mp3.mp3` → `assets/audio/legacy/11labs-gently-speaks-brit-2-yelling.mp3` (rename)
- `docs/superpowers/plans/2026-06-19-mp3-import-and-gspeak-persistence.md`
- `docs/superpowers/specs/2026-06-19-mp3-import-and-gspeak-persistence-design.md`
- `README.md`
- `AGENTS.md` (Lint row only, if it lists modules)
- `docs/plans/README.md`, `docs/plans/F01-phase0-cleanup.md` (status and ticks)
- `scripts/tests/test_phase0_cleanup.py` (new)
- Any failing test under `tests/` or the `src/` code it tests (only if the gate shows a failure)

## Test strategy
- 1: test-after — prevents: someone restores `push`/`pull_request` triggers and every push burns paid GitHub Actions minutes on the private repo.
- 2: test-after — prevents: audio drifting back into the repo root, or the docs' manual-test steps pointing at files that no longer exist.
- 3: test-after — prevents: a build or scratch folder showing up as untracked (and being committed by an agent's `git add -A`), or a broad pattern like `build*/` silently ignoring a tracked file.
- 4: strict for any real code bug the gate exposes (write or keep the failing Catch2 test, then fix) — prevents: shipping a sanitizer-detected bug or a hidden test with no stated reason that nobody ever re-enables. The gate itself is the main check; the guard test only enforces the reason comment.
- 5: test-after — prevents: a README whose links or build steps are dead, so a new agent cannot build from it.

## Test changes

## Dependencies

## Reference exceptions
- `scripts/ci/local.sh`: named in the ci.yml comment and README as the future local gate; plan F03 (gds-004) creates it.

## Out of scope
- Moving source folders or renaming the app or targets (F06, B03).
- Git LFS for the MP3s and other binaries (F05); no history rewrite (D38).
- Creating `scripts/ci/local.sh` (F03).
- Fixing feature bugs not shown by a failing test.
- Pushing or opening a GitHub PR: local delivery (D52) replaces the source plan's "Push and open the PR".
- `.fabrica.json` in the main checkout (untracked Fabrica config): whether to commit or ignore it is Todd's call, not tool output; leave it alone.
- Deleting `temp/` contents or any other untracked folder: only ignore them.
- Manual checks (standalone sound, AU in Logic): Todd does these by hand; the report lists them.

## Environment and setup
- Run the `.fabrica.json` Install command in the worktree first (initialises JUCE, Catch2 and whisper.cpp submodules from local objects and copies the Whisper model).
- The Test command uses `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF` and `-DFETCHCONTENT_SOURCE_DIR_WORLD=/Users/user/GIT/guitar-dsp/build-tests/_deps/world-src` so no network fetch is needed.
- Python 3 standard library only for the guard tests.
- The full gate (two configurations) takes a long time; the project test budget is 7200 s.

## Risks
- `build*/` could match a tracked path; the Approach checks `git ls-files 'build*'` first, and `test_no_tracked_file_is_ignored` catches it.
- A test may fail only under ASan/UBSan; fix the real bug rather than disabling the sanitizer. Any expected-value change or hiding of a test parks the build for Todd's approval.
- The stash is shared with the main checkout; the build never drops anything except the named leakage stash.
- README product name will change again in B03; the README reads the name from CMake facts as of today to avoid a broken path.

## Plan review
Reviewer: codex (round 0)
- [major] AGENTS.md has no `## Commands` section → changed: the reviewer read the planning checkout (branch `F02-plans`); `main`'s `AGENTS.md` has the table since `2ff2768` (gds-002), and the worktree branches from `main`. AC 4 and the Approach now name the `test` entry in `.fabrica.json` as the executable command and cite the commit.
- [major] Test changes says no tests while the plan adds `scripts/tests/test_phase0_cleanup.py` → changed: removed the confusing comment. Test changes lists only deleted/skipped/weakened tests; the new guard module is an addition and is listed under Files likely touched and Criteria tests.
- [major] Guard test only rejects `[!mayfail]`, not `SKIP()`, `#if 0` or bare `[.]` → changed: AC 4 now lists the existing skips on `main` as a baseline, and a new test `test_no_new_skip_mechanisms_in_tests` fails on any new `SKIP(`, hidden tag outside `[.network]`/`[.manual]`/`[.requires_model]`, `[!mayfail]`, `[!shouldfail]`, bare `[.]`, or `#if 0` under `tests/`.

## Open questions
