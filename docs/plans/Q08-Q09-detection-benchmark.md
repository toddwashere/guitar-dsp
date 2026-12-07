# Q08 + Q09: Detection quality benchmark and accuracy targets

**Status:** Ready
**Roadmap items:** Q08 (benchmark), Q09 (targets) · **Size:** M · **App:** Both
**Depends on:** F01; runs against the Python reference now and against C++ after F09 · **Branches:** `Q08a-benchmark-harness`, later `Q08b-guided-recorder`

## Goal

Every change to note or chord detection is scored on labeled guitar audio against agreed targets, so quality is measured, not guessed, and we know when a feature is good enough to ship.

## Context

- Existing material: 6 regression takes and recordings from the lab (`apps/gs-lab-ios/test-results/`, `prototypes/regression.py`).
- **Reuse Todd's `guitar-live-notes` repo (`~/GIT/guitar-live-notes`, MIT, Todd's code).** It already has: GuitarSet 1.1.0 and Guitar-TECHS download and preparation with checksum checks (`glnotes.guitarset`, `glnotes.guitar_techs`), player splits (train 00–03, validation 04, test 05), licence records (`DATA_LICENCES.md`: both CC BY 4.0, credits required), mir_eval-based scoring at 50 ms exact-pitch (`glnotes.evaluate`), pattern diagnostics (single / let-ring / strum / fast), detuning checks, and a phone-recording comparison against Basic Pitch labels (`reports/PITCH_RANKER.md`). Its own neural detector scored ~45% F1 on held-out GuitarSet at its best threshold (`reports/RESULTS.md`): useful as a reference row, not a target.
- Public labeled data: **GuitarSet** (acoustic, mic + hexaphonic, CC BY 4.0) and **Guitar-TECHS** (electric DI and mic'd amp, CC BY 4.0). Credits as in guitar-live-notes' `DATA_LICENCES.md`.
- D36 (claims only what's measurable), D49 (benchmark approach), D50 (detection threading).
- Todd's own recordings come later (Q08b), optional.

## Decisions already made (don't re-decide)

- D49: start with GuitarSet, Guitar-TECHS and existing takes; Todd's guided recording session is a later, optional step (short chunks).
- D51: reuse guitar-live-notes' dataset preparation, licence records and scoring instead of rebuilding them; copy the needed modules into `benchmark/` (keeping their MIT notice and a note of the source commit) so this repo stays self-contained.
- Q09 starting targets (Todd, 2026-12-06), adjustable later:

| Feature | Metric | Target |
|---|---|---|
| Tuner | pitch error on sustained single notes | within ±3 cents (median), ±5 cents (95th percentile) |
| Single-note games | pitch class + octave correct on clean single notes | ≥ 98% |
| Live chord display | share of time the shown chord is right; change latency; flicker | ≥ 90%; ≤ 0.3 s; ≤ 1 flicker per minute |
| Draft tab | notes with correct pitch and onset within 50 ms | ≥ 85% |

## Scope

**In:** dataset download/prep scripts (data kept out of git, cached locally), label conversion, metrics, a scoring CLI, a report, targets file, local-CI hook (fast subset), Q08b guided recorder design.
**Out:** improving detection (Q10, Q11), polyphonic note detection (Q12).

## Requirements

1. `benchmark/` folder (self-contained): `README.md`, `targets.json` (the table above), `datasets/` (GuitarSet and Guitar-TECHS preparation copied from guitar-live-notes, caching audio outside the repo, e.g. `~/.cache/guitar-speech-bench/`, or pointing at an existing guitar-live-notes `data/` folder to avoid re-downloading ~700 MB), `labels/` format spec, `score.py` reusing guitar-live-notes' mir_eval scoring and pattern diagnostics, extended with the chord and tuner metrics below, and `report.md` output.
2. Common label format: per clip, a list of note events (onset, offset, MIDI pitch, string if known) and chord segments (start, end, chord symbol mapped to music-theory-core's chord ids where possible).
3. Detectors under test: the Python fast-lane reference now; the C++ `core/listen` after F09; and, as a reference row, guitar-live-notes' exported model via its CLI (`glnotes detect`) at its max-F1 threshold. All produce the common event format.
4. Metrics: note precision/recall/F1 with onset tolerance (50 ms) and pitch class/octave accuracy; tuner cents error; chord segment accuracy (time-weighted), change latency, flicker rate. Results per subset (single notes, strummed, picked chords, fast runs) and per source (GuitarSet mic, hex, lab phone takes).
5. `score.py --quick` runs a fixed small subset in under ~2 minutes and is added to local CI as a non-blocking report (prints scores and the comparison to targets and to the last saved baseline); the full run is manual.
6. Baseline: the first full run's scores are saved in `benchmark/baselines/` and the report states which targets pass today.
7. **Q08b (later, separate PR):** a guided recorder (in GS Lab or a small Mac tool) that prompts Todd ("play open G, strum 4 times"), records each prompt, and writes the labels automatically; sessions of ~10 minutes; phone mic and Scarlett direct input. Design it here; build it when Todd wants to record.

## Interfaces and files

Create: `benchmark/**`. Modify: `scripts/ci/local.sh` (quick score, non-blocking), `.gitignore` (local caches, reports).

## Tasks

- [ ] 1. Read guitar-live-notes (README, DATA_LICENCES.md, `src/glnotes/` guitarset, guitar_techs, evaluate); copy the needed modules into `benchmark/` with the MIT notice and source commit; record dataset licences and credits in `benchmark/README.md`.
- [ ] 2. Dataset preparation using the copied code (or an existing local guitar-live-notes data folder); lab takes labeled from their known content (regression.py expectations).
- [ ] 3. Metrics and scoring CLI with unit tests on tiny synthetic cases.
- [ ] 4. Wire the Python reference detector; run full; save baseline; write the report.
- [ ] 5. `targets.json`; quick subset in local CI (non-blocking).
- [ ] 6. Q08b design notes in the README.

## Acceptance criteria

- [ ] `benchmark/score.py` runs end to end on GuitarSet + lab takes and writes `report.md` with every metric and target pass/fail.
- [ ] Baseline saved; quick run in local CI under ~2 minutes.
- [ ] Licence of every dataset recorded.

## Manual checks (for Todd)

- Read `benchmark/report.md`: which targets pass today, which don't.

## Risks and notes

- GuitarSet is acoustic and recorded in a studio; phone-mic and electric results will differ, which is why Q08b exists.
- Chord vocabulary: GuitarSet includes 7ths and other qualities the current detector doesn't know; score both "major/minor only" and "full vocabulary" so Q11's gain shows.

## Open questions

(none yet)
