# Q08a + Q09: Detection benchmark harness, scoring, baseline and targets report
Card: gds-016 · Project: guitar-dsp · Lane: full (touches more than 3 files (34), adds Python dependencies, changes the local gate) · Type: feature

## Intent

Build the scoring half of the detection benchmark. It prepares GuitarSet and Guitar-TECHS from cached archives and adds the lab phone takes. It runs the Python fast-lane reference, plus guitar-live-notes as a reference row, and scores notes, tuner pitch and chords against the Q09 targets in `benchmark/targets.json`. It saves the first full baseline and wires a non-blocking `--quick` run into the local gate. So every later change to detection (Q10, Q11, F09) is measured, not guessed (D36, D49, D51).

Source plan: `docs/plans/Q08-Q09-detection-benchmark.md`. Card gui-001 already landed the foundation on local `main` (delivered by `46f92e0`; it is not on the `F02-plans` docs branch, and the build branches from local `main`): `benchmark/labels/FORMAT.md` (label schema v1), `benchmark/label_format.py` (stdlib loader/validator/writer), `benchmark/targets.json` (the 7 Q09 targets), fixtures and 13 stdlib tests in `benchmark/tests/`. This card builds on those files and does not change the label schema or the target numbers.

## Intake notes
- Card type: feature
- Assumed (non-interactive): which data the baseline scores → the GuitarSet held-out test split (player 05, mono mic, 60 tracks), Guitar-TECHS P3 music (direct input and mic'd amp, 12 takes each), Guitar-TECHS P1 isolated single notes, and the in-repo lab takes. Same split for every detector, so the guitar-live-notes row is not scored on its own training data.
- Assumed (non-interactive): guitar-live-notes threshold → 0.82, its max-validation-F1 operating point (`~/GIT/guitar-live-notes/reports/RESULTS.md`), passed as `--threshold 0.82`. The packaged 0.98 is precision-first and scores ~3% F1, which makes it a useless reference row.
- Assumed (non-interactive): GuitarSet hex pickup source → out of scope here. Only `audio_mono-mic.zip` is cached locally. The hex archives are several GB more. The report lists hex as "not prepared".
- Assumed (non-interactive): lab takes have no timed labels → score them with sequence checks only (the expectations in `apps/ios/prototypes/regression.py`). Timed lab labels come with Q08b.
- Assumed (not asked): music-theory-core chord ids → `chordId` stays `null`. music-theory-core is not a submodule yet (T01b, gds-015, not built), and the label format already allows `null`.
- Assumed (not asked): Python environment → `benchmark/pyproject.toml` + `benchmark/uv.lock`, run with `uv run --project benchmark`, because the system `python3` is PyPy 3.10 without numpy/scipy and the existing stdlib lint must keep working without them.

## Acceptance criteria
1. `benchmark/prepare.py` prepares data in the cache folder (`$GUITAR_SPEECH_BENCH_CACHE`, default `~/.cache/guitar-speech-bench/`). It uses archives found in `--glnotes-data <dir>` (default `~/GIT/guitar-live-notes/data` when it exists) or downloads them from Zenodo. Every archive's MD5 is checked before use, and a mismatch stops with an error naming the archive. Output: one schema-v1 label file per clip under `<cache>/labels/<source>/`, the clip WAV under `<cache>/audio/<source>/`, and for GuitarSet a pitch-contour sidecar `<clip>.contour.json`. Sources: `guitarset/mic`, `guitar-techs/di`, `guitar-techs/micamp`, `guitar-techs/singlenotes-di`, `guitar-techs/singlenotes-micamp`.
2. GuitarSet labels carry note events from the per-string `note_midi` annotations (with `string` 0–5) and chord segments from the performed `chord` annotation (the one whose `data_source` is "Semi-automatic chord transcription with manual verification"), stored verbatim as Harte symbols with `chordId: null`. Guitar-TECHS labels carry MIDI-derived notes with `string: null`, shifted by guitar-live-notes' `alignment_seconds`.
3. Lab takes: `benchmark/labels/lab/expectations.json` records, for each in-repo take used by `apps/ios/prototypes/regression.py` (`mary-melody`, `slow-strum`, `fast-strum`, `strum-and-sing`), the audio path under `apps/ios/test-results/Recordings/` and the expected note sequence (scientific pitch, e.g. `G#4`), expected chord subsequence and stray-note limit copied from that file. The note sequence is compared with octaves, so an octave error fails it. Takes whose audio is missing are reported as skipped, not failed.
4. Note metrics (`benchmark/metrics.py`): precision, recall and F1 with one-to-one `mir_eval.transcription.match_notes` matching, exact rounded MIDI, 50 ms onset tolerance, no offset criterion, duplicate (onset, pitch) references across strings counted once. This is the guitar-live-notes rule. `draft_tab.note_onset_50ms_accuracy` is this F1. `single_note.pitch_octave_accuracy` = correct-pitch references / all references, where each reference is matched by onset alone (`mir_eval.transcription.match_note_onsets`, 50 ms) and a missed note counts as wrong. Pitch-class-only accuracy and octave-error rate are reported alongside.
5. Tuner metrics: on GuitarSet, frames inside sustained single notes are scored: exactly one string sounding, note at least 0.30 s long, skipping the first 0.10 s and last 0.05 s. Each frame's detector f0 is compared with the GuitarSet pitch contour interpolated at the frame time. `tuner.cents_error_median` and `tuner.cents_error_p95` are the median and 95th percentile of absolute cents error. Coverage (frames with a detector pitch / scored frames) and the gross-error rate (> 50 cents) are reported alongside.
6. Chord metrics, each in two vocabularies, `majmin` (`mir_eval.chord.majmin`; reference chords it cannot compare are excluded) and `full` (`mir_eval.chord.sevenths`). Detector labels like `Bm` are converted to Harte `B:min` first. `chord.time_accuracy` is the time-weighted share of comparable reference time where the shown chord matches. `chord.change_latency_s` is the median, over reference changes between two different comparable chords, of the time from the reference boundary until the detector first shows the new chord inside that segment. Changes never shown count toward a reported miss rate, not the median. `chord.flicker_per_minute` counts shown-chord segments shorter than 0.50 s whose label is wrong at their midpoint, per minute of comparable reference time. Targets are judged on `majmin`.
7. Results are broken down per source (`guitarset/mic`, `guitar-techs/di`, `guitar-techs/micamp`, lab) and per subset. Note subsets use guitar-live-notes' pattern groups: `single` (single notes), `strum` (strummed), `let_ring` (picked chords), `fast` (fast runs). GuitarSet also splits into `comp` and `solo` tracks.
8. Detectors (`benchmark/detectors.py`) produce one common output: note events (onset s, MIDI), a shown-chord stream (time s, label or none), and an f0 track (time s, Hz or none); a detector may leave any of these empty. `fastlane` imports `apps/ios/prototypes/fastlane_reference.py` in place (no copy). It uses `note_events` for notes, `chord_stream` for chords, and `yin` on the newest 4096 samples every 2048-sample hop for f0. `glnotes` runs `<root>/.venv/bin/glnotes detect <wav> --model-dir <root>/exports --threshold 0.82`, with `<root>` from `$GLNOTES_ROOT` (default `~/GIT/guitar-live-notes`), and gives notes only. If that executable is missing, its row is marked "not available" and the run continues.
9. `benchmark/score.py [--detector fastlane|glnotes|all] [--quick] [--out DIR]` scores the prepared data and writes `report.md` and `scores.json` to `--out` (default `benchmark/out/`, git-ignored). The report has one table per detector with every metric from criteria 4–7, a target table showing each of the 7 `targets.json` targets as pass, fail or n/a with the measured value, the lab sequence checks, the comparison with the matching saved baseline, the elapsed time, and the dataset credits. A run with no prepared data still scores the lab takes and says which sources were missing.
10. `--quick` scores a fixed subset listed in `benchmark/quick_subset.json` (a few GuitarSet test clips, both comp and solo, two Guitar-TECHS P3 takes, all lab takes) with the `fastlane` detector, totalling no more than 180 s of audio. It finishes in under 2 minutes on Todd's Mac (the elapsed time is in its report). It compares against `targets.json` and `benchmark/baselines/quick.json`.
11. Baseline: the first full `fastlane` + `glnotes` run is committed as `benchmark/baselines/full.json`, the first quick run as `benchmark/baselines/quick.json` (each records git commit, date, detector, threshold and archive MD5s), and the full report as `benchmark/report.md`. Its target table states which Q09 targets pass today. `--save-baseline` on a full run refuses (non-zero exit, no file written) unless both `fastlane` and `glnotes` produced results on every prepared source; the quick baseline is `fastlane` only.
12. `scripts/ci/benchmark.sh` runs the benchmark unit tests (`uv run --project benchmark python -m unittest discover -s benchmark/tests -t benchmark`; a failure fails the script) and then `score.py --quick`, whose result never fails the script (non-blocking report). If `uv` is missing it prints a skip line and exits 0. It is called from the committed local gate: from `scripts/ci/local.sh` if that file exists when this card is built (F03, gds-004), otherwise appended to the AGENTS.md Commands `Test` row as `&& scripts/ci/benchmark.sh`.
13. Copied guitar-live-notes code lives in `benchmark/glnotes_copy/` with its MIT `LICENSE` and a `SOURCE.md` naming commit `315df73111cbca118c61b8682bef7b557f4e5965` and each copied file. `benchmark/README.md` records the licence and required credit for GuitarSet 1.1.0 and Guitar-TECHS (CC BY 4.0, credits as in guitar-live-notes `DATA_LICENCES.md`), and the lab takes (Todd's own recordings). It also documents how to prepare, score and read the report, the metric definitions from criteria 4–6, and a "Q08b guided recorder (design)" section.
14. `.gitignore` ignores `benchmark/out/` and `benchmark/.venv/`. No dataset audio or prepared labels are committed. `docs/plans/README.md` marks the Q08/Q09 row's Q08a part done, with Q08b still to come.

## Criteria tests
| # | Test |
|---|---|
| 1 | benchmark/tests/test_prepare.py > test_archive_with_wrong_md5_is_rejected |
| 1 | benchmark/tests/test_prepare.py > test_existing_glnotes_archive_is_used_without_download |
| 2 | benchmark/tests/test_prepare.py > test_guitarset_jams_becomes_v1_label_with_notes_and_performed_chords |
| 2 | benchmark/tests/test_prepare.py > test_guitar_techs_midi_becomes_v1_label_without_strings |
| 3 | benchmark/tests/test_lab.py > test_expectations_match_regression_cases |
| 3 | benchmark/tests/test_lab.py > test_missing_take_audio_is_skipped_not_failed |
| 3 | benchmark/tests/test_lab.py > test_octave_error_fails_lab_note_sequence |
| 4 | benchmark/tests/test_metrics.py > test_note_f1_uses_50ms_onset_and_exact_pitch |
| 4 | benchmark/tests/test_metrics.py > test_pitch_octave_accuracy_counts_missed_notes_as_wrong |
| 5 | benchmark/tests/test_metrics.py > test_tuner_cents_error_scores_only_sustained_single_note_frames |
| 6 | benchmark/tests/test_metrics.py > test_chord_time_accuracy_is_time_weighted_majmin |
| 6 | benchmark/tests/test_metrics.py > test_chord_change_latency_and_misses |
| 6 | benchmark/tests/test_metrics.py > test_short_wrong_chord_counts_as_flicker |
| 7 | benchmark/tests/test_metrics.py > test_note_results_split_by_pattern_group |
| 8 | benchmark/tests/test_detectors.py > test_fastlane_detector_returns_notes_chords_and_f0_on_synthetic_tone |
| 8 | benchmark/tests/test_detectors.py > test_missing_glnotes_is_reported_not_available |
| 9 | benchmark/tests/test_score.py > test_report_lists_every_target_with_pass_fail_or_na |
| 9 | benchmark/tests/test_score.py > test_run_without_prepared_data_scores_lab_and_names_missing_sources |
| 10 | benchmark/tests/test_score.py > test_quick_subset_is_fixed_and_at_most_180_seconds |
| 11 | benchmark/tests/test_score.py > test_committed_baselines_have_provenance_and_every_target |
| 11 | benchmark/tests/test_score.py > test_full_baseline_refuses_when_a_detector_is_not_available |
| 12 | scripts/tests/test_benchmark_ci.py > test_gate_calls_benchmark_script |
| 12 | scripts/tests/test_benchmark_ci.py > test_quick_score_failure_does_not_fail_benchmark_script |
| 13 | benchmark/tests/test_readme.py > test_readme_records_dataset_licences_and_q08b_design |
| 13 | benchmark/tests/test_readme.py > test_glnotes_copy_keeps_mit_notice_and_source_commit |
| 14 | scripts/tests/test_benchmark_ci.py > test_gitignore_keeps_benchmark_outputs_out_of_git |

## Approach

1. **Environment.** Add `benchmark/pyproject.toml` (Python ≥3.11, not installable as a package; dependencies below) and commit `benchmark/uv.lock`. All benchmark commands run as `uv run --project benchmark python benchmark/<script>.py`. The existing gui-001 tests stay stdlib-only and keep passing under both plain `python3` and uv.
2. **Copy guitar-live-notes code (D51).** From `~/GIT/guitar-live-notes` at `315df73`, copy into `benchmark/glnotes_copy/` only what scoring and preparation need, cut down so it does not need torch: from `guitarset.py`: `Archive`, `zenodo_archive`, `checksum`, `fetch_archive`, `index_members`, `parse_notes`, the archive names and MD5s. From `guitar_techs.py`: `midi_notes`, `alignment_seconds`, the archive constants. From `evaluate.py`: `reference_notes`, `reference_groups` and the `match_notes` call pattern. Add `LICENSE` (MIT notice) and `SOURCE.md` (commit, files, what was removed). Note the copy in `benchmark/README.md`.
3. **`benchmark/prepare.py`.** Resolve the cache from `os.environ["GUITAR_SPEECH_BENCH_CACHE"]` (default `~/.cache/guitar-speech-bench`). For each archive, look in `--glnotes-data` first, then the cache, then download with `fetch_archive`. Always verify MD5. GuitarSet: pair `annotation.zip` JAMS with `audio_mono-mic.zip` WAVs. Write notes, performed chords and per-string `pitch_contour` (times, Hz, string) to labels and a contour sidecar. Keep the player id (from the track id prefix `00`–`05`) so `score.py` can pick split `test` = player 05. Guitar-TECHS: P3 music (`directinput`, `micamp`) and P1 single notes, extracting WAVs and applying `alignment_seconds`. Write labels with `label_format.dump_clip`. Prepared output is idempotent: an existing valid label is left as is.
4. **`benchmark/labels/lab/expectations.json`.** Hand-copy the four in-repo regression cases (file name, description, `MARY_VERSE` with octaves from `fastlane_reference.py`'s docstring, chord subsequences, stray-note limits). Lab scoring: note sequence accuracy = longest-common-subsequence length / expected length on full scientific pitch names with octave (detector MIDI converted to e.g. `G#4`), so an octave error counts as a miss; chord check = expected subsequence found in the committed chord list (using regression.py's 0.25 s commit hold); stray notes vs limit. Do not modify `regression.py`.
5. **`benchmark/metrics.py`.** Pure functions with the exact definitions in criteria 4–7, on numpy arrays, using `mir_eval.transcription` and `mir_eval.chord`. Tests use tiny synthetic events and segments (no audio) with hand-computed expected values.
6. **`benchmark/detectors.py`.** One `DetectorOutput` dataclass. `fastlane`: load audio as float64 mono (−1..1), import the reference with `importlib` from `apps/ios/prototypes/fastlane_reference.py`, call `chord_stream(x, sr)`, `note_events(x, sr)`, and `yin(seg[-4096:], sr)` per 2048 hop (time = window end, the same convention `chord_stream` uses). `glnotes`: subprocess with a timeout, parse its `time,midi` CSV. Unsupported sample rates or a missing executable become an "not available: <reason>" result.
7. **`benchmark/score.py`.** Load the prepared labels (split `test` by default; `--split all` allowed) and `benchmark/labels/lab/expectations.json`. Run each detector per clip, aggregate pooled metrics per source and subset, judge targets from `benchmark/targets.json` (no target value is hard-coded), and compare with `benchmark/baselines/{full,quick}.json`. Write `scores.json` and `report.md`. `--save-baseline` writes the baseline JSON with provenance (`git rev-parse HEAD`, ISO date, detectors, glnotes threshold, archive MD5s) and, for a full run, copies the report to `benchmark/report.md`. Exit code is 0 unless arguments or the labels are invalid; failing targets never change the exit code.
8. **`benchmark/quick_subset.json`.** Pick clips from the test split so the total stays ≤ 180 s and covers comp + solo, DI + micamp. Measure the quick run and record its elapsed time. If it is over 2 minutes, shrink the subset.
9. **Baseline.** Run `prepare.py`, then the full `score.py --detector all --save-baseline` and `score.py --quick --save-baseline`. Commit `benchmark/baselines/*.json` and `benchmark/report.md`.
10. **Local gate.** Add `scripts/ci/benchmark.sh` (bash, `set -u`; unit tests must pass; quick score runs with its exit status ignored and its summary printed). If `scripts/ci/local.sh` exists on `main` when building, add one step calling it there. Otherwise append `&& scripts/ci/benchmark.sh` to the end of the AGENTS.md Commands `Test` command. Keep `&&` only and add no `|`; `scripts/tests/test_agents_commands.py` must still pass. **This changes the committed local CI gate.** The untracked machine-local `.fabrica.json` overrides that row and is not edited. The report must tell Todd its Test command does not run the benchmark until he updates it. No GitHub workflow is added or changed.
11. **Docs.** Update `benchmark/README.md` (replace "Coming with gds-016" with the real contents, licences and credits, metric definitions, run commands, and the Q08b design: a small Mac tool or GS Lab screen that prompts "play open G, strum 4 times", records each prompt from the phone mic or Scarlett DI, and writes v1 labels from the prompt content, in ~10-minute sessions). Update `benchmark/tests/test_readme.py` for the new sections. Update the `docs/plans/README.md` Q08/Q09 row status. Tick the source plan's task boxes for tasks 1–6.

No change to `src/`, CMake, the audio thread, authentication, authorization or migrations.

## Files likely touched
- `benchmark/pyproject.toml`, `benchmark/uv.lock`
- `benchmark/glnotes_copy/__init__.py`, `benchmark/glnotes_copy/guitarset.py`, `benchmark/glnotes_copy/guitar_techs.py`, `benchmark/glnotes_copy/evaluate.py`, `benchmark/glnotes_copy/LICENSE`, `benchmark/glnotes_copy/SOURCE.md`
- `benchmark/prepare.py`, `benchmark/metrics.py`, `benchmark/detectors.py`, `benchmark/score.py`, `benchmark/lab.py`
- `benchmark/labels/lab/expectations.json`, `benchmark/quick_subset.json`
- `benchmark/baselines/full.json`, `benchmark/baselines/quick.json`, `benchmark/report.md`
- `benchmark/README.md`
- `benchmark/tests/test_prepare.py`, `benchmark/tests/test_lab.py`, `benchmark/tests/test_metrics.py`, `benchmark/tests/test_detectors.py`, `benchmark/tests/test_score.py`, `benchmark/tests/test_readme.py`, small synthetic fixtures under `benchmark/tests/fixtures/` (a tiny JAMS file, a tiny MIDI file)
- `scripts/ci/benchmark.sh`, `scripts/tests/test_benchmark_ci.py`
- `scripts/ci/local.sh` (only if F03 has landed) or `AGENTS.md` (Commands `Test` row only)
- `.gitignore`
- `docs/plans/README.md`, `docs/plans/Q08-Q09-detection-benchmark.md` (task ticks only)

## Test strategy
- 1: test-after — prevents: a corrupted or wrong-version archive silently producing labels, or a needless ~700 MB re-download when guitar-live-notes already has the data.
- 2: strict — prevents: wrong reference labels (lost strings, the instructed instead of performed chord track, unshifted Guitar-TECHS onsets), which would make every score wrong. This is a parser.
- 3: test-after — prevents: lab expectations drifting from the regression cases they come from, or a fresh checkout failing because a take is missing.
- 4: strict — prevents: note scores that are not comparable with guitar-live-notes' published numbers, or a single-note accuracy that hides missed notes.
- 5: strict — prevents: tuner error measured on attacks, chords or silence, which would make the ±3/±5 cents target meaningless.
- 6: strict — prevents: chord accuracy, latency or flicker computed wrongly, which would misjudge Q11's gains.
- 7: test-after — prevents: subsets mixing pattern groups, so a regression on strums or fast runs hides in the pooled number.
- 8: test-after — prevents: the fast-lane adapter breaking when `fastlane_reference.py` changes, or a machine without guitar-live-notes failing the whole run.
- 9: test-after — prevents: a report that omits a target or crashes when no datasets are prepared (a fresh checkout).
- 10: test-after — prevents: the quick subset growing until the local gate slows down.
- 11: test-after — prevents: a baseline with no provenance, which nobody can reproduce or compare against.
- 12: test-after — prevents: the benchmark blocking delivery because of a score, or its unit tests silently not running in the gate.
- 13: test-after — prevents: shipping copied MIT code or CC BY data without the required notice and credits.
- 14: test-after — prevents: dataset audio, prepared labels or run output being committed by accident.

## Test changes
- `benchmark/tests/test_readme.py`: `test_readme_points_to_format_targets_and_test_command` asserts `"gds-016"` and the stdlib command `python3 -m unittest discover -s benchmark/tests -t benchmark` are in the README → criterion 13 replaces the "Coming with gds-016" section with the real contents, and criterion 12 makes the documented command the uv form (`uv run --project benchmark python -m unittest discover -s benchmark/tests -t benchmark`). The `gds-016` assertion is dropped and the command assertion is changed to the uv form; the format/targets/score/report/CLI/Dataset assertions stay.

## Dependencies
Python packages for the benchmark's own uv environment (`benchmark/pyproject.toml`), not npm and not the app:
- numpy: arrays for audio, events and metrics; `fastlane_reference.py` already needs it.
- scipy: `fastlane_reference.py` and `regression.py` read WAVs with `scipy.io.wavfile`.
- mir_eval: the guitar-live-notes note matching (D51) and the standard chord comparisons; rewriting them would break comparability.
- soundfile: reading the Guitar-TECHS and GuitarSet WAVs from the archives, as the copied guitar-live-notes code does.
- mido: parsing Guitar-TECHS MIDI labels, as the copied `midi_notes` does.

## Reference exceptions
- `scripts/ci/local.sh`: created by F03 (gds-004), which is in progress. This card uses it only if it exists at build time, else the AGENTS.md Test row.
- `~/GIT/guitar-live-notes`, `~/GIT/guitar-live-notes/data`, `~/GIT/guitar-live-notes/.venv/bin/glnotes`, `~/GIT/guitar-live-notes/exports`, `~/GIT/guitar-live-notes/reports/RESULTS.md`, `~/GIT/guitar-live-notes/DATA_LICENCES.md`: Todd's separate local repository, outside this repo.
- `~/.cache/guitar-speech-bench/`: the local dataset cache, created by `prepare.py` at run time.
- `benchmark/out/`: run output folder, git-ignored, created at run time.
- `.fabrica.json`: untracked machine-local command override, intentionally not edited.

## Out of scope
- GuitarSet hex pickup audio: not cached locally, and it is several GB more to download. Follow-up card: add the `guitarset/hex` source to `prepare.py` and the report.
- Scoring the C++ `core/listen` detector: it does not exist until F09 (gds-017). F09 or Q10 adds a `cpp` detector to `benchmark/detectors.py`.
- Mapping chord symbols to music-theory-core `chordId`s: needs T01b (gds-015). Follow-up once the submodule lands. `chordId` stays `null`.
- Timed labels for lab takes and the guided recorder build (Q08b, branch `Q08b-guided-recorder`): designed in the README only, built when Todd wants to record.
- Improving any detector (Q10, Q11), polyphonic note detection (Q12), and changes to `apps/ios/prototypes/*.py`.
- Updating the untracked `.fabrica.json` Test command: Todd's machine-local file.
- The lab takes `fast-riff`, `riff-take` and `low-riff` from `regression.py`: their audio is not in the repo.

## Environment and setup
- `uv` on PATH (`/opt/homebrew/bin/uv`). The first `uv run --project benchmark` resolves and caches the packages (network once).
- Dataset archives: `~/GIT/guitar-live-notes/data/guitarset/{annotation.zip,audio_mono-mic.zip}` and `~/GIT/guitar-live-notes/data/guitar-techs/{P1_singlenotes.zip,P3_music.zip}` already exist on Todd's Mac. Pass `--glnotes-data ~/GIT/guitar-live-notes/data` (the default when that folder exists) to avoid the download.
- guitar-live-notes reference row: `~/GIT/guitar-live-notes/.venv/bin/glnotes` and `~/GIT/guitar-live-notes/exports/` (override the root with `GLNOTES_ROOT`).
- Optional env: `GUITAR_SPEECH_BENCH_CACHE` (default `~/.cache/guitar-speech-bench`).
- Lab audio is committed under `apps/ios/test-results/Recordings/`.
- Expect the full baseline run to take 15–40 minutes (pure-Python YIN). Budget for it in the build.

## Risks
- The fast-lane YIN is slow pure Python. The full run may take tens of minutes, and the quick subset may need trimming to stay under 2 minutes.
- First-run `uv` resolution needs the network. Offline it fails the unit-test step of the gate. `benchmark.sh` prints a clear message in that case.
- guitar-live-notes at a newer commit could change `glnotes detect` output. The adapter parses only the `time,midi` CSV header it documents and marks the row "not available" on anything else.
- GuitarSet is studio acoustic. Phone and electric results will differ (why Q08b exists). The report says so.
- Chord vocabulary: GuitarSet has 7ths and other qualities the fast lane does not know. Both `majmin` and `full` are reported so Q11's gain shows.
- Editing the AGENTS.md Test row affects every card's gate. The appended step must keep `test_agents_commands.py` green.

## Plan review
Reviewer: codex (round 0)
- [blocker] gui-001 foundation (`benchmark/label_format.py`, `targets.json`, …) is absent from the repo → rejected: it is on local `main` (`git ls-tree main benchmark` lists all 26 files, delivered at `46f92e0`); the reviewer read the `F02-plans` docs checkout. Intent now names the commit and that the build branches from local `main`.
- [major] lab note sequences compared as pitch classes, contradicting the scientific-pitch criterion → changed: criterion 3 and Approach step 4 compare full names with octave; added `test_octave_error_fails_lab_note_sequence`.
- [major] no policy for a full baseline when glnotes is unavailable → changed: criterion 11 makes a full `--save-baseline` refuse unless both detectors produced results; quick baseline is fastlane-only; added `test_full_baseline_refuses_when_a_detector_is_not_available`.

## Open questions
