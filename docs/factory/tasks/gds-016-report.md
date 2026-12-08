# Q08, Q09: Detection benchmark and accuracy targets — factory report
Card: gds-016 · Branch: `factory/gds-016-q08-q09-detection-benchmark-and-accuracy` · Lane: full · Preview: not available

## What changed and why
Note, tuner and chord detection are now scored on labeled guitar audio against the seven Q09 targets. Before, quality was guessed. The data is GuitarSet (acoustic, 60 held-out clips), Guitar-TECHS (electric DI and mic'd amp) and your four lab takes. The first full baseline is saved: the fast lane passes none of the 7 targets yet, so Q10, Q11 and F09 can now show measured gains. A quick 21–34 s benchmark runs at the end of the committed local gate as a report that never fails the gate.

## What to check
- [ ] Read `benchmark/report.md`, the Targets table first: fast lane tuner median 3.3 ¢ (target 3), p95 33 ¢ (5), single-note 96.5% (98), chord time 35% (90), change latency 0.36 s (0.3), flicker 81/min (1), draft-tab F1 31% (85).
- [ ] Your machine-local `.fabrica.json` Test command overrides AGENTS.md, so it does **not** run the benchmark until you add `&& scripts/ci/benchmark.sh` to it.
- [ ] The fast-lane prototype crashes (NaN pitch) on GuitarSet clip 05_Rock1-90-C#_comp. The report lists it and leaves it out of the fast-lane scores, so the baseline has 59 fast-lane clips against 60 for glnotes.
- [ ] Skim the "Q08b guided recorder (design)" section in `benchmark/README.md`.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---|---|
| self-check | pass | 3 | full suite 1,278 s after rebase on main; per-test durations unavailable from the runner |
| review:craftsman | pass | 2 | 2 minor + 1 nit left as-is (see below) |
| review:product | pass | 2 | 1 minor left as-is (see below) |
| review:security | pass | 2 | |
| review:ops | pass | 2 | |
| review:crossmodel | pass | 2 | r1 major fixed; r2 major disproven |
| verify | pass | 0 | 14/14 criteria, each cited to a test (no UI) |
| evals | n/a | 0 | no affected cases |
| push | pass | 0 | prepared locally |

Blind tests: off
Break-it: off

## Fixed
- r1 f1 (crossmodel, major): detectors did not reject unsupported sample rates. Fastlane now accepts 44.1/48 kHz and glnotes its own host rates; anything else is reported "not available". Covered by `test_unsupported_sample_rate_is_reported_not_available`. All prepared data is 44.1/48 kHz, so the baselines are unaffected.
- Pre-merge r0-1 (codex, major): the saved full report said "No saved full baseline yet" because the report was rendered before the baseline was written. After saving, the report is now rendered again against the baseline it became, and both baselines and `benchmark/report.md` were regenerated. Covered by `test_saved_full_baseline_report_includes_the_baseline_comparison`.
- Found while building: `fastlane_reference` raised on one clip and aborted the whole run. A detector that raises on a clip is now a reported failed clip (`test_detector_that_raises_on_a_clip_becomes_a_failed_result`).

## Found, not fixed (with reasons)
- Left as-is (minor, craftsman): three tests run the real fast lane on 2–2.5 s synthetic tones. The whole benchmark unit suite takes about 1.5 s.
- Left as-is (minor, craftsman): `test_gate_calls_benchmark_script` only checks that `local.sh` mentions the script, once F03 adds it. F03 should tighten this.
- Left as-is (nit, craftsman): the unused `CHORDS` archive constant was copied with guitar_techs.py.
- Left as-is (minor, product): the fast lane has 59 GuitarSet clips in the baseline because of the NaN crash above. When the crash is fixed, guitarset/mic numbers will move slightly from the extra clip alone.
- r2 f1 (crossmodel, major) was disproven: `mir_eval.chord.majmin`/`sevenths` take two label lists, as called.

## Conflicts for you to decide
none

## Declined as out of scope
none

## Noticed, pre-existing
- `apps/ios/prototypes/fastlane_reference.py` `note_events`: `if fq:` lets a NaN YIN pitch through to `int(round(...))`, which raises (clip 05_Rock1-90-C#_comp). Not changed; prototypes are out of scope.

## Soft gates
preview: skipped (preview is off)

## Verification evidence

Trust: 90/100 (High) · gates 40/40 · criteria 30/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| review:craftsman | hard | pass | 2 |  |
| review:product | hard | pass | 2 |  |
| review:security | hard | pass | 2 |  |
| review:ops | hard | pass | 2 |  |
| review:crossmodel | hard | pass | 2 |  |
| verify | hard | pass | 0 | 14 criteria verified (0 in browser) criterion 1 → benchmark/tests/test_prepare.py > test_archive_with_wrong_md5_is_rejected criterion 1 → benchmark/tests/test_prepare.py > test_existing_glnotes_archive_is_used_without_download criterion 2 → benchmark/tests/test_prepare.py > test_guitarset_jams_becomes_v1_label_with_notes_and_performed_chords criterion 2 → benchmark/tests/test_prepare.py > test_guitar_techs_midi_becomes_v1_label_without_strings criterion 3 → benchmark/tests/test_lab.py > test_expectations_match_regression_cases criterion 3 → benchmark/tests/test_lab.py > test_missing_take_audio_is_skipped_not_failed criterion 3 → benchmark/tests/test_lab.py > test_octave_error_fails_lab_note_sequence criterion 4 → benchmark/tests/test_metrics.py > test_note_f1_uses_50ms_onset_and_exact_pitch criterion 4 → benchmark/tests/test_metrics.py > test_pitch_octave_accuracy_counts_missed_notes_as_wrong criterion 5 → benchmark/tests/test_metrics.py > test_tuner_cents_error_scores_only_sustained_single_note_frames criterion 6 → benchmark/tests/test_metrics.py > test_chord_time_accuracy_is_time_weighted_majmin criterion 6 → benchmark/tests/test_metrics.py > test_chord_change_latency_and_misses criterion 6 → benchmark/tests/test_metrics.py > test_short_wrong_chord_counts_as_flicker criterion 7 → benchmark/tests/test_metrics.py > test_note_results_split_by_pattern_group criterion 8 → benchmark/tests/test_detectors.py > test_fastlane_detector_returns_notes_chords_and_f0_on_synthetic_tone criterion 8 → benchmark/tests/test_detectors.py > test_missing_glnotes_is_reported_not_available criterion 9 → benchmark/tests/test_score.py > test_report_lists_every_target_with_pass_fail_or_na criterion 9 → benchmark/tests/test_score.py > test_run_without_prepared_data_scores_lab_and_names_missing_sources criterion 10 → benchmark/tests/test_score.py > test_quick_subset_is_fixed_and_at_most_180_seconds criterion 11 → benchmark/tests/test_score.py > test_committed_baselines_have_provenance_and_every_target criterion 11 → benchmark/tests/test_score.py > test_full_baseline_refuses_when_a_detector_is_not_available criterion 12 → scripts/tests/test_benchmark_ci.py > test_gate_calls_benchmark_script criterion 12 → scripts/tests/test_benchmark_ci.py > test_quick_score_failure_does_not_fail_benchmark_script criterion 13 → benchmark/tests/test_readme.py > test_readme_records_dataset_licences_and_q08b_design criterion 13 → benchmark/tests/test_readme.py > test_glnotes_copy_keeps_mit_notice_and_source_commit criterion 14 → scripts/tests/test_benchmark_ci.py > test_gitignore_keeps_benchmark_outputs_out_of_git |
| blind-tests (optional) | hard | pass | 3 |  |
| test-integrity (optional) | hard | pass | 3 |  |
| scope (optional) | soft | pass | 3 |  |
| references (optional) | hard | pass | 3 |  |
| dependencies (optional) | hard | pass | 3 |  |
| self-check | hard | pass | 3 | test-selection: requested=full effective=full changed=33 selected=unknown fallback=none head=e59f5bba523386f5b6f9c0b63c16d0620f311fe7 |
| push | hard | pass | 0 | 89331120ad8de43da44ff2a22a34a45ac1916703 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | `benchmark/prepare.py` prepares data in the cache folder (`$GUITAR_SPEECH_BENCH_CACHE`, default `~/.cache/guitar-speech-bench/`). It uses a… | pass | test: benchmark/tests/test_prepare.py > test_archive_with_wrong_md5_is_rejected |  |
| 2 | GuitarSet labels carry note events from the per-string `note_midi` annotations (with `string` 0–5) and chord segments from the performed `c… | pass | test: benchmark/tests/test_prepare.py > test_guitarset_jams_becomes_v1_label_with_notes_and_performed_chords |  |
| 3 | Lab takes: `benchmark/labels/lab/expectations.json` records, for each in-repo take used by `apps/ios/prototypes/regression.py` (`mary-melod… | pass | test: benchmark/tests/test_lab.py > test_expectations_match_regression_cases |  |
| 4 | Note metrics (`benchmark/metrics.py`): precision, recall and F1 with one-to-one `mir_eval.transcription.match_notes` matching, exact rounde… | pass | test: benchmark/tests/test_metrics.py > test_note_f1_uses_50ms_onset_and_exact_pitch |  |
| 5 | Tuner metrics: on GuitarSet, frames inside sustained single notes are scored: exactly one string sounding, note at least 0.30 s long, skipp… | pass | test: benchmark/tests/test_metrics.py > test_tuner_cents_error_scores_only_sustained_single_note_frames |  |
| 6 | Chord metrics, each in two vocabularies, `majmin` (`mir_eval.chord.majmin`; reference chords it cannot compare are excluded) and `full` (`m… | pass | test: benchmark/tests/test_metrics.py > test_chord_time_accuracy_is_time_weighted_majmin |  |
| 7 | Results are broken down per source (`guitarset/mic`, `guitar-techs/di`, `guitar-techs/micamp`, lab) and per subset. Note subsets use guitar… | pass | test: benchmark/tests/test_metrics.py > test_note_results_split_by_pattern_group |  |
| 8 | Detectors (`benchmark/detectors.py`) produce one common output: note events (onset s, MIDI), a shown-chord stream (time s, label or none), … | pass | test: benchmark/tests/test_detectors.py > test_fastlane_detector_returns_notes_chords_and_f0_on_synthetic_tone |  |
| 9 | `benchmark/score.py [--detector fastlane\|glnotes\|all] [--quick] [--out DIR]` scores the prepared data and writes `report.md` and `scores.js… | pass | test: benchmark/tests/test_score.py > test_report_lists_every_target_with_pass_fail_or_na |  |
| 10 | `--quick` scores a fixed subset listed in `benchmark/quick_subset.json` (a few GuitarSet test clips, both comp and solo, two Guitar-TECHS P… | pass | test: benchmark/tests/test_score.py > test_quick_subset_is_fixed_and_at_most_180_seconds |  |
| 11 | Baseline: the first full `fastlane` + `glnotes` run is committed as `benchmark/baselines/full.json`, the first quick run as `benchmark/base… | pass | test: benchmark/tests/test_score.py > test_committed_baselines_have_provenance_and_every_target |  |
| 12 | `scripts/ci/benchmark.sh` runs the benchmark unit tests (`uv run --project benchmark python -m unittest discover -s benchmark/tests -t benc… | pass | test: scripts/tests/test_benchmark_ci.py > test_gate_calls_benchmark_script |  |
| 13 | Copied guitar-live-notes code lives in `benchmark/glnotes_copy/` with its MIT `LICENSE` and a `SOURCE.md` naming commit `315df73111cbca118c… | pass | test: benchmark/tests/test_readme.py > test_readme_records_dataset_licences_and_q08b_design |  |
| 14 | `.gitignore` ignores `benchmark/out/` and `benchmark/.venv/`. No dataset audio or prepared labels are committed. `docs/plans/README.md` mar… | pass | test: scripts/tests/test_benchmark_ci.py > test_gitignore_keeps_benchmark_outputs_out_of_git |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 1, minor 0, nit 0

## How to try it
```sh
git checkout factory/gds-016-q08-q09-detection-benchmark-and-accuracy
uv run --project benchmark python benchmark/prepare.py      # reuses ~/GIT/guitar-live-notes/data archives (~11 s)
uv run --project benchmark python benchmark/score.py --quick
uv run --project benchmark python benchmark/score.py        # full run, both detectors (~8 min with 4 jobs)
```
Dev command: `true` (no app to open). Criteria 9–11 are visible in `benchmark/out/report.md` and `benchmark/report.md`.
