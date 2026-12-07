# Q10: Single-note detection to target

**Status:** Approved
**Roadmap item:** Q10 · **Size:** L · **App:** Both
**Depends on:** F09 (`core/listen` in C++), Q08a (benchmark harness and baseline) · **Branch:** `Q10a-note-baseline`, then one branch per improvement

## Goal

Single notes (the tuner, Speak Kits, coaching and games) are detected well enough to trust: at least 98% of single notes right within 50 ms, tuner accurate to ±3 cents, including low notes on the E and A strings, measured on the benchmark so every change proves itself.

## Context

- F09 ports the Swift fast lane (YIN pitch, onset detector, picking rules) to `core/listen` with `fastlane_reference.py` as the oracle. Q08 scores it on GuitarSet and Guitar-TECHS single-note material plus lab takes.
- D49 targets: tuner ±3 cents median; single notes ≥ 98%; draft tab ≥ 85% notes (that last one is R06).
- Common failure types in pitch trackers on guitar: octave errors (especially on low notes and strong 2nd harmonics), late detection of low notes (the analysis window is too short for their period), ghost notes from ringing strings, missed soft plucks, unstable cents on vibrato.

## Decisions already made (don't re-decide)

- D57 (Todd, 2026-12-07): **tune the existing signal-processing detector first; no machine learning in this plan.** If the targets can't be met this way, stop and report which failure types remain; R07 (model-assisted pitch) is the fallback.
- D50: detection runs on the background analysis thread.

## Scope

**In:** error analysis by type; fixes inside `core/listen` (YIN thresholds, octave checks, pitch-dependent window, interpolation, note segmentation and hysteresis, confidence); per-change benchmark reports; a latency budget.
**Out:** chords (Q11), polyphonic notes (Q12, R06), machine-learned models (R07), new datasets (Q08b).

## Requirements

1. **Baseline report:** run the full Q08 benchmark on `core/listen` single-note subsets and break errors down by type (octave, onset late, missed, ghost, wrong semitone) and by string/pitch range. Saved in `benchmark/baselines/`.
2. **Every change** is one small branch with a before/after benchmark table; a change is delivered only if it improves its target error type and does not make any other metric worse beyond noise (set the noise band from repeated runs).
3. **Improvements to try, in order of expected value** (the agent may reorder by the baseline's error breakdown): octave-error check (compare candidates at τ/2 and 2τ; prefer the lower octave only with clear evidence); pitch-dependent analysis window (longer window when the estimate is low, e.g. below A2) within the latency budget; parabolic interpolation for cents; YIN threshold and confidence tuning on the validation split only; note segmentation with onset + pitch-stability hysteresis to remove ghost notes from ringing strings; soft-pluck onset sensitivity.
4. **Latency budget:** median time from the true onset to the reported note ≤ 30 ms; 90th percentile ≤ 60 ms (low E allowed ≤ 80 ms).
5. **Tuner:** median cents error ≤ 3 on sustained single notes; stable readout (standard deviation ≤ 2 cents on a steady note).
6. **No overfitting:** thresholds are tuned on the validation split; results are reported on the held-out test split only.
7. Updates `fastlane_reference.py` only if the Python oracle is still used elsewhere; otherwise records in the plan that C++ is now the reference.

## Interfaces and files

Modify: `core/listen/*` (Yin, OnsetDetector, PickingRules, ListenService confidence), `benchmark/` reports and baselines.
Create: `tests/core/listen/` cases for each fixed failure (short clips that failed before).

## Tasks

- [ ] Q10a. Baseline and error breakdown. Deliver.
- [ ] Q10b… One branch per improvement from Requirement 3, each with its before/after table and a regression clip test. Deliver each.
- [ ] Final report: which D49 targets pass; if any don't, the remaining error types and a recommendation (more data via Q08b, or R07).

## Acceptance criteria

- [ ] Held-out single-note F1 (onset 50 ms, correct pitch) ≥ 0.98, or a final report explaining the gap.
- [ ] Latency and tuner numbers from Requirements 4–5 met or reported.
- [ ] Each fixed failure has a regression clip test.
- [ ] No allocation or locks on the audio thread (only the background thread changed); local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Tuner: tune each string on the iPhone mic and on an interface; the needle should be steady.
2. Play slow and fast single-note lines on a Speak Kit; note any wrong or late notes, especially on the low strings.

## Risks and notes

- Longer windows for low notes cost latency; the budget allows a little more for the low E.
- Phone-mic recordings are noisier than GuitarSet; watch the lab-take subset.

## Open questions

- None yet.
