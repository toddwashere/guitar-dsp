# Q06: Manual device checklists
Card: gds-027 · Project: guitar-dsp · Lane: full (touches more than 3 files (9)) · Type: feature

## Intent

Give Todd a ~15-minute smoke checklist for every internal build and a longer full checklist for external betas, as Markdown in `docs/qa/`, plus a script that starts a per-build results file, so the things automated tests can't catch (audio routes, hardware, hosts, feel) get checked every time. Source plan: `docs/plans/Q06-device-checklists.md` (Approved).

## Intake notes

- Card type: feature
- Assumed (not asked): the approved Q06 plan is the source of truth because the card points at it and it lists no open questions.
- Assumed (not asked): "every Approved plan" means every `docs/plans/*.md` with a `## Manual checks (for Todd)` section whose `**Status:**` line does not start with `Draft`, excluding `PLAN-TEMPLATE.md`, because README D52 treats "Ready" plans as approved and the per-file Status lines mix "Ready" and "Approved".
- Assumed (not asked): coverage is traced with a stable tag `<PlanID>.<n>` (for example `G07.2`), where `<PlanID>` is the filename prefix matching `^[A-Z]\d{2}(-[A-Z]\d{2})?` and `<n>` is the 1-based position of the bullet or numbered item in that plan's Manual checks section, because plans use both `-` and `1.` list styles and no plan has item IDs today.
- Assumed (not asked): version comes from a repo-root `VERSION` file when present (G22a adds it), otherwise from the `project(guitar_dsp VERSION x.y.z ...)` line in `CMakeLists.txt`; build = `git rev-list --count HEAD`, matching G22 requirement 2.
- Assumed (not asked): `docs/release/beta.md` does not exist yet (G22d creates it), so the G22 link is handled by G22d, not here; G22 requirement 6 already names "Q06 checklist run on the build".

## Acceptance criteria

1. `docs/qa/smoke.md` exists with one table row per check, covering: install from TestFlight, first launch and onboarding, the feedback rule with speaker and with headphones, play three kits, Talk, one rig, record and loop, plugin loads in one host, and no crash. It has at most 15 check rows so it stays around 15 minutes.
2. `docs/qa/full.md` exists and contains every smoke check (by reference to or repetition of each smoke row) plus rows for: wired headphones, USB interface, Bluetooth warning, unplugging mid-play, phone call, Siri, other audio apps, background and foreground, low battery mode, all kit categories, all factory rigs, looper with pedal, host matrix (links `docs/qa/hosts.md` from G21), tone listening check, CPU and memory glance, AI consent flow (L02), and "Send diagnostics" (Q05).
3. Every check table in `smoke.md` and `full.md` has the columns `ID | Check | Steps | Expected | Result (pass/fail) | Notes | Source`, and every row has non-empty Steps and Expected cells.
4. `scripts/qa/new-results.sh smoke|full [--device "<name>"]` writes `docs/qa/results/<version>-<build>-<smoke|full>.md`: a header with version, build number, commit hash, date, device (or `TODO` when `--device` is omitted) and tester placeholder, followed by the chosen checklist's tables. It prints the path, exits non-zero with a usage message for any other kind, and refuses to overwrite an existing results file. The output directory can be overridden with `QA_RESULTS_DIR` (used by tests). `docs/qa/results/.gitkeep` keeps the folder in git.
5. Every manual check item in every non-Draft plan (as defined in the intake notes) has its `<PlanID>.<n>` tag in the Source column of a `smoke.md` or `full.md` row, or is listed in `docs/qa/one-time.md` as `- <PlanID>.<n>: <short reason it is one-time>`. A plan added later with untagged manual checks fails the test.
6. `AGENTS.md` §9 Definition of done gains one line: plans that add user-visible features add their manual checks to `docs/qa/smoke.md` or `docs/qa/full.md` (tagged `<PlanID>.<n>`) or to `docs/qa/one-time.md`.
7. The `AGENTS.md` `## Commands` Lint row becomes `python3 -m unittest discover -s scripts/tests` (the same command `.fabrica.json` already runs), so both gate sources execute the new QA tests; that lint passes, and an independent second-model review approves before delivery.

## Criteria tests

| # | Test |
|---|---|
| 1 | `scripts/tests/test_qa_checklists.py` > `QaChecklistsTest.test_smoke_covers_required_checks_and_stays_short` |
| 2 | `scripts/tests/test_qa_checklists.py` > `QaChecklistsTest.test_full_includes_smoke_and_required_checks` |
| 3 | `scripts/tests/test_qa_checklists.py` > `QaChecklistsTest.test_every_check_row_has_steps_expected_result_notes_source` |
| 4 | `scripts/tests/test_qa_checklists.py` > `NewResultsScriptTest.test_creates_results_file_with_build_info` |
| 4 | `scripts/tests/test_qa_checklists.py` > `NewResultsScriptTest.test_full_kind_uses_full_checklist_and_filename` |
| 4 | `scripts/tests/test_qa_checklists.py` > `NewResultsScriptTest.test_missing_device_writes_todo` |
| 4 | `scripts/tests/test_qa_checklists.py` > `NewResultsScriptTest.test_rejects_unknown_kind_and_refuses_overwrite` |
| 5 | `scripts/tests/test_qa_checklists.py` > `QaChecklistsTest.test_every_plan_manual_check_is_in_a_checklist_or_one_time` |
| 6 | `scripts/tests/test_qa_checklists.py` > `QaChecklistsTest.test_agents_md_tells_plans_to_add_manual_checks` |
| 7 | `scripts/tests/test_agents_commands.py` > `AgentsCommandsTest.test_lint_row_runs_unittest_discovery` |

## Approach

1. Write the test first (`scripts/tests/test_qa_checklists.py`, stdlib `unittest`, same style as `test_agents_commands.py`, `REPO = Path(__file__).resolve().parents[2]`). Helpers: parse Markdown tables in a checklist (rows whose first cell matches `S\d{2}` in smoke or `F\d{2}` in full); parse each plan's `## Manual checks (for Todd)` section up to the next `## ` heading, counting lines that start with `- ` or `\d+\. ` as items; read the plan's `**Status:**` line and skip ones starting with `Draft`; parse `docs/qa/one-time.md` for `- <tag>:` lines. Required-topic checks for criteria 1 and 2 look for a case-insensitive keyword per topic in the Check column (keep the keyword list in the test, one per required topic).
2. Write `docs/qa/smoke.md` (IDs `S01`…, ≤ 15 rows) and `docs/qa/full.md` (a first section stating "Run every smoke row S01–Sxx first" with the smoke rows repeated or referenced by ID, then rows `F01`…). Source cells carry the `<PlanID>.<n>` tags from the plans' manual checks (for example G25.2 for the speaker rule, G07.1 for record and loop, G21.1 for the host load) or `Q06` for checks that come only from this plan. Write `docs/qa/one-time.md` for checks that are run once rather than per build (for example B03.1 data-folder rename, F05.1 install Git LFS, G22.1 App Store Connect setup, K01.2 lawyer review, L02.3 publish policy, B02.1 read the name report, Q08-Q09.1 read the benchmark report). Every check uses short plain sentences per AGENTS.md §10.
3. Write `scripts/qa/new-results.sh` (bash, `set -euo pipefail`, executable). Resolve the repo root from the script location; read version from `VERSION` if present else the `project(guitar_dsp VERSION ...)` line in `CMakeLists.txt`; build via `git rev-list --count HEAD`; commit via `git rev-parse --short HEAD`; date via `date +%Y-%m-%d`; output dir `${QA_RESULTS_DIR:-$ROOT/docs/qa/results}`. Write the header, then append the checklist file. No network, no secrets, no environment reads other than `QA_RESULTS_DIR`.
4. The script test copies nothing into the real repo: it runs the script with `QA_RESULTS_DIR` set to a `tempfile.TemporaryDirectory()`, asserts the filename `<version>-<build>-smoke.md` (computing the expected version and build the same way from the repo), asserts the header contains build, commit and the `--device` value, asserts a second run fails without changing the file, and asserts `new-results.sh bogus` exits non-zero. Separate tests run `full` (filename ends `-full.md` and the body contains a full-only row such as the host-matrix check) and omit `--device` (header shows `Device: TODO`).
5. Add the one AGENTS.md line under §9. Change the `## Commands` Lint row from the two named modules to `python3 -m unittest discover -s scripts/tests` (discovery runs all 14 existing tests green today) and add `test_lint_row_runs_unittest_discovery` to `scripts/tests/test_agents_commands.py` asserting the lint command contains `unittest discover -s scripts/tests`. This is a gate-configuration change (the local lint command); no CI workflow, auth or migration changes.
6. Update `docs/plans/Q06-device-checklists.md` task checkbox and status per AGENTS.md "docs touched" rule. Otherwise this changes docs and adds one shell script; no app code, authentication or migration changes.

## Files likely touched

- `docs/qa/smoke.md`
- `docs/qa/full.md`
- `docs/qa/one-time.md`
- `docs/qa/results/.gitkeep`
- `scripts/qa/new-results.sh`
- `scripts/tests/test_qa_checklists.py`
- `scripts/tests/test_agents_commands.py` (one added test)
- `AGENTS.md`
- `docs/plans/Q06-device-checklists.md` (status/checkbox only)

## Test strategy

- 1: test-after — prevents: the smoke list losing a required check or growing past what Todd will actually run.
- 2: test-after — prevents: the external-beta checklist silently dropping an audio-route, interruption or store-rule check.
- 3: test-after — prevents: a row added without steps or an expected result, so a tester can't tell pass from fail.
- 4: strict — prevents: a results file with the wrong build number or commit (untraceable result), or a rerun clobbering a completed results file.
- 5: test-after — prevents: a plan's manual checks never reaching a checklist, so they are skipped on every build.
- 6: test-after — prevents: future plan authors not knowing they must add checks, which criterion 5's test would only surface as a lint failure.
- 7: test-after — prevents: the AGENTS.md lint row drifting back to named modules, so new `scripts/tests` files (including the QA tests) silently stop running in that gate.

## Test changes

## Dependencies

## Reference exceptions

- `docs/qa/hosts.md` is created by G21; `full.md` links it before it exists.
- `docs/release/beta.md` and `VERSION` are created by G22; the checklists may mention them and the script reads `VERSION` only when present.

## Out of scope

- Adding a link from `docs/release/beta.md` (G22d creates that doc; G22 requirement 6 already lists "Q06 checklist run on the build"). Suggested follow-up: G22d links `docs/qa/full.md` and `scripts/qa/new-results.sh`.
- Automated UI tests and latency measurement (G02, deferred).
- Running the checklists on a device (Todd's manual check below).
- Adding item IDs inside existing plans; tags are derived from list position instead.

## Environment and setup

None. The test needs `bash`, `git` and `python3` (already used by the lint command). It must write only inside a temporary directory via `QA_RESULTS_DIR`.

Manual check for Todd: run `scripts/qa/new-results.sh smoke --device "<your iPhone>"`, then the smoke checklist once on Beta 0; trim anything that takes too long (Q06.1).

## Risks

- Tags are positional: reordering a plan's manual checks shifts tags. The test catches the mismatch for untagged items but not a swapped meaning; keep plan manual-check edits append-only and note this in `one-time.md`'s intro.
- The smoke list must stay short or it won't get run; the ≤ 15-row cap guards it.
- Keyword checks for required topics can be satisfied by a weak row; the second-model review reads the content.

## Plan review

Reviewer: codex (round 0)
- [major] AGENTS.md Lint row runs only two named modules, so the new QA tests would not run there → changed: criterion 7 switches the row to `unittest discover -s scripts/tests` (already the `.fabrica.json` lint) and adds a guard test in `test_agents_commands.py`.
- [major] No test for omitted `--device` → changed: added `test_missing_device_writes_todo`.
- [major] Script tests covered only `smoke` → changed: added `test_full_kind_uses_full_checklist_and_filename`.

## Open questions
