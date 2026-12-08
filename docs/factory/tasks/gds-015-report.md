# gds-015 report: pinned music-theory-core submodule

## What changed and why

guitar-dsp now includes the shared music theory data as a submodule pinned to commit `3cf4429`. The committed Test command checks that data before it builds anything.

**Not delivered yet:** the pinned commit is not on GitHub, so new checkouts could not fetch it.

## What to check

- [ ] Publish music-theory-core `main`, or approve a local-only override, before delivery
- [ ] Remove or update the temporary `.fabrica.json`: its commands do not run the theory check
- [ ] After delivery, run `scripts/dev/init_submodules.sh` in your checkout

## Results

- Full self-check passed (2352 s). It uses the `.fabrica.json` command, which does not include the theory check or the benchmark step.
- Theory check run separately in a clean detached worktree with a local URL override: 14 of 14 pass.
- The committed Test command from `AGENTS.md` was not run end to end.
- Blind tests: off
- Break-it: off

## Fixed

- A focused test needed an initialized submodule, which the plan rules out. It now uses stand-in validators and also checks that a failing validator fails the gate.
- Rebase conflict in the `AGENTS.md` Test row: kept both the theory check and main's benchmark step.

## Found, not fixed

- Pin `3cf4429` is absent from GitHub (`main` there is `e6feff1`). The `.fabrica.json` install command has no override for it, so later guitar-dsp runs would fail at install after delivery.

## How to try it

```bash
git checkout factory/gds-015-t01b-guitar-dsp-adds-music-theory-core-a
git -c protocol.file.allow=always -c submodule.external/music-theory-core.url=/Users/user/GIT/music-theory-core submodule update --init -- external/music-theory-core
bash scripts/ci/check_music_theory_core.sh
```

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| blind-tests (optional) | hard | pass | 1 |  |
| test-integrity (optional) | hard | pass | 1 |  |
| scope (optional) | soft | pass | 1 |  |
| references (optional) | hard | pass | 1 |  |
| dependencies (optional) | hard | pass | 1 |  |
| self-check | hard | pass | 1 | test-selection: requested=full effective=full changed=5 selected=unknown fallback=none head=a272999b09bec846d8c747b86aedf23a5fa5ef18 |
| push | hard | pass | 0 | 59e343f93ca77083ea78fe527ada00317b0f4ecb |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | `.gitmodules` declares `https://github.com/toddwashere/music-theory-core` at `external/music-theory-core`, and the committed gitlink resolv… | not-run | — |  |
| 2 | A clean checkout can initialize `external/music-theory-core` and run its `tools/check.sh` successfully; the committed local gate invokes th… | not-run | — |  |
| 3 | `AGENTS.md` §2 lists `external/music-theory-core` in the repository map and states that theory data is consumed from that pinned submodule;… | not-run | — |  |
| 4 | The repository's focused tests verify the submodule metadata, exact commit pin, validator command, and AGENTS.md documentation, and the loc… | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing
