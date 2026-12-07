# Q11: Theory-informed chord detection

**Status:** Approved
**Roadmap item:** Q11 · **Size:** L · **App:** Both
**Depends on:** F09 (`core/listen`), Q08a (benchmark with chord metrics), T01b (music-theory-core submodule); Q10 helpful for the bass note · **Branch:** `Q11a-chord-baseline`, then one branch per step

## Goal

The live chord readout is right, quick and steady: at least 90% of the time correct, changes shown within 0.3 s, and at most one flicker a minute, by matching against the chord definitions in music-theory-core, using the bass note and the song's key, and smoothing over time.

## Context

- F09's fast lane matches FFT chroma against chord templates per hop (`ChordMatcher`). Q08 scores chord segments (time-weighted accuracy, change latency, flicker rate) on GuitarSet's chord annotations and lab takes.
- music-theory-core (D48) holds `chords.json` (42 chord formulas with intervals, required/optional tones, priority, symbols and aliases), pulled in at `external/music-theory-core`.
- D49 targets: live chords ≥ 90% time-correct, ≤ 0.3 s change latency, ≤ 1 flicker per minute.

## Decisions already made (don't re-decide)

- D57 (Todd, 2026-12-07): **first version covers common chords** (about 12 types: major, minor, 7, maj7, m7, sus2, sus4, power (5), dim, aug, m7♭5, 6) in all 12 roots, plus slash chords from the bass note; the rest of the 42 come later behind the same code.
- Chord definitions come from music-theory-core's JSON, read at build time (no hand-written chord tables in `core/listen`). This plan does not need the full C++ theory port (T04).
- D50: background analysis thread.

## Scope

**In:** templates generated from `chords.json` with weights for required/optional tones; bass-note estimate for slash chords and inversions; a running key estimate that gently favours chords in the key; causal smoothing (an online HMM/Viterbi with a short fixed lag, or equivalent) with a chord-change penalty; "no chord" state for silence and single notes; per-step benchmark reports.
**Out:** extended and altered chords beyond the first set (later, data-driven), chord-shape (fingering) detection, polyphonic notes (Q12), Fret Bard UI.

## Requirements

1. **Templates from data:** a build step turns `chords.json` (filtered to the first-set chord ids) into a generated C++ table; a test fails if the JSON and the table disagree.
2. **Bass:** a low-frequency pitch estimate (lowest sounding string) names the bass; if it isn't the root and is a chord tone or a common bass note, report a slash chord (e.g. C/E, D/F♯).
3. **Key context:** a running key estimate (from recent chroma and chosen chords) adds a small bonus to diatonic chords; its strength is tuned on validation and can be turned off; it never forces a chord the chroma clearly contradicts.
4. **Smoothing:** causal decoding with at most 0.3 s lag; a change requires the new chord to win by a margin for a minimum time; target ≤ 1 flicker per minute on strummed material.
5. **No chord:** silence, single-note lines and noise report "no chord" instead of guessing.
6. **Benchmark discipline:** every step has a before/after table (accuracy, latency, flicker) on the held-out split; tuning on validation only.
7. Output events carry chord id (music-theory-core id), root, bass, quality and confidence, so takes (F10) and the UI use the same names.

## Interfaces and files

Create: `core/listen/chords/` (template generator, `ChordModel`, `KeyTracker`, `ChordDecoder`), a CMake step that reads `external/music-theory-core/data/chords.json`, `tests/core/listen/chords/`.
Modify: `ChordMatcher` (replaced or wrapped), `ListenEvent` chord fields, `benchmark/` reports.

## Tasks

- [ ] Q11a. Baseline chord metrics for the F09 matcher; error breakdown (wrong quality, wrong root, slash missed, flicker, late). Deliver.
- [ ] Q11b. Templates generated from `chords.json` (first set) with tone weights. Deliver.
- [ ] Q11c. Bass note and slash chords. Deliver.
- [ ] Q11d. Smoothing decoder with change penalty and lag bound. Deliver.
- [ ] Q11e. Key context bonus. Deliver.
- [ ] Final report against D49 targets with remaining error types.

## Acceptance criteria

- [ ] Held-out chord accuracy ≥ 90% time-correct, median change latency ≤ 0.3 s, flicker ≤ 1/min, or a final report explaining the gap.
- [ ] JSON/table consistency test passes; no hand-written chord tables.
- [ ] No allocation or locks on the audio thread; local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Strum a few songs you know (open chords, a barre song, one with slash chords like a walking bass line); watch the readout in GS Lab or the app: right, quick, steady?
2. Play a single-note melody: the chord readout should show "no chord", not random chords.

## Risks and notes

- Key bias can lock in the wrong key on modal or borrowed-chord songs; keep it gentle and measurable.
- GuitarSet chord labels include extensions; map them to the first-set chords for scoring (documented in the benchmark).

## Open questions

- None yet.
