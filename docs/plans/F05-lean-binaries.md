# F05: Keep big binaries lean (Git LFS)

**Status:** Ready
**Roadmap item:** F05 · **Size:** M · **App:** Infra
**Depends on:** F01 · **Branch:** `F05-lean-binaries`

## Goal

Stop `.git` from growing with every kit or audio change: only the latest version of each large binary is downloaded on checkout, and regenerating a kit that didn't change produces no change at all.

## Context

- `.git` is 717 MB. 23 `.gspeak` kits are committed (largest: `assets/kits/Sports Arena.gspeak`, 8 MB); every committed version stays in history.
- Kits are built by `tools/kitbuilder/` (`build.py`, `add_previews.py`; see its README).
- `tools/kitbuilder/add_previews.py` writes the preview into the zip with `date_time=localtime()`, so each rebuild changes the file's bytes even when nothing else changed. The same may apply in `build.py` and in the app's `GspeakBundle`/`PackStore` writers.
- D38: LFS from now on, no history rewrite.

## Decisions already made (don't re-decide)

- Use Git LFS for large binaries from now on (Todd, 2026-12-06). No history rewrite, no force push.
- Content stays in the repo; no download server (D31).

## Scope

**In:** `.gitattributes`, moving current large binaries to LFS pointers in a new commit, deterministic kit builds, docs, CI checkout.
**Out:** shrinking existing history; changing kit contents; the licence ledger (K02).

## Requirements

1. `.gitattributes` tracks with LFS: `*.gspeak`, `*.wav`, `*.mp3`, `*.aif`, `*.aiff`, `*.flac`, `*.ogg`, `*.nam`, `*.onnx`, `*.ir.wav` (covered by `*.wav`), `*.mlpackage`/`*.mlmodelc` if present, and any other binary over 1 MB that the agent finds tracked (list them in the PR). Small text fixtures stay in git.
2. Every currently tracked file matching those patterns is converted to an LFS pointer in one commit (`git add --renormalize .`), without rewriting history.
3. Building the same kit twice from the same sources produces byte-identical `.gspeak` files: fixed zip timestamps (e.g. 1980-01-01 or a `SOURCE_DATE_EPOCH`), sorted entries, fixed compression settings, no machine-specific paths in manifests. Same for any other generator that writes committed binaries.
4. A check (`tools/kitbuilder` test or script) rebuilds one small kit twice and compares hashes; it runs in CI or in the kitbuilder tests.
5. The README (and `tools/kitbuilder/README.md`) say: install Git LFS (`brew install git-lfs`, `git lfs install`) before cloning; regenerate kits only when their sources change; commit a regenerated kit only if `git status` shows it changed.
6. **Cost check first (Todd doesn't want extra GitHub charges):** before enabling LFS, look up the repo owner's GitHub LFS storage and bandwidth allowance and estimate the LFS size (current large binaries) and monthly bandwidth (clones on Todd's machines and agents' machines). If it would exceed the free allowance, stop after requirement 3 (deterministic builds), skip LFS, and say so in the PR.

## Interfaces and files

Create: `.gitattributes`. Modify: `tools/kitbuilder/add_previews.py`, `tools/kitbuilder/build.py` (and any other writer found), `README.md`, `tools/kitbuilder/README.md`, `AGENTS.md` §7 if wording needs it. Check `src/audio/GspeakBundle.cpp` and `src/app/PackStore.cpp`: kits users save in the app don't need to be deterministic, but note it in the PR.

## Tasks

- [ ] 1. List tracked binaries over 1 MB and by extension (`git ls-files | xargs du -k`); put the list in the PR.
- [ ] 2. Write `.gitattributes`; run `git lfs install` and `git add --renormalize .`; commit ("Move large binaries to Git LFS").
- [ ] 3. Make kitbuilder output deterministic (timestamps, entry order, compression); add the twice-build hash check.
- [ ] 4. Rebuild all kits once with the deterministic builder and commit them (this one commit will change them all); rebuild again and confirm `git status` shows nothing.
- [ ] 5. Update the READMEs; run local CI.
- [ ] 0. (Do first) The cost check in requirement 6; record the numbers in the PR. If LFS would cost money, skip tasks 2 and the LFS parts of 5.

## Acceptance criteria

- [ ] `git lfs ls-files` lists all kits and large audio; `git ls-files` shows no non-LFS binary over 1 MB (or each exception is explained).
- [ ] Rebuilding all kits a second time leaves `git status` clean.
- [ ] A fresh clone with LFS installed builds and runs the app with kits loading.
- [ ] Local CI passes; the LFS cost check is in the PR.

## Manual checks (for Todd)

- Install Git LFS on each Mac you use (`brew install git-lfs && git lfs install`) before pulling this change.
- Open the app: every kit still loads and plays.

## Risks and notes

- Clones made without Git LFS installed get pointer files instead of kits; the app should show "kit file missing or not downloaded" rather than crash (note it in the PR if it doesn't).
- LFS bandwidth counts every clone that downloads LFS files. There is no GitHub-hosted CI (D39), so only real clones count.

## Open questions

(none yet)
