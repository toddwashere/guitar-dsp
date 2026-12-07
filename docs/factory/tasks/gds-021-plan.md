# AGENTS.md: state the clean-worktree Whisper asset requirement next to the build commands
Card: gds-021 · Project: guitar-dsp · Lane: express (small, no risky surfaces) · Type: feature

## Intent
Retro of gds-001: a gate command with `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF` cannot pass in a fresh worktree, because the Mac app build copies `Resources/whisper/` (see `src/app/CMakeLists.txt`, `GUITAR_DSP_WHISPER_SRC`) and the model `Resources/whisper/ggml-base.en.bin` is gitignored (`.gitignore`: `Resources/whisper/*.bin`). Only the configure-time fetch in the root `CMakeLists.txt` (`scripts/fetch_whisper.sh`, gated by `GUITAR_DSP_AUTO_FETCH_ASSETS`, default ON) supplies it. AGENTS.md never says this, so planners turned fetching off. Add one paragraph to AGENTS.md §3 and a guard test so the Commands table never turns fetching off.

## Intake notes
- Card type: feature
- Zero questions survived: the card body supplies the exact paragraph and location.
- Assumed (not asked): the paragraph goes in AGENTS.md "## 3. Build and test (Mac)", directly after the "Sanitizer build:" line, because that is where the card's diff hunk anchors; the diff failed to apply only because gds-002 later changed AGENTS.md (added the `## Commands` table), not §3.
- Assumed (not asked): the untracked local `.fabrica.json` in the primary checkout is not edited, because it is untracked machine config and its Install step already copies the model into the worktree (the "earlier step provides the model" exception).

## Acceptance criteria
1. AGENTS.md section "## 3. Build and test (Mac)" contains, directly after the "Sanitizer build:" line, a paragraph stating that fresh worktrees lack the gitignored Whisper model (`Resources/whisper/*.bin`), that the Mac app build needs it, and that `GUITAR_DSP_AUTO_FETCH_ASSETS` stays at its default (ON) in Mac build and gate commands, including `.fabrica.json`, unless an earlier step provides the model.
2. No command in the AGENTS.md `## Commands` table contains `GUITAR_DSP_AUTO_FETCH_ASSETS=OFF`, and a test fails if one is added.
3. The existing `## Commands` table parsing still passes: every existing test in `scripts/tests/test_agents_commands.py` stays green and the table rows are unchanged.

## Criteria tests
| # | Test |
|---|---|
| 1 | scripts/tests/test_agents_commands.py > test_build_section_states_whisper_asset_requirement |
| 2 | scripts/tests/test_agents_commands.py > test_no_command_turns_asset_fetch_off |
| 3 | scripts/tests/test_agents_commands.py > test_commands_table_has_every_fabrica_row |

## Approach
Docs plus one Python test file. No C++, CMake, CI workflow, configuration, auth or migration change.

1. Test first: in `scripts/tests/test_agents_commands.py` (class `AgentsCommandsTest`) add
   - `test_no_command_turns_asset_fetch_off`: for every parsed command, assert `"GUITAR_DSP_AUTO_FETCH_ASSETS=OFF"` is not in it. (Passes today on main; it is a guard for the gds-001 failure.)
   - `test_build_section_states_whisper_asset_requirement`: extract the text between the `## 3. Build and test (Mac)` heading and the next `## ` heading; assert it contains `Resources/whisper/*.bin`, `GUITAR_DSP_AUTO_FETCH_ASSETS`, `ON` and `.fabrica.json`. Run it and see it fail.
2. Edit AGENTS.md: after the line `Sanitizer build: add ...` and its blank line, insert:

   `Fresh worktrees lack the gitignored Whisper model (`Resources/whisper/*.bin`), which the Mac app build needs. Leave `GUITAR_DSP_AUTO_FETCH_ASSETS` at its default (ON) in Mac build and gate commands, including `.fabrica.json`, unless an earlier step provides the model.`

   followed by a blank line. Do not touch the `## Commands` section (it must stay the last `##` heading).
3. Run `python3 -m unittest discover -s scripts/tests` (the project Lint command) and confirm all green. The C++ gate is unaffected (no source change); the builder still runs the project Test command per AGENTS.md §4 step 6.

## Files likely touched
- AGENTS.md
- scripts/tests/test_agents_commands.py

## Test strategy
- 1: test-after — prevents: a later AGENTS.md edit silently dropping the asset note, so the next planner turns fetching off again and a card parks with nothing delivered (as gds-001 did).
- 2: strict — prevents: the Fabrica gate in the Commands table being changed to `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF`, which makes every clean-worktree build fail at the app link step.
- 3: none — prevents: breaking the Commands table Fabrica parses; covered by the existing `test_commands_table_has_every_fabrica_row` and siblings.

## Test changes

## Dependencies

## Reference exceptions

## Out of scope
- Editing the untracked `.fabrica.json` in the primary checkout (it sets `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF` but its Install step copies `ggml-base.en.bin` into the worktree first, which the new paragraph allows). It is local machine config, not a repo file.
- Piper assets (`assets/piper/`), which the same fetch flag covers: the retro only found the Whisper model breaking the build; follow-up card if Piper ever does.
- Changing CMake so the app build tolerates a missing model (would change product behavior; not asked).

## Environment and setup
Build from local `main` (tip `b7b757f` or later), which already has the AGENTS.md `## Commands` table and `scripts/tests/test_agents_commands.py` from gds-002. The primary checkout's `F02-plans` branch predates them; do not plan against it.

## Risks
- The `## Commands` section must stay last and keep its exact row format; editing only §3 avoids that, and criterion 3 guards it.

## Plan review
Reviewer: codex (round 0)
- [blocker] AGENTS.md `## Commands` table and `scripts/tests/test_agents_commands.py` do not exist → rejected: both are on local `main` (landed by gds-002, `b7b757f`); the reviewer read the older `F02-plans` checkout. Made the base explicit under Environment and setup.
- [major] named test file and class are absent, so criteria tests cannot run → rejected: same cause; `AgentsCommandsTest` exists in `scripts/tests/test_agents_commands.py` on `main`.

## Open questions
