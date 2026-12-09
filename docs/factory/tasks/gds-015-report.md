# gds-015 report: pinned music-theory-core submodule

## What changed and why

guitar-dsp now includes the shared music theory data as a submodule pinned to commit `3cf4429`. The committed Test command checks that data before it builds anything. Delivery is local only.

## What to check

- [ ] The pinned commit is not on GitHub: other machines and fresh clones cannot fetch it until music-theory-core is published
- [ ] In your own checkout, initialize it with the local override command under "How to try it" (`scripts/dev/init_submodules.sh` alone tries GitHub)
- [ ] Remove or update the temporary `.fabrica.json`: its test commands do not run the theory check or the benchmark
- [ ] One 60-second audio test passed at 297 s of a 300 s limit in the sanitizer run, so it may time out on a busy machine

## Results

- Fresh detached worktree, local install command: all four submodules initialized, theory check 14/14, script tests 43/43.
- Committed Test command from `AGENTS.md`: passed in two parts. First run: theory check passed, Release 561/562, with the 60-second audio test timing out under heavy load. After waiting for load to drop, that test passed alone (16 s), then the sanitizer run passed 562/562 and the benchmark step exited 0.
- Benchmark quick score reports several metrics as failing; that step is a non-blocking report, and this card changes no C++.
- Full self-check: pass at round 4 on the pin-check fix (1373 s; per-test timings unavailable). Push re-ran the build and tests after rebase: pass.
- Fresh no-recurse clone: the documented command checked out `3cf4429` and the theory check passed 14/14.
- Blind tests: off
- Break-it: off

## Fixed

- A focused test needed an initialized submodule, which the plan rules out. It now uses stand-in validators and also checks that a failing validator fails the gate.
- Rebase conflict in the `AGENTS.md` Test row: kept both the theory check and main's benchmark step.
- The machine-local install command now initializes the submodule from the local repository.
- Pre-merge finding r0-1 (pin not reachable from the GitHub URL): `AGENTS.md` now documents the local bootstrap. The pin is still unpublished; Todd approved local-only delivery on 2026-12-08.

- Pre-merge finding r1-1: the theory check ran whatever commit was checked out. It now fails on a commit other than the pin, or on local edits in the submodule.

## Found, not fixed

- Pin `3cf4429` was absent from GitHub when last checked. `.gitmodules` keeps the GitHub URL, so only the local override can fetch it.

## How to try it

```bash
git -c protocol.file.allow=always -c submodule.external/music-theory-core.url=/Users/user/GIT/music-theory-core submodule update --init -- external/music-theory-core
bash scripts/ci/check_music_theory_core.sh
```

## Verification evidence

Trust: 50/100 (Low) · gates 40/40 · criteria 0/30 · review 10/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| risk (optional) | soft | pass | 0 | low: no risk signals |
| premerge-review (optional) | hard | fail | 1 | reviewer=codex sha=ab94fb8d4585d4128cd5e1034866742e1bad7b1d builder=claude mode=ordinary protected=[] delivery=local findingsVersion=1 |
| blind-tests (optional) | hard | pass | 4 |  |
| test-integrity (optional) | hard | pass | 4 |  |
| scope (optional) | soft | pass | 4 |  |
| references (optional) | hard | pass | 4 |  |
| dependencies (optional) | hard | pass | 4 |  |
| self-check | hard | pass | 4 | test-selection: requested=full effective=full changed=5 selected=unknown fallback=none head=226446cc80261a1a7751aa40ca8e38ca730a319b waited 6m for a test slot |
| push | hard | pass | 0 | e2c56cc3cb516841ba4d324c0e57ab112e1f1693 build: cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF -DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF -DFETCHCONTENT_SOURCE_DIR_WORLD=/Users/user/GIT/guitar-dsp/build-tests/_deps/world-src && cmake --build build --parallel 4 --target guitar_dsp_app_Standalone guitar_dsp_tests (51.3s) |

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
- Pre-merge, round 1: fail (blocker 0, major 1, minor 0, nit 0)

### Gaps

- verify.json: missing
- review-state.json: missing
