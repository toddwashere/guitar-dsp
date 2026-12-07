# F03: Local CI script and plan lint

**Status:** Ready
**Roadmap item:** F03 · **Size:** S · **App:** Infra
**Depends on:** F01 · **Branch:** `F03-local-ci`

## Goal

One command on a Mac, `scripts/ci/local.sh`, gives every agent the same answer CI used to: does the app build, do the tests pass, are the plan files consistent. It is the merge gate. **Nothing runs on GitHub Actions**, so there are no Actions charges.

## Context

- `.github/workflows/ci.yml` today: `macos-14`, Debug (ASan + UBSan) and Release; builds `guitar_dsp_app_Standalone` and `guitar_dsp_tests`; `ctest`. F01 switches its triggers to `workflow_dispatch` only.
- `AGENTS.md` §3 and §4: agents run local CI and paste the summary into the PR.
- D37 (merge flow), D39 (local CI only).

## Decisions already made (don't re-decide)

- **CI runs locally only.** No workflow may trigger on `push`, `pull_request` or `schedule` (D39). Todd does not want to pay for GitHub Actions minutes.
- Mac build and tests only; iPhone builds are checked by hand.
- The Linux build of core waits until after the restructure (F06–F08).

## Scope

**In:** `scripts/ci/local.sh`, plan lint, a summary file, speed (ccache), docs, a guard against workflows that run automatically.
**Out:** iOS or Windows builds, release packaging, code signing, anything on GitHub-hosted runners.

## Requirements

1. `scripts/ci/local.sh` runs, in order, stopping at the first failure:
   1. plan lint (`scripts/ci/check_plans.py`);
   2. workflow guard (`scripts/ci/check_workflows.py`): fails if any file in `.github/workflows/` has a trigger other than `workflow_dispatch`;
   3. Release configure + build of `guitar_dsp_app_Standalone` and `guitar_dsp_tests` + `ctest`;
   4. Debug configure with ASan + UBSan + build + `ctest`.
2. It uses separate build folders (`build-ci-release/`, `build-ci-debug/`, git-ignored) so it never disturbs a developer's `build/`.
3. It uses ccache if installed (`brew install ccache`) and says how to install it if not; record a cold and a warm run time in the PR.
4. `--quick` runs only plan lint, the workflow guard and the Release build and tests (for small doc or script changes); the full run is required before merging any code change.
5. It writes a short summary to `build-ci-summary.txt` and prints it: date, git commit, each step pass/fail with time, failing test names. Agents paste this summary into the PR.
6. Plan lint checks `docs/plans/`: each plan has the template's required headings (Goal, Scope, Requirements, Tasks, Acceptance criteria) and a Status line; every plan listed in `docs/plans/README.md` exists; every `Depends on` ID is listed in README.md or marked as not yet planned. Python 3 standard library only, under a second.
7. Exit code 0 only if every step passed.

## Interfaces and files

Create: `scripts/ci/local.sh`, `scripts/ci/check_plans.py`, `scripts/ci/check_workflows.py`, `scripts/ci/README.md`.
Modify: `.gitignore` (build-ci folders, summary file), `AGENTS.md` §3 (replace the interim wording with the script), `.github/workflows/ci.yml` (keep `workflow_dispatch` only, add a header comment pointing to the local script).

## Tasks

- [ ] 1. Write `check_plans.py` with its own small test (a bad plan fixture fails with a clear message, a good one passes).
- [ ] 2. Write `check_workflows.py` (fails on any trigger other than `workflow_dispatch`) with a test.
- [ ] 3. Write `local.sh` with the steps, folders, `--quick`, ccache detection and the summary.
- [ ] 4. Run it cold and warm; record times in the PR.
- [ ] 5. Write `scripts/ci/README.md` (what each step does, how to run, how to read the summary) and update `AGENTS.md` §3.

## Acceptance criteria

- [ ] `scripts/ci/local.sh` passes on the branch; its summary is in the PR.
- [ ] A broken plan fixture makes plan lint fail; a workflow with `on: push` makes the workflow guard fail.
- [ ] No workflow in `.github/workflows/` can start automatically.

## Manual checks (for Todd)

- Run `scripts/ci/local.sh` once on your Mac; it should finish green.
- Optional: in GitHub, Settings -> Actions -> General, disable Actions for this repo entirely as a second safety net.

## Risks and notes

- A full local run takes a while (two configurations); `--quick` keeps small changes fast, but code changes always get the full run before merging.
- Agents on other machines need the same toolchain: Xcode command-line tools, CMake, Ninja, Python 3.

## Open questions

(none yet)
