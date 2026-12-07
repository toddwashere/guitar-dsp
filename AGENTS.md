# AGENTS.md: rules for every agent working in this repo

This file is for any AI agent (Claude Code, Codex/ChatGPT, others) and any human contributor. `CLAUDE.md` points here.

## 1. What this repo is

Guitar Speech (formerly Guitar Speak): a JUCE/C++ instrument that makes a guitar talk, sing and become other instruments. It ships today as a Mac standalone app, a Mac AU plugin (Logic), and an iPhone build. A second app, Fret Bard (songwriting, practice, games), will share the same code later.

- Product and architecture direction: `docs/plans/DECISIONS.md` and the Guitar Speak project docs.
- What to build next: `docs/plans/README.md` (the plan index). The roadmap and priorities live in the "Guitar Speech and Fret Bard roadmap" Sheet; the index links to it.
- History: `docs/superpowers/specs/` and `docs/superpowers/plans/` hold earlier designs and plans. Read the relevant ones; don't rewrite them.

## 2. Repo map (today; the restructure in plans F06–F08 will change it)

```
src/audio/     DSP: vocoder, pitch tracking, onsets, kit player (KeyedPlayer), TTS sources, effects
src/ai/        LLM clients (Apple, Anthropic, Ollama), STT, ConversationEngine
src/app/       JUCE plugin processor + editor + panels, SimpleView (main screen), PackStore (.gspeak kits)
src/scenes/    scene JSON engine        src/midi/  FCB1010 + MIDI routing
src/ml/        RAVE (optional)          src/util/  logging
apps/ios/      iPhone app (SwiftUI Live/Songs tabs) + iOS build of the plugin
tests/         Catch2 unit, integration, golden tests
tools/         kitbuilder, kit_check, pack_test, simulators and other utilities
assets/        scenes, kits, clips, brand
```

## 3. Build and test (Mac)

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target guitar_dsp_app_Standalone
cmake --build build --target guitar_dsp_tests
ctest --test-dir build --output-on-failure --timeout 300
```

Sanitizer build: add `-DCMAKE_BUILD_TYPE=Debug -DGUITAR_DSP_ASAN=ON -DGUITAR_DSP_UBSAN=ON`.

**CI runs locally, never on GitHub.** Run `scripts/ci/local.sh` (created by plan F03; until then, run the commands above in Release and in the sanitizer Debug build). It is the merge gate. GitHub Actions costs money on this private repo, so:
- never push a workflow that runs on `push`, `pull_request` or a schedule; workflows may only use `workflow_dispatch`;
- never start a GitHub Actions run;
- paste the local CI summary into the PR instead.
iPhone: see `apps/ios/README.md`. iPhone builds need Xcode 27 and a real device; they are checked by hand with a checklist, not in CI.

## 4. How work flows

1. **Pick a plan** from `docs/plans/README.md` whose status is "Ready" and whose dependencies are done. Work only on that plan.
2. **Branch:** `<ID>-<short-name>` from the latest `main` (e.g. `F01-phase0-cleanup`). Never commit to `main` directly.
3. **Follow the plan's tasks in order,** ticking the checkboxes in the plan file as you go (commit the ticks with the work).
4. **Tests first** for logic: write the failing test, then the code.
5. **Open one PR per plan.** Title `<ID>: <plan title>`. Description: link to the plan, what changed, the acceptance criteria as a checklist with each one ticked or explained, and anything left for a human to check by hand.
6. **Run local CI** (`scripts/ci/local.sh`) on your branch, rebased on the latest `main`. If it fails, fix it and run it again. Paste its summary into the PR. Don't ask for review while it fails.
7. **Review:** a second agent (preferably a different model) reviews the PR against the plan's acceptance criteria and these rules. It either approves or leaves concrete change requests; the author fixes them and the reviewer checks again.
8. **Merge fast.** As soon as local CI passes on the branch rebased on the latest `main` and the reviewer has approved, the agent squash-merges the PR into `main` (`gh pr merge --squash --delete-branch`) and deletes the branch. Todd reviews plans up front, not every PR; he checks the apps by hand later. Keep PRs small so they merge within hours.
9. **Update the plan status** in `docs/plans/README.md` in the same PR (Ready -> Done).
10. **If `main` breaks** after a merge, the fastest fix is `git revert` of that squash commit in a new PR, then fix forward.
11. **Never merge** with failing local CI, without the second agent's approval, or a PR that changes `DECISIONS.md`, deletes tests, or touches another plan's scope: those wait for Todd.

If a plan is wrong, unclear, or would need a product decision: stop, write the question under "Open questions" in the plan, and say so in the PR. Don't guess on product decisions.

## 5. Don't touch

- Anything outside the plan's scope. Note unrelated problems in the PR description instead of fixing them.
- Other people's branches, stashes or uncommitted work.
- `docs/plans/DECISIONS.md` entries: propose changes in the PR description; Todd decides.
- Bundled content (`assets/kits/`, clips, captures) unless the plan is about content.
- Git history: no force pushes, no history rewrites.

## 6. Real-time audio rules (non-negotiable)

Code that runs on the audio thread (`processBlock` and everything it calls):
- no memory allocation or freeing, no locks or waits, no file or network I/O, no logging that allocates, no exceptions;
- pass data to and from other threads through the existing lock-free queues (`LockFreeSPSCRing` and friends);
- guard against NaN/Inf (see `NaNInfGuard.h`) and keep output bounded.

LLM, speech-to-text, TTS synthesis and ML inference run on background threads only.

## 7. Code rules

- C++20, JUCE, the naming and style of the surrounding code. Small files: split a file that grows past ~800 lines along clear lines.
- Shared by default: logic goes in shared modules, not in app or UI code. UI files hold UI.
- No Apple, Swift or JUCE GUI types in shared core code (after F06–F08 this is enforced by folder).
- No GPL or non-commercial code or content in the apps. Record every bundled third-party asset with its source and licence.
- Large binaries (audio, kits, models, captures, IRs) go through Git LFS (see `.gitattributes`). Commit generated files only when their content changes.

## 8. Tests worth writing

Write tests where a silent break would hurt users or block other agents:
- theory and detection logic against test vectors and recorded takes;
- DSP safety: silence in -> silence out, no NaN/Inf, bounded output, stored renders for refactors;
- file formats: round-trip, old versions load, malformed files are rejected without crashing;
- anything the plan's acceptance criteria name.

Skip UI snapshot tests, tests of trivial code and coverage targets. Anything that changes the sound needs a human listening check: say so in the PR.

## 9. Definition of done

- The plan's acceptance criteria are all met (or explained in the PR).
- Local CI (`scripts/ci/local.sh`) passes on the branch rebased on the latest `main`.
- A second agent has reviewed it.
- Docs touched by the change are updated (README, plan status, `apps/ios/README.md` if relevant).
- Manual checks the plan lists are written in the PR for Todd.

## 10. Writing style (docs, UI text, PRs)

Short, plain sentences. Specific numbers and file names. UI copy follows the brand voice: talk like a guitarist, sound first, tech second.
