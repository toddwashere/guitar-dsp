# Detection benchmark report

Mode **full** · split test · 2026-12-08T19:29:32+00:00 · commit `6c1d6917b40a95c79305a6ce0a1648783e2b3437` · elapsed 231 s · glnotes threshold 0.82

GuitarSet is a studio acoustic recording and Guitar-TECHS is electric DI / mic'd amp: phone-mic results will differ (Q08b adds Todd's own takes).

## Targets (Q09)

Each target from `benchmark/targets.json`, judged per detector as pass, fail or n/a (nothing to measure: no data prepared for it, or the detector does not produce it). Chord targets use the `majmin` vocabulary.

| Target | Goal | Judged on | fastlane | glnotes |
|---|---|---|---|---|
| `tuner.cents_error_median` | ≤ 3.0 ¢ | guitarset/mic | 3.3 ¢ fail | n/a |
| `tuner.cents_error_p95` | ≤ 5.0 ¢ | guitarset/mic | 33.1 ¢ fail | n/a |
| `single_note.pitch_octave_accuracy` | ≥ 98.0% | guitar-techs/singlenotes-di, guitar-techs/singlenotes-micamp | 96.5% fail | 17.0% fail |
| `chord.time_accuracy` | ≥ 90.0% | guitarset/mic | 35.3% fail | n/a |
| `chord.change_latency_s` | ≤ 0.30 s | guitarset/mic | 0.36 s fail | n/a |
| `chord.flicker_per_minute` | ≤ 1/min | guitarset/mic | 81.33 fail | n/a |
| `draft_tab.note_onset_50ms_accuracy` | ≥ 85.0% | guitarset/mic, guitar-techs/di, guitar-techs/micamp | 31.3% fail | 38.1% fail |

## Compared with the saved baseline

This run is the saved baseline from 2026-12-08T19:29:32+00:00 at commit `6c1d6917b40a95c79305a6ce0a1648783e2b3437`.

| Target | Detector | Now | Baseline |
|---|---|---|---|
| `tuner.cents_error_median` | fastlane | 3.3 ¢ fail | 3.3 ¢ fail |
| `tuner.cents_error_median` | glnotes | n/a | n/a |
| `tuner.cents_error_p95` | fastlane | 33.1 ¢ fail | 33.1 ¢ fail |
| `tuner.cents_error_p95` | glnotes | n/a | n/a |
| `single_note.pitch_octave_accuracy` | fastlane | 96.5% fail | 96.5% fail |
| `single_note.pitch_octave_accuracy` | glnotes | 17.0% fail | 17.0% fail |
| `chord.time_accuracy` | fastlane | 35.3% fail | 35.3% fail |
| `chord.time_accuracy` | glnotes | n/a | n/a |
| `chord.change_latency_s` | fastlane | 0.36 s fail | 0.36 s fail |
| `chord.change_latency_s` | glnotes | n/a | n/a |
| `chord.flicker_per_minute` | fastlane | 81.33 fail | 81.33 fail |
| `chord.flicker_per_minute` | glnotes | n/a | n/a |
| `draft_tab.note_onset_50ms_accuracy` | fastlane | 31.3% fail | 31.3% fail |
| `draft_tab.note_onset_50ms_accuracy` | glnotes | 38.1% fail | 38.1% fail |

## Detector: fastlane

Clips without results (1, left out of the scores below):

- guitarset/mic/05_Rock1-90-C#_comp: fastlane failed on 05_Rock1-90-C#_comp.wav: ValueError: cannot convert float NaN to integer

### Notes (exact pitch, 50 ms onset)

| Source | Subset | Clips | Audio | Reference | Detected | Precision | Recall | F1 | Recall single | Recall strum | Recall let_ring | Recall fast |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| guitarset/mic | all | 59 | 1796 s | 8437 | 3308 | 57.8% | 22.7% | 32.6% | 59.0% (2586) | 3.1% (4224) | 21.6% (1132) | 2.0% (495) |
| guitarset/mic | comp | 29 | 882 s | 6259 | 1479 | 36.1% | 8.5% | 13.8% | 38.5% (481) | 3.1% (4221) | 19.4% (1065) | 2.0% (492) |
| guitarset/mic | solo | 30 | 914 s | 2178 | 1829 | 75.3% | 63.3% | 68.8% | 63.7% (2105) | 0.0% (3) | 56.7% (67) | 0.0% (3) |
| guitar-techs/di | all | 12 | 482 s | 1939 | 660 | 55.8% | 19.0% | 28.3% | 54.8% (354) | 7.7% (195) | 13.0% (989) | 7.5% (401) |
| guitar-techs/micamp | all | 12 | 482 s | 1938 | 684 | 55.0% | 19.4% | 28.7% | 53.8% (353) | 7.2% (195) | 13.7% (989) | 9.2% (401) |
| guitar-techs/singlenotes-di | all | 1 | 552 s | 141 | 143 | 95.1% | 96.5% | 95.8% | 98.6% (138) | – (0) | 0.0% (3) | – (0) |
| guitar-techs/singlenotes-micamp | all | 1 | 552 s | 141 | 140 | 97.1% | 96.5% | 96.8% | 98.6% (138) | – (0) | 0.0% (3) | – (0) |

### Single-note pitch (onset-matched, missed notes count as wrong)

| Source | Subset | Reference | Pitch + octave | Pitch class only | Octave errors |
|---|---|---|---|---|---|
| guitarset/mic | all | 8437 | 21.7% | 25.9% | 4.2% |
| guitarset/mic | comp | 6259 | 7.3% | 11.7% | 4.4% |
| guitarset/mic | solo | 2178 | 62.9% | 66.9% | 3.9% |
| guitar-techs/di | all | 1939 | 16.9% | 22.3% | 5.4% |
| guitar-techs/micamp | all | 1938 | 16.8% | 22.6% | 5.8% |
| guitar-techs/singlenotes-di | all | 141 | 96.5% | 96.5% | 0.0% |
| guitar-techs/singlenotes-micamp | all | 141 | 96.5% | 96.5% | 0.0% |

### Tuner (sustained single notes)

| Source | Subset | Frames | Median error | 95th percentile | Coverage | Gross (> 50 ¢) |
|---|---|---|---|---|---|---|
| guitarset/mic | all | 6107 | 3.3 ¢ | 33.1 ¢ | 95.6% | 3.1% |
| guitarset/mic | comp | 1335 | 2.3 ¢ | 18.7 ¢ | 86.1% | 3.3% |
| guitarset/mic | solo | 4772 | 3.8 ¢ | 34.4 ¢ | 98.3% | 3.1% |

### Chords

| Source | Subset | Vocabulary | Time accuracy | Change latency (median) | Changes missed | Flicker / min |
|---|---|---|---|---|---|---|
| guitarset/mic | all | majmin | 35.3% | 0.36 s | 25.6% of 285 | 81.33 |
| guitarset/mic | all | full | 32.0% | 0.28 s | 38.0% of 263 | 87.70 |
| guitarset/mic | comp | majmin | 58.4% | 0.26 s | 9.3% of 140 | 51.53 |
| guitarset/mic | comp | full | 53.9% | 0.25 s | 24.8% of 129 | 57.27 |
| guitarset/mic | solo | majmin | 13.5% | 0.68 s | 41.4% of 145 | 109.51 |
| guitarset/mic | solo | full | 11.5% | 0.69 s | 50.7% of 134 | 116.26 |

### Lab takes (sequence checks)

| Take | Status | Details |
|---|---|---|
| mary-melody | pass | notes pass (100.0% of the sequence): G#4 F#4 E4 F#4 G#4 G#4 G#4 F#4 F#4 F#4 G#4 B4 B4 G#4 F#4 E4 F#4 G#4 G#4 G#4 G#4 F#4 F#4 G#4 F#4 E4 G#4 E4 F#4 F#4 E4 |
| slow-strum | pass | chords pass: Bm B Bm G D A Bm G D A Em Bm; stray notes pass: 9 (≤ 12) |
| fast-strum | pass | chords pass: B Bm G D A Bm G D A Bm G D A D G Bm; stray notes pass: 1 (≤ 5) |
| strum-and-sing | pass | stray notes pass: 16 (≤ 20) |

## Detector: glnotes

### Notes (exact pitch, 50 ms onset)

| Source | Subset | Clips | Audio | Reference | Detected | Precision | Recall | F1 | Recall single | Recall strum | Recall let_ring | Recall fast |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| guitarset/mic | all | 60 | 1828 s | 8714 | 9714 | 42.9% | 47.8% | 45.2% | 65.1% (2590) | 45.2% (4448) | 24.6% (1135) | 35.3% (541) |
| guitarset/mic | comp | 30 | 914 s | 6536 | 6457 | 39.4% | 38.9% | 39.1% | 21.6% (485) | 45.2% (4445) | 22.3% (1068) | 35.3% (538) |
| guitarset/mic | solo | 30 | 914 s | 2178 | 3257 | 49.8% | 74.5% | 59.7% | 75.1% (2105) | 33.3% (3) | 61.2% (67) | 33.3% (3) |
| guitar-techs/di | all | 12 | 482 s | 1939 | 290 | 41.7% | 6.2% | 10.9% | 15.8% (354) | 9.7% (195) | 4.0% (989) | 1.5% (401) |
| guitar-techs/micamp | all | 12 | 482 s | 1938 | 110 | 39.1% | 2.2% | 4.2% | 5.9% (353) | 5.1% (195) | 0.7% (989) | 1.2% (401) |
| guitar-techs/singlenotes-di | all | 1 | 552 s | 141 | 54 | 40.7% | 15.6% | 22.6% | 15.9% (138) | – (0) | 0.0% (3) | – (0) |
| guitar-techs/singlenotes-micamp | all | 1 | 552 s | 141 | 84 | 50.0% | 29.8% | 37.3% | 30.4% (138) | – (0) | 0.0% (3) | – (0) |

### Single-note pitch (onset-matched, missed notes count as wrong)

| Source | Subset | Reference | Pitch + octave | Pitch class only | Octave errors |
|---|---|---|---|---|---|
| guitarset/mic | all | 8714 | 20.4% | 23.5% | 3.0% |
| guitarset/mic | comp | 6536 | 11.0% | 14.8% | 3.9% |
| guitarset/mic | solo | 2178 | 48.9% | 49.4% | 0.5% |
| guitar-techs/di | all | 1939 | 4.3% | 5.8% | 1.5% |
| guitar-techs/micamp | all | 1938 | 1.6% | 2.0% | 0.4% |
| guitar-techs/singlenotes-di | all | 141 | 12.1% | 12.1% | 0.0% |
| guitar-techs/singlenotes-micamp | all | 141 | 22.0% | 23.4% | 1.4% |

### Tuner (sustained single notes)

| Source | Subset | Frames | Median error | 95th percentile | Coverage | Gross (> 50 ¢) |
|---|---|---|---|---|---|---|
| – | – | – | n/a: no f0 from this detector or no contour data | | | |

### Chords

| Source | Subset | Vocabulary | Time accuracy | Change latency (median) | Changes missed | Flicker / min |
|---|---|---|---|---|---|---|
| – | – | – | n/a: no chords from this detector or no chord labels | | | |

### Lab takes (sequence checks)

| Take | Status | Details |
|---|---|---|
| mary-melody | fail | notes fail (0.0% of the sequence):  |
| slow-strum | fail | chords n/a: detector shows no chords; stray notes fail: 18 (≤ 12) |
| fast-strum | fail | chords n/a: detector shows no chords; stray notes fail: 34 (≤ 5) |
| strum-and-sing | pass | stray notes pass: 5 (≤ 20) |

## Dataset credits

- **GuitarSet 1.1.0** by Qingyang Xi, Rachel M. Bittner, Johan Pauwels, Xuzhou Ye, and Juan P. Bello.
  [Dataset and citation](https://doi.org/10.5281/zenodo.3371780) · [Project](https://guitarset.weebly.com/).
  Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changes: JAMS annotations converted to the
  benchmark label format (notes, performed chords, pitch contours).
- **Guitar-TECHS** by Hegel Pedroza, Wallace Abreu, Ryan M. Corey, and Iran R. Roman.
  [Dataset and full credits](https://zenodo.org/records/14963133) · [Project and citation](https://guitar-techs.github.io/).
  Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changes: MIDI converted to note labels and
  shifted by an estimated constant alignment offset.
- **Lab takes**: Todd's own recordings (`apps/ios/test-results/Recordings/`).
