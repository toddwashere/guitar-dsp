# T01b: Add music-theory-core as a pinned guitar-dsp submodule
Card: gds-015 · Project: guitar-dsp · Lane: full (adds a repository dependency and changes the local validation gate) · Type: feature

## Intent

Wire the verified `music-theory-core` T01 delivery into guitar-dsp as `external/music-theory-core`, and make the local gate validate the pinned theory data before building.

## Acceptance criteria
1. `.gitmodules` declares `https://github.com/toddwashere/music-theory-core` at `external/music-theory-core`, and the committed gitlink resolves to exact local main commit `3cf44290212de9e2e4074a8f50ff474b345c5482`.
2. A clean checkout can initialize `external/music-theory-core` and run its `tools/check.sh` successfully; the committed local gate invokes that validator before the CMake/CTest checks and fails if validation fails.
3. `AGENTS.md` §2 lists `external/music-theory-core` in the repository map and states that theory data is consumed from that pinned submodule; no unrelated sections are changed.
4. The repository's focused tests verify the submodule metadata, exact commit pin, validator command, and AGENTS.md documentation, and the local gate passes with the pinned data.

## Criteria tests
| # | Test |
|---|---|
| 1 | `scripts/tests/test_music_theory_submodule.py` > `test_submodule_metadata_points_to_music_theory_core` |
| 1 | `scripts/tests/test_music_theory_submodule.py` > `test_submodule_gitlink_matches_the_verified_commit` |
| 2 | `scripts/tests/test_music_theory_submodule.py` > `test_local_gate_validates_pinned_theory_data_before_build` |
| 3 | `scripts/tests/test_music_theory_submodule.py` > `test_agents_repo_map_documents_theory_submodule` |
| 4 | `scripts/tests/test_music_theory_submodule.py` > `test_gate_helper_is_executable_and_fail_closed_for_missing_submodule` |

## Approach

1. Pin the verified Music Theory T01 delivery `3cf44290212de9e2e4074a8f50ff474b345c5482`, reachable from local main. No release tag is needed.
2. Initialize the submodule from the local Music Theory checkout with a per-command URL override and per-command file protocol permission. Preserve the canonical URL as portable metadata and check out the exact approved SHA; commit only the `.gitmodules` entry and gitlink, not generated or unrelated content from the submodule.
3. Add a small local-gate helper at `scripts/ci/check_music_theory_core.sh` that requires the submodule directory and runs `bash external/music-theory-core/tools/check.sh` from the repository root. Make the helper fail closed when the submodule is missing or the validator returns non-zero.
4. Update the committed local Test command in `AGENTS.md` so the theory validator runs before the existing Release and sanitizer CMake/CTest legs. Chain steps with `&&` only; do not add `;` or `|`, machine-specific paths, network fetches, or automatic GitHub Actions. If `scripts/ci/local.sh` exists when building, update that script instead and keep the helper as the single validation implementation. The untracked root `.fabrica.json` is a machine-local override and is not edited; the report must call out that its temporary command does not include this new check until Todd removes or updates it.
5. Add the submodule to the §2 repository map and document that future theory consumers read versioned data from `external/music-theory-core`.
6. Write focused standard-library tests first for metadata, pinning, gate ordering, and documentation. Run the focused tests and the repository lint/test commands. Verify initialization in a clean detached worktree using the normal submodule setup command, then run the committed gate with the submodule at the recorded commit. Unit tests inspect the gitlink and scripts without requiring an initialized submodule; initialization and validator execution are explicit integration checks.

This changes repository dependency metadata and the local validation gate. It does not change CMake targets, runtime audio code, GitHub workflows, authentication, authorization, migrations, or bundled content.

## Files likely touched
- `.gitmodules`
- `external/music-theory-core` (new gitlink; contents remain in the submodule repository)
- `AGENTS.md`
- `scripts/ci/check_music_theory_core.sh`
- `scripts/ci/local.sh` (only if F03 has landed; otherwise no file is created here)
- `scripts/tests/test_music_theory_submodule.py`

## Test strategy
- 1: strict — prevents an unpinned or wrong theory repository from silently changing the facts used by later detection and theory work.
- 2: strict — prevents invalid shared JSON from reaching builds and later consumers.
- 3: test-after — prevents the repository map and consumption instructions from omitting the dependency needed by future contributors.
- 4: test-after — prevents the checked-in gate from drifting away from the documented submodule and validator behavior.

## Test changes

This card adds tests only; no existing assertions are weakened or changed.

## Dependencies

None. The music-theory-core repository is a git submodule, not an npm package.

## Reference exceptions

- `external/music-theory-core/tools/check.sh`: supplied by the verified local Music Theory commit and absent from the current checkout until the submodule is initialized.
- `scripts/ci/local.sh`: supplied by the later F03 plan if that plan lands before this card is built; the helper and AGENTS.md interim command are the fallback.
- `.fabrica.json`: an untracked machine-local command override already present in the primary checkout; it is intentionally not changed or committed by this card.

## Out of scope

- Porting music-theory logic to C++ or TypeScript; those are T04/T05 work.
- Changing helpcalc to consume the shared JSON; that is T02 in the helpcalc repository.
- Adding or changing theory data, schemas, vectors, or the `music-theory-core` release tag; those belong to T01/T03.
- Adding automatic GitHub Actions or publishing branches; local-only delivery rules remain in force.
- Updating the temporary `.fabrica.json` command override; Todd can remove it after delivery so Fabrica reads the committed commands.

## Environment and setup

- Initialize the repository's submodules with `scripts/dev/init_submodules.sh` when available, or the repository's existing install command.
- Run the shipped offline gate with `bash tools/check.sh` from the submodule and use the Node version it requires.
- The clean-checkout verification must use the exact gitlink recorded by the branch and must not rewrite shared git configuration.

## Risks

- If the approved SHA is absent from the local repository, report the missing SHA. Do not fetch from GitHub or select another revision.
- The local gate currently comes from the committed `AGENTS.md` command table while F03 is pending; preserve the existing Release and sanitizer checks when inserting validation.
- Submodule initialization can accidentally record a moving branch instead of a fixed revision; verify that the indexed gitlink equals `3cf44290212de9e2e4074a8f50ff474b345c5482`.

## Plan review

Reviewer: claude (round 0, different harness)
- [major] The temporary `.fabrica.json` command override would otherwise bypass the validator → changed: defined the committed gate as authoritative, prohibited editing the untracked override, and required the report to call out the temporary mismatch.
- [major] The new submodule may not be initialized by the temporary install override → changed: added a clean-worktree initialization integration check using the normal submodule setup command.
- [minor] The new unit test was absent from the explicit lint list → changed: plan updates the AGENTS.md Lint row to include `scripts.tests.test_music_theory_submodule`.
- [minor] Existing command tests reject pipes and semicolon-separated steps → changed: plan explicitly requires `&&`-only gate chaining and keeps existing command tests green.
- [minor] Unit tests could fail before submodule initialization → changed: unit tests inspect metadata/scripts only; initialization and validator execution are separate integration checks.

## Open questions
