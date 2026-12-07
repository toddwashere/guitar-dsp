# F03: CI: required checks and plan lint

**Status:** Ready
**Roadmap item:** F03 · **Size:** S · **App:** Infra
**Depends on:** F01 · **Branch:** `F03-ci`

## Goal

Every PR gets a fast, trustworthy answer: does the Mac app build, do the tests pass, are the plan files consistent. Agents rely on it, so it must be green on `main` and quick enough that agents wait for it.

## Context

- `.github/workflows/ci.yml` today: one job, `macos-14`, matrix Debug (ASan + UBSan) and Release; builds the standalone and the tests; `ctest`. Triggers on push and PR to `main`.
- `AGENTS.md` §4: agents watch their own CI and fix failures before review.
- D37 (plans in the repo, one PR per plan), D39 (no iPhone build in CI yet).

## Decisions already made (don't re-decide)

- Mac build and tests only; iPhone checked by hand (D39).
- The Linux build of core waits until after the restructure (F06–F08).

## Scope

**In:** speed and reliability of the existing job, a plan-lint job, LFS handling in checkout, concurrency, docs.
**Out:** iOS or Windows builds, release packaging, code signing.

## Requirements

1. CI runs on every PR and every push to `main`; a newer push to the same PR cancels the older run.
2. The build uses a compiler cache (ccache or sccache) so a typical PR finishes the Release job in under ~15 minutes (record the before/after times in the PR).
3. Checkout does not download Git LFS files unless a test needs them (`lfs: false`); if some tests do need kits, they fetch only the files they need, and the PR says which.
4. A new `plans` job checks `docs/plans/`: each plan file has the template's required headings (Goal, Scope, Requirements, Tasks, Acceptance criteria) and a Status line; every plan listed in `docs/plans/README.md` exists; every `Depends on` ID is either listed in README.md or marked as not yet planned. It runs in under a minute on `ubuntu-latest`.
5. The job names are stable so Todd can mark them required in GitHub branch protection: `build-and-test (Debug)`, `build-and-test (Release)`, `plans`.
6. Test output on failure shows the failing test names in the job summary (e.g. JUnit report from ctest).

## Interfaces and files

Modify: `.github/workflows/ci.yml`. Create: `scripts/ci/check_plans.py` (Python 3, standard library only) and `scripts/ci/README.md` (what each check does, how to run it locally).

## Tasks

- [ ] 1. Add `concurrency` (group by workflow and ref, cancel in progress).
- [ ] 2. Add ccache or sccache to the build job with GitHub's cache action; measure before/after.
- [ ] 3. Set `lfs: false` on checkout; check whether any test reads LFS-tracked files and handle it (after F05 lands, rerun this check).
- [ ] 4. Write `scripts/ci/check_plans.py` with a test of its own (a bad plan fixture fails, a good one passes); add the `plans` job.
- [ ] 5. Add a ctest JUnit report and publish failing test names to the job summary.
- [ ] 6. Document in `scripts/ci/README.md` and link it from `AGENTS.md` §3.

## Acceptance criteria

- [ ] CI green on the PR; timings before/after in the PR description.
- [ ] A deliberately broken plan file (in a throwaway commit or the script's own test) makes `plans` fail with a clear message.
- [ ] Job names match requirement 5.

## Manual checks (for Todd)

- In GitHub: Settings -> Branches -> add a rule for `main` requiring the three checks to pass before merging. (Agents can't change repository settings.)

## Risks and notes

- `macos-14` runners are slower and costlier than Linux; keep the macOS work to build and test.

## Open questions

(none yet)
