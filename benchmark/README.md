# Detection quality benchmark

This folder scores note, tuner and chord detection on labeled guitar audio against agreed targets, so detection
quality is measured, not guessed (D36, D49, D51). It is the Q08 benchmark and the Q09 targets from
[`docs/plans/Q08-Q09-detection-benchmark.md`](../docs/plans/Q08-Q09-detection-benchmark.md).

The latest full results are in [`report.md`](report.md). Read its **Targets (Q09)** table first: it says which
targets pass today.

## What is here

| Path | What it is |
|---|---|
| [`labels/FORMAT.md`](labels/FORMAT.md) | The common per-clip label format (note events and chord segments), schema v1. |
| `label_format.py` | Standard-library loader, validator and writer for that format. |
| [`targets.json`](targets.json) | The seven Q09 accuracy targets (Todd, 2026-12-06). The scorer reads every target value from here. |
| `prepare.py` | Dataset preparation: GuitarSet and Guitar-TECHS archives → labels + audio in the cache folder. |
| `detectors.py` | Detectors under test (`fastlane`, `glnotes`), one common output. |
| `metrics.py` | Metric definitions (below). |
| `lab.py`, [`labels/lab/expectations.json`](labels/lab/expectations.json) | Lab takes and their sequence checks. |
| `score.py` | The scoring CLI: writes `report.md` and `scores.json`. |
| [`quick_subset.json`](quick_subset.json) | The fixed `--quick` subset (≤ 180 s of audio with the lab takes). |
| `baselines/full.json`, `baselines/quick.json` | Saved baselines the report compares against. |
| [`glnotes_copy/`](glnotes_copy/SOURCE.md) | Code copied from guitar-live-notes, with its MIT licence. |
| `pyproject.toml`, `uv.lock` | The benchmark's own Python environment (numpy, scipy, mir_eval, soundfile, mido). |
| `tests/` | Unit tests on tiny synthetic cases (no dataset needed). |

## Running it

Everything runs from the repo root through [uv](https://docs.astral.sh/uv/) (`brew install uv`). The first run
fetches the packages once.

```sh
# Unit tests (the local gate runs these through scripts/ci/benchmark.sh)
uv run --project benchmark python -m unittest discover -s benchmark/tests -t benchmark

# 1. Prepare the datasets (seconds when the archives are already on disk, else a ~700 MB Zenodo download)
uv run --project benchmark python benchmark/prepare.py               # GuitarSet test split (player 05) + Guitar-TECHS
uv run --project benchmark python benchmark/prepare.py --split all   # every GuitarSet player

# 2. Score
uv run --project benchmark python benchmark/score.py --quick         # fixed subset, fastlane, well under 2 minutes
uv run --project benchmark python benchmark/score.py                 # full run, both detectors
uv run --project benchmark python benchmark/score.py --detector fastlane --out /tmp/bench
```

The label-format tests (`test_label_format.py`, `test_targets.py`) still need only the standard library: from inside
`benchmark/`, `python3 -m unittest tests.test_label_format tests.test_targets`.

The `score.py` CLI:

| Option | Meaning |
|---|---|
| `--detector fastlane\|glnotes\|all` | Detectors to score. Default `all` for a full run, `fastlane` for `--quick`. |
| `--quick` | Score only `quick_subset.json` and the lab takes, with `fastlane`. |
| `--split test\|all` | GuitarSet players to score in a full run (default `test` = player 05). |
| `--out DIR` | Where `report.md` and `scores.json` go (default `benchmark/out/`, git-ignored). |
| `--save-baseline` | Save this run as `baselines/full.json` (and copy the report to `benchmark/report.md`) or `baselines/quick.json`. A full baseline is refused (exit 3, nothing saved) unless both `fastlane` and `glnotes` produced results on every prepared source. |
| `--jobs N` | Clips scored in parallel (default 4). |

Exit code: 0 whatever the scores (failing targets never fail the run), 2 for an invalid label, 3 when
`--save-baseline` refuses. A detector that crashes on a clip does not stop the run: the report lists that clip under
"Clips without results" and leaves it out of the scores.

The local gate runs `scripts/ci/benchmark.sh` as the last step of the AGENTS.md Test command: the unit tests, which
must pass, then `score.py --quick` as a non-blocking report.

### Environment

| Variable | Default | Meaning |
|---|---|---|
| `GUITAR_SPEECH_BENCH_CACHE` | `~/.cache/guitar-speech-bench` | Prepared audio, labels and downloaded archives. Never committed. |
| `GLNOTES_ROOT` | `~/GIT/guitar-live-notes` | guitar-live-notes checkout for the `glnotes` reference row (`~/GIT/guitar-live-notes/.venv/bin/glnotes` and `~/GIT/guitar-live-notes/exports/` by default). Missing → the row says "not available" and the run continues. |

`prepare.py --glnotes-data DIR` (default `~/GIT/guitar-live-notes/data` when it exists) reuses archives that
guitar-live-notes already downloaded. Every archive's MD5 is checked before use; a mismatch stops with an error
naming the archive.

## Dataset

| Source | Clips | What is labeled |
|---|---|---|
| guitarset/mic | GuitarSet mono mic, test split = player 05 (60 clips, 30 min) | Notes per string from `note_midi`; chords from the **performed** chord annotation (Harte symbols verbatim, `chordId: null`); per-string pitch contours in `<clip>.contour.json`. Split into `comp` and `solo`. |
| guitar-techs/di, guitar-techs/micamp | Guitar-TECHS P3 music, 12 takes each | Notes from MIDI (`string: null`), shifted by guitar-live-notes' `alignment_seconds` estimate. |
| guitar-techs/singlenotes-di, guitar-techs/singlenotes-micamp | Guitar-TECHS P1 isolated single notes, one long take each | Notes from MIDI, aligned the same way. |
| lab | The four in-repo takes from `apps/ios/prototypes/regression.py` | No timed labels yet: expected note sequence (with octaves), expected chord subsequence, stray-note limit. |

GuitarSet hex pickup audio is not prepared (several GB more; a follow-up). music-theory-core chord ids
(`chordId`) stay `null` until music-theory-core is a submodule (T01b).

### Licences and credits

- **GuitarSet 1.1.0** by Qingyang Xi, Rachel M. Bittner, Johan Pauwels, Xuzhou Ye, and Juan P. Bello.
  [Dataset and citation](https://doi.org/10.5281/zenodo.3371780) · [Project](https://guitarset.weebly.com/).
  Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), which requires credit, a licence link and an
  indication of changes when sharing. Changes: annotations converted to the label format above.
- **Guitar-TECHS** by Hegel Pedroza, Wallace Abreu, Ryan M. Corey, and Iran R. Roman.
  [Dataset and full credits](https://zenodo.org/records/14963133) ·
  [Project and citation](https://guitar-techs.github.io/). Licence:
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changes: MIDI converted to note labels and shifted by an
  estimated constant alignment offset.
- **Lab takes**: Todd's own recordings in `apps/ios/test-results/Recordings/`.
- **guitar-live-notes code** in `glnotes_copy/`: MIT licence ([`glnotes_copy/LICENSE`](glnotes_copy/LICENSE)), copied
  at commit `315df73` ([`glnotes_copy/SOURCE.md`](glnotes_copy/SOURCE.md) lists each file and what was removed).
  The dataset credits above follow guitar-live-notes' `DATA_LICENCES.md`.

No dataset audio or prepared labels are committed; they stay in the cache folder.

## Detectors

| Name | What | Produces |
|---|---|---|
| `fastlane` | The Python fast-lane reference, `apps/ios/prototypes/fastlane_reference.py`, imported in place. | Notes (`note_events`), shown chords (`chord_stream`), f0 (`yin` on the newest 4096 samples every 2048-sample hop; time = window end). |
| `glnotes` | guitar-live-notes' packaged model: `glnotes detect <wav> --model-dir <root>/exports --threshold 0.82`. 0.82 is its max-validation-F1 operating point (the packaged 0.98 is precision-first and scores ~3% F1). A reference row, not a target. | Notes only. |

The C++ core/listen detector joins after F09 as a `cpp` detector.

## Metrics

Note metrics use guitar-live-notes' rule, so the numbers compare with its published results.

- **Notes** (`draft_tab.note_onset_50ms_accuracy` is the F1): precision, recall and F1 with one-to-one
  `mir_eval.transcription.match_notes` matching, exact rounded MIDI, 50 ms onset tolerance, no offset criterion.
  Reference notes with the same onset and rounded pitch on different strings count once. Recall is also reported per
  pattern group (guitar-live-notes' `reference_groups`): `single`, `strum` (3+ notes within 22 ms), `fast` (3+ within
  100 ms) and `let_ring` (another note still ringing). The target is judged on GuitarSet and Guitar-TECHS P3 pooled.
- **Single-note pitch** (`single_note.pitch_octave_accuracy`): each reference note is matched by onset alone
  (`mir_eval.transcription.match_note_onsets`, 50 ms, one-to-one). Accuracy = references with the exact pitch and
  octave / all references, so a missed note counts as wrong. Pitch-class-only accuracy and the octave-error rate
  (right pitch class, wrong octave) are reported alongside. The target is judged on the Guitar-TECHS P1 isolated notes.
- **Tuner** (`tuner.cents_error_median`, `tuner.cents_error_p95`), GuitarSet only: frames inside sustained single
  notes are scored, meaning exactly one string sounding, the note at least 0.30 s long, skipping its first 0.10 s and
  last 0.05 s. Each frame's detector f0 is compared with that string's GuitarSet pitch contour interpolated at the
  frame time (frames where the contour has a gap over 50 ms are left out). Median and 95th percentile of the absolute
  cents error, plus coverage (frames with a detector pitch / scored frames) and the gross-error rate (> 50 cents, of
  frames with a pitch).
- **Chords**, GuitarSet only, in two vocabularies: `majmin` (`mir_eval.chord.majmin`; reference chords it cannot
  compare are left out) and `full` (`mir_eval.chord.sevenths`). Detector labels such as `Bm` become Harte `B:min`
  first. Targets are judged on `majmin`.
  - `chord.time_accuracy`: time-weighted share of comparable reference time where the shown chord matches.
  - `chord.change_latency_s`: median, over reference changes between two different comparable chords, of the time
    from the reference boundary until the detector first shows the new chord inside that segment (0 if it already
    shows it). Changes never shown count toward the reported miss rate, not the median.
  - `chord.flicker_per_minute`: shown-chord segments shorter than 0.50 s whose label is wrong at their midpoint, per
    minute of comparable reference time.
- **Lab takes** (sequence checks, no timed labels): note sequence accuracy = longest common subsequence / expected
  length on full names with octave (`G#4`), so an octave error fails it; the expected chords must appear in order
  among the chords committed after ringing 0.25 s; the note count must stay within the stray-note limit. Takes whose
  audio is missing are skipped, not failed.

Results are pooled over clips and broken down per source and subset (`all`; GuitarSet also `comp` and `solo`).

## Reading the report

`report.md` has the targets table (pass, fail or n/a per detector, with the measured value), the comparison with the
saved baseline of the same kind, one section per detector (notes, single-note pitch, tuner, chords, lab takes), and
the dataset credits. n/a means there is nothing to measure: no data prepared for that target, or the detector does not
produce that output (`glnotes` has no chords or f0). GuitarSet is a studio acoustic recording and Guitar-TECHS is
electric; phone-mic results will differ, which is why Q08b exists.

To refresh the baselines after a deliberate detection change: run the full `score.py --save-baseline` and
`score.py --quick --save-baseline`, then commit `baselines/*.json` and `report.md`.

## Q08b guided recorder (design)

Not built yet (branch `Q08b-guided-recorder`, when Todd wants to record). It adds Todd's own labeled takes as new
lab/phone and lab/di sources.

- **Where**: a small Mac tool first, recording the Scarlett direct input and the phone mic at once. A GS Lab screen
  on the phone can reuse the same prompt list later.
- **Prompts**: a JSON list of short prompts with known content, for example "play open G, strum 4 times", "pick the
  A string 5th fret 4 times, let it ring", "play Bm → G → D → A, one bar each at 80 BPM", "play this 8-note phrase".
  The tool shows one prompt, counts in with a click, records it, and plays it back for keep or redo.
- **Labels**: written from the prompt content, not by hand. Onsets come from the click grid, refined by the same
  alignment `prepare.py` uses for Guitar-TECHS (`alignment_seconds`, ±100 ms); pitches and chord symbols come from the
  prompt. Output: one schema-v1 label file and one WAV per prompt and input, in the cache folder.
- **Sessions**: about 10 minutes each (roughly 30 prompts), so recording stays easy and a bad session is cheap to
  redo. Each session writes a small manifest (guitar, tuning check, inputs, date).
- **Scoring**: `score.py` picks the new sources up like any prepared source. The lab sequence checks stay for the
  existing regression takes.
