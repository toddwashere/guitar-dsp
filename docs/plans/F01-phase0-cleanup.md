# F01: Phase 0 cleanup

**Status:** Ready
**Roadmap item:** F01 · **Size:** M · **App:** Infra
**Depends on:** Todd commits or parks his uncommitted Talk composer work (`TalkComposerLayout`, SimpleView/PluginEditor changes) · **Branch:** `F01-phase0-cleanup`

## Goal

A clean, known-good `main` before the restructure (F06–F08): every test passes locally, the working tree has no leftovers, and a new agent can build and test from the README alone. If something breaks during the restructure, we then know the restructure caused it.

## Context

- `AGENTS.md` (build and test commands, workflow).
- `docs/superpowers/specs/2026-12-01-mobile-port-design.md` §4 lists cleanup items as of 2026-12-01 (some are done).
- `.github/workflows/ci.yml` runs on GitHub's `macos-14` runners on every push and PR, which costs Actions minutes. D39: CI runs locally only, so this plan switches it to manual-only first. The local CI script itself comes in F03.
- In June the suite had 7 failures (AnthropicClient and OllamaClient HTTP tests, 2 x PluginState AI defaults, ClipBankPlayer anchor mode, PhonemeSteppedTTSPlayer coda). The current state is unknown: measure it first.

## Decisions already made (don't re-decide)

- Drop the stash `stash@{0}` ("pre-merge: stale subagent leakage from main worktree"). Todd, 2026-12-06.
- Keep the two root MP3s, moved out of the root. Todd, 2026-12-06.
- No history rewrite (D38). LFS is plan F05, not this plan.
- CI runs locally only; GitHub Actions must not run automatically (D39).

## Scope

**In:** stopping automatic GitHub Actions runs, stash, root files, `.gitignore`, test failures, README.
**Out:** moving source folders or renaming anything (F06, B03); LFS (F05); the local CI script (F03); fixing feature bugs not shown by a failing test.

## Requirements

0. `.github/workflows/ci.yml` triggers only on `workflow_dispatch` (no `push`, `pull_request` or `schedule`), with a comment saying CI runs locally (D39).
1. `git stash list` is empty.
2. The repo root holds only project-level files and folders (no loose audio). The two MP3s live in `assets/audio/legacy/` with clean names, and every reference to them is updated.
3. `.gitignore` covers every local build and scratch folder in use (`build*/`, `temp/`, `probe_out/`, `VocalSetRaw/` and any other untracked tool output found).
4. On a clean clone, the Mac configure, build of `guitar_dsp_app_Standalone` and `guitar_dsp_tests`, and `ctest` all succeed, in both the Release and the sanitizer Debug configuration.
5. Every test failure is either fixed or, if it needs a network service or a product decision, marked so it doesn't run in CI (Catch2 tag `[.network]` or `[.manual]`) with a one-line reason. No test is deleted or silently skipped.
6. `README.md` describes the project as it is now (see Task 6).

## Interfaces and files

Modify: `.gitignore`, `README.md`, failing tests or the code they test, and the two docs that mention the MP3s (`docs/superpowers/plans/2026-06-19-mp3-import-and-gspeak-persistence.md`, `docs/superpowers/specs/2026-06-19-mp3-import-and-gspeak-persistence-design.md`).
Move: `11labs-gently-speaks-brit-1.mp3` -> `assets/audio/legacy/11labs-gently-speaks-brit-1.mp3`; `11labs-gently-speaks-brit-2-yelling.mp3.mp3` -> `assets/audio/legacy/11labs-gently-speaks-brit-2-yelling.mp3`.

## Tasks

- [x] 0. First commit on the branch: change `.github/workflows/ci.yml` to `on: workflow_dispatch` only, with a comment pointing to local CI (D39).
- [x] 1. Confirm the precondition: `git status` on `main` is clean (Todd's work committed). If not, stop and ask.
- [x] 2. Run `git stash list`; if `stash@{0}` is the "pre-merge: stale subagent leakage" stash, run `git stash drop stash@{0}`. Don't drop any other stash.
- [x] 3. Create the branch. `git mv` the two MP3s into `assets/audio/legacy/` with the clean names; update the two doc references.
- [x] 4. List untracked folders (`git status --ignored`); add any local build or scratch folder that isn't ignored to `.gitignore`. Don't ignore anything that is tracked.
- [ ] 5. Build and run the full suite in Release and in sanitizer Debug. Record the results (pass/fail counts, failing test names) in the PR. For each failure: fix the code or the test, or tag it `[.network]`/`[.manual]` with a reason if it needs a live service, real hardware, or a product decision.
- [x] 6. Rewrite `README.md`: what the project is (Guitar Speech, the Mac app, AU plugin, iPhone build, Speak Kits); quick start (prerequisites, configure, build, run, test); where things live (short repo map, link to `AGENTS.md`); the iPhone build (link to `apps/ios/README.md`); how kits are built (`tools/kitbuilder/README.md`); links to `docs/plans/README.md` and `docs/superpowers/`. Remove the outdated "standalone macOS app" and Phase 5a status text. Keep it under ~150 lines.
- [ ] 7. Run the AGENTS.md §3 commands in Release and in the sanitizer Debug build; paste the results into the PR. Push and open the PR (no GitHub Actions will run).

## Acceptance criteria

- [ ] `git stash list` empty; no audio files in the repo root.
- [ ] Local build and tests pass in both Debug (sanitizers) and Release; results in the PR.
- [ ] `ci.yml` cannot start automatically.
- [ ] PR lists the test results before and after, and every test tagged out of CI with its reason.
- [ ] A reviewer following only the README can configure, build and test on a Mac.

## Manual checks (for Todd)

- Open the Mac standalone: it starts, Sing/Talk/Synth play as before.
- Load the AU in Logic: it appears and plays.

## Risks and notes

- Some tests may fail only under ASan/UBSan; fix the real bug rather than turning the sanitizer off.
- HTTP client tests may need a fake transport (`IHttpTransport` exists) instead of a live service.

## Open questions

(none yet)
