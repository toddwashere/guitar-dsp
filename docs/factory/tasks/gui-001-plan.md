# Q08a foundation: benchmark label format, targets, and synthetic fixtures
Card: gui-001 · Project: guitar-dsp · Lane: full (touches more than 3 files (13)) · Type: feature

## Intent

Lay the self-contained base of the Q08 detection benchmark (`docs/plans/Q08-Q09-detection-benchmark.md`, requirements 1, 2 and the Q09 targets table): a written common label format for note events and chord segments, a stdlib-only Python loader and validator for it, the exact Q09 `benchmark/targets.json`, and tiny hand-written synthetic fixtures with unit tests. Everything is new files under `benchmark/`. The parent card gds-016 builds the dataset adapters, scoring, report, CLI, and the CI and `.gitignore` wiring on top of this.

## Acceptance criteria
1. `benchmark/labels/FORMAT.md` specifies the clip label file: top-level `schemaVersion` (integer, `1`), `clip` (non-empty string id), `source` (non-empty string, for example `guitarset/mic`, `guitar-techs/di`, `lab/phone`, `synthetic`), `notes` (list) and `chords` (list). A note event is `{"onset", "offset", "midi", "string"}` (seconds, seconds, MIDI number, string index 0–5 with 0 = low E, or `null`/absent when unknown). A chord segment is `{"start", "end", "symbol", "chordId"}` (seconds, seconds, Harte-style symbol such as `C:maj`, `G:7` or `N` for no chord, and a music-theory-core chord id string or `null`). The doc states every validation rule listed in criterion 3 and says these field names match guitar-live-notes' `glnotes.guitarset.parse_notes` output.
2. `benchmark/label_format.py` `load_clip(path)` reads a label file and returns a dict with notes sorted by `(onset, midi, string)` with a `null` string ordered before 0, and chords sorted by `start`; `dump_clip(clip, path)` writes it back as UTF-8 JSON. Loading, dumping and loading again gives an identical dict for every valid fixture.
3. `validate_clip(data)` raises `LabelError` (a `ValueError` subclass) whose message names the clip and the offending field for each of these, and accepts everything else: wrong or missing `schemaVersion`; missing or empty `clip` / `source`; `notes` or `chords` not a list; a note or chord item that is not a JSON object; a note missing `onset`, `offset` or `midi`; a chord segment missing `start`, `end` or `symbol`; a note with a non-finite (NaN/Infinity) or negative `onset` or `offset`, `offset < onset`, `midi` non-finite or outside `[0, 128)`, or `string` not an integer in 0–5 (booleans rejected); a chord segment with non-finite or negative times, `end <= start`, an empty `symbol`, `chordId` neither string nor `null`, or overlapping another segment; unknown top-level, note or chord keys. `string` and `chordId` are the only optional item keys; when absent they load as `null`.
4. A note list in the exact shape guitar-live-notes produces (float `midi`, integer `string`, no other keys) validates unchanged, and a note without `string` validates and loads with `string` set to `null` (the Guitar-TECHS MIDI-derived shape).
5. `benchmark/targets.json` holds exactly the seven Q09 targets, each `{"id", "feature", "metric", "comparison", "value", "unit"}`, with `schemaVersion: 1` and a `source` line naming the Q08/Q09 plan and "Todd, 2026-12-06": `tuner.cents_error_median` `<=` 3 cents; `tuner.cents_error_p95` `<=` 5 cents; `single_note.pitch_octave_accuracy` `>=` 0.98 ratio; `chord.time_accuracy` `>=` 0.90 ratio; `chord.change_latency_s` `<=` 0.3 s; `chord.flicker_per_minute` `<=` 1 per minute; `draft_tab.note_onset_50ms_accuracy` `>=` 0.85 ratio. Ids are unique; `comparison` is only `<=` or `>=`.
6. `benchmark/labels/fixtures/` holds small hand-written label files, no audio and no downloads: `valid/single_notes.json` (three sustained single notes on known strings), `valid/strum_and_chords.json` (a six-note strum within 22 ms plus `G:maj` → `C:maj` → `N` chord segments, one with a `chordId`), `valid/glnotes_shape.json` (criterion 4's shape), and one file per rejection in `invalid/` (at least: `offset_before_onset.json`, `string_out_of_range.json`, `overlapping_chords.json`, `nan_onset.json`, `infinite_offset.json`, `note_missing_midi.json`, `chord_not_object.json`, `unknown_key.json`, `bad_schema_version.json`). Every `valid/` file loads; every `invalid/` file raises `LabelError`.
7. `benchmark/README.md` says what the folder is, points to `labels/FORMAT.md` and `targets.json`, gives the test command `python3 -m unittest discover -s benchmark/tests -t benchmark`, and states that datasets, scoring, report and CLI come with gds-016.

## Criteria tests
| # | Test |
|---|---|
| 1 | benchmark/tests/test_label_format.py > test_format_doc_names_every_field_and_rule |
| 2 | benchmark/tests/test_label_format.py > test_load_sorts_notes_and_chords |
| 2 | benchmark/tests/test_label_format.py > test_valid_fixtures_round_trip |
| 2 | benchmark/tests/test_label_format.py > test_sort_ties_unknown_string_before_known |
| 3 | benchmark/tests/test_label_format.py > test_rejects_each_invalid_case_with_field_in_message |
| 3 | benchmark/tests/test_label_format.py > test_rejects_boolean_string_index |
| 3 | benchmark/tests/test_label_format.py > test_rejects_malformed_items_with_label_error |
| 4 | benchmark/tests/test_label_format.py > test_accepts_glnotes_note_shape |
| 4 | benchmark/tests/test_label_format.py > test_missing_string_loads_as_null |
| 5 | benchmark/tests/test_targets.py > test_targets_match_q09_table_exactly |
| 5 | benchmark/tests/test_targets.py > test_target_ids_unique_and_comparisons_valid |
| 6 | benchmark/tests/test_label_format.py > test_every_invalid_fixture_is_rejected |
| 6 | benchmark/tests/test_label_format.py > test_valid_fixtures_round_trip |
| 7 | benchmark/tests/test_readme.py > test_readme_points_to_format_targets_and_test_command |

## Approach

- Python 3 standard library only (`json`, `math`, `pathlib`, `unittest`). No new packages; `mir_eval`, `numpy` and `jsonschema` are not installed in the gate's Python (`/opt/miniconda3/bin/python3`, 3.12) and are not needed here.
- Field names follow guitar-live-notes (`~/GIT/guitar-live-notes`, MIT, commit `315df73`): `glnotes.guitarset.parse_notes` emits `{"onset", "offset", "midi", "string"}` with float `midi` and string 0–5 (GuitarSet `data_source`, 0 = low E); `glnotes.guitar_techs.midi_notes` emits the same without `string`; `glnotes.evaluate.reference_notes` rounds `midi` for exact-pitch scoring. Keeping these names lets gds-016 copy those modules without a translation layer. This card copies no glnotes code, so no MIT notice is needed yet; the README notes the commit used for compatibility.
- `midi` stays a float in the file (GuitarSet stores the mean pitch); scorers round. Note `offset == onset` is allowed because glnotes allows it.
- Chord symbols are stored as given (GuitarSet JAMS uses Harte syntax). `chordId` is optional and `null` for now: music-theory-core (T01, `external/music-theory-core`) has no `data/chords.json` yet, so the id mapping is gds-016's job after T01b. The format reserves the field so no format change is needed later.
- Sorting uses the key `(onset, midi, -1 if string is None else string)` so mixed known and unknown strings never compare `None` with `int`.
- Each item is checked to be a `dict` with its required keys before any field access, so malformed input always raises `LabelError`, never `KeyError`/`TypeError`.
- `json.load` accepts `NaN`/`Infinity`; the validator rejects them via `math.isfinite`. `bool` is rejected where an int or number is expected (`isinstance(x, bool)` check first).
- Module layout: `benchmark/label_format.py` (named to avoid clashing with the `benchmark/labels/` directory). `benchmark/tests/__init__.py` (empty) makes the test folder importable, which `unittest discover -s benchmark/tests -t benchmark` requires; `-t benchmark` puts `benchmark/` on `sys.path` so tests `import label_format`. Fixture paths are built from `Path(__file__)`, so tests pass from any working directory.
- No configuration, CI, authentication, authorization or migration changes. `scripts/ci/`, `.gitignore`, `src/` and the existing `scripts/tests` lint command are not touched, so the configured gate does not discover these tests; the builder runs them explicitly (see Environment and setup) and records the output in the card report.

### Tasks (test first)
1. Create empty `benchmark/tests/__init__.py`. Write `benchmark/tests/test_targets.py` with the two targets tests (fail: no file). Write `benchmark/targets.json`. Pass.
2. Write the `valid/` and `invalid/` fixtures and `benchmark/tests/test_label_format.py` with all its tests (fail: no module). Write `benchmark/label_format.py` (`LabelError`, `validate_clip`, `load_clip`, `dump_clip`). Pass.
3. Write `benchmark/labels/FORMAT.md` and `benchmark/README.md`, and their doc tests (`test_format_doc_names_every_field_and_rule` checks each field name and each rule keyword appears; `test_readme_points_to_format_targets_and_test_command`). Pass.
4. Run the benchmark tests and the configured gate; commit per task.

## Files likely touched
- benchmark/README.md
- benchmark/targets.json
- benchmark/label_format.py
- benchmark/labels/FORMAT.md
- benchmark/labels/fixtures/valid/single_notes.json
- benchmark/labels/fixtures/valid/strum_and_chords.json
- benchmark/labels/fixtures/valid/glnotes_shape.json
- benchmark/labels/fixtures/invalid/*.json (nine or more small files)
- benchmark/tests/__init__.py
- benchmark/tests/test_label_format.py
- benchmark/tests/test_targets.py
- benchmark/tests/test_readme.py

## Test strategy
- 1: test-after — prevents: the spec drifting from the validator (a field or rule documented differently from what the code enforces), which would make gds-016's adapters write files the loader rejects.
- 2: strict — prevents: label files changing on a load/save cycle or arriving unsorted, which would silently shift scores between runs.
- 3: strict — prevents: malformed labels (NaN times, impossible strings, overlapping chords) entering the scorer and producing wrong but plausible metrics.
- 4: strict — prevents: an incompatibility with guitar-live-notes' note shape that would force gds-016 to rewrite the copied dataset code.
- 5: strict — prevents: a mistyped target (wrong value or flipped comparison) making a failing detector report a pass against Todd's agreed Q09 numbers.
- 6: test-after — prevents: a fixture that no longer exercises its rule (an invalid file that accidentally validates).
- 7: test-after — prevents: the README's test command going stale, so other agents copy a command that runs no tests.

## Test changes

## Dependencies

## Reference exceptions
- gds-016: the parent card, named in the README as the owner of later work; it is a card id, not a file.
- external/music-theory-core: named in FORMAT.md as the future source of `chordId`; the submodule arrives with T01b.

## Out of scope
- Dataset download and preparation (GuitarSet, Guitar-TECHS), lab-take labeling, copying glnotes modules and the MIT notice, `score.py`, metrics, pattern diagnostics, `report.md`, baselines, the `--quick` subset: parent card gds-016.
- Wiring `benchmark/tests` into the local gate (`scripts/ci/local.sh` or the lint command) and `.gitignore` entries for caches and reports: gds-016, after F01/F03 (the card forbids touching existing CI and `.gitignore`).
- Mapping chord symbols to music-theory-core `chordId`s and the "major/minor only" vs "full vocabulary" scoring split: gds-016 after T01b, since music-theory-core has no chord data yet.
- A helper that compares a score to a target (pass/fail): belongs with the scoring CLI in gds-016.
- Q08b guided recorder design: gds-016 (README section).
- Any change to `src/`, `scripts/`, CI, `.gitignore`, user recordings, `docs/plans/` roadmap files, or the plan status in `docs/plans/README.md` (Q08a is only partly done by this card).

## Environment and setup
- No env vars, services or downloads. Python 3 (the repo's `python3`, 3.12) standard library only.
- Run the new tests with `python3 -m unittest discover -s benchmark/tests -t benchmark -v` from the repo root; record the output in the card report, because the configured gate's lint step (`python3 -m unittest discover -s scripts/tests`) does not discover them.
- The configured gate (CMake Release + sanitizer builds and ctest) still runs and must pass; this card changes no C++.

## Risks
- The configured gate does not run these tests until gds-016 wires them in, so a later edit could break them unnoticed. Mitigated by the README command and the card report; wiring is explicitly gds-016's.
- Field names chosen now constrain gds-016. Choosing glnotes' names keeps the copy-over cheap; `schemaVersion` allows a later change.
- Harte symbols vary in spelling (`C:maj` vs `C`); the format stores them verbatim and leaves normalization to the `chordId` mapping.

## Plan review
Reviewer: codex (round 0)
- [blocker] `unittest discover -s benchmark/tests -t benchmark` needs `benchmark/tests/__init__.py` → changed: added the empty `__init__.py` to Approach, Tasks and Files.
- [major] Sorting by `(onset, midi, string)` raises TypeError when a `null` string ties a known one → changed: criterion 2 orders `null` before 0; Approach names the sort key; added `test_sort_ties_unknown_string_before_known`.
- [major] Note `offset` was not required to be finite → changed: criterion 3 requires finite, non-negative `onset` and `offset`; added `invalid/infinite_offset.json`.
- [major] Missing required fields and non-object items were not defined → changed: criterion 3 lists required and optional item keys and non-object items; Approach checks shape before field access; added `test_rejects_malformed_items_with_label_error` and two invalid fixtures.

## Open questions
