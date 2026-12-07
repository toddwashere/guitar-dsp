# F10: Port fretboard, chord shapes and takes to C++ (`core/takes`)

**Status:** Ready
**Roadmap item:** F10 · **Size:** M · **App:** Both
**Depends on:** F09, T01b · **Branch:** `F10-takes-fretboard`

## Goal

Turning detected notes and chords into tab, chord shapes and saved takes is shared C++, with a documented, versioned take format, so the main app, Fret Bard's notebook and later the web can read and write the same takes.

## Context

- Swift today (lab): `Songs/Take.swift` (take model, `TakeStore`, `Fretboard` incl. `bestFingering`), `Tab/ChordShapes.swift` (24 voicings), tab and chart views (UI stays in the lab until F14).
- Python reference: `fastlane_reference.py` (`note_events`, `Fretboard`, `ascii_tab`), `regression.py`.
- Rules (mobile-port design §16–17): 4-fret hand window, open strings free in open position, string-jump cost, whole-take dynamic programming (`bestFingering`), octave-slip fix on saved takes, chord-shape drawing rules under picking, takes saved as `Documents/Takes/<id>/audio.caf` + `take.json`.
- music-theory-core (T01, submodule at `external/music-theory-core`) has instrument/tuning data and voicing vectors: use its tuning data instead of hard-coded standard tuning; full voicing generation stays T04.
- D29, D30, F11 (format contract style).

## Decisions already made (don't re-decide)

- Tab is a playable draft, not "your" fingering (D36 spirit); users can edit later (D03).
- Take format is versioned JSON next to the audio file, specified like `.gspeak` (F11 style).

## Scope

**In:** `core/takes/` (Fretboard placement live and whole-take, ChordShapes, Take model, TakeStore read/write, tab/chart data builders), take format spec + schema, tests from the Python reference and existing takes, the lab using it.
**Out:** UI views (F14), editing (D03), new tunings beyond reading the kit's data (standard tuning default; others via music-theory-core).

## Requirements

1. Same fingering output as the Swift/Python versions on the regression takes (e.g. Mary: e|4 2 0 2 4 4 4 · 2 2 2 · 4 7 7).
2. `docs/formats/take.md` + `formats/schemas/take.schema.json`: fields (id, title, created, duration, audio file, sample rate, key, tempo, bars, chords with times, notes with times/string/fret/cents, tuning, `formatVersion`), versioning rules like F11.
3. Existing takes saved by the lab load (fixtures from `test-results/Takes`); old versions upgrade in memory.
4. Tuning comes from `external/music-theory-core/data/instruments.json` (default `guitar-6/standard`); the fingering works for any 6-string tuning and is tested with drop D.
5. Lab uses the C++ take store and fingering via interop; its Songs tab behaves as before; Swift versions removed.

## Interfaces and files

Create: `core/takes/*`, `tests/core/takes/*`, `docs/formats/take.md`, `formats/schemas/take.schema.json`.
Modify: lab Swift (`Take.swift`, `ChordShapes.swift` replaced by interop wrappers).

## Tasks

- [ ] 1. Oracle fixtures from the Python reference for fingering and tab on the regression takes.
- [ ] 2. Port Fretboard (live and whole-take), octave-slip fix, ChordShapes; tests.
- [ ] 3. Take model, format spec, schema, store; round-trip and old-take tests.
- [ ] 4. Tuning from music-theory-core; drop-D test.
- [ ] 5. Lab switches; remove Swift versions; full local CI.

## Acceptance criteria

- [ ] Fingering and tab match the reference on the regression takes.
- [ ] All existing lab takes load; round-trip tests pass.
- [ ] Lab Songs tab works on the phone (Todd's check).

## Manual checks (for Todd)

- In GS Lab: open old takes, record a new one, view Tab and Chart.

## Risks and notes

- Floating-point differences can flip ties in dynamic programming; make tie-breaking explicit and deterministic.

## Open questions

(none yet)
