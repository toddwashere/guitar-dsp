# G05: Kit player v2: finish and harden the playing behaviours

**Status:** Approved
**Roadmap item:** G05 · **Size:** M · **App:** Both
**Depends on:** F07e (Kits module), F09 (fast-lane pitch in C++), Q08a (benchmark harness); Q10 improves it further · **Branch:** `G05-kit-player-v2`

## Goal

Speak Kits feel like playing an instrument: a single note follows your bends and vibrato smoothly, picking harder sounds louder (and brighter where the kit allows), held notes sustain while the string rings and fade when it does, and chords trigger cleanly without warbling. Each behaviour is measured, so later changes can't quietly break it.

## Context

- **Most behaviours already exist** in `src/audio/KeyedPlayer.h/.cpp` (design doc §22–§25, D25.1–D25.7): `glide` (pitch follows exact frequency), `followLevel` (volume follows the strings), `legato`, `letRing`, `sustainHold` with `loopStart`/`loopEnd`, `releaseMs`, `oneShot`, choke groups, octave folding baked into `root` by `tools/kitbuilder`, and the kit-format v2 `play` fields (`followPitch`, `followDynamics`, `sustain`, `attackMs`, `releaseMs`, `fold`, `chokeGroups`).
- What's missing is mostly **measurement, consistency and the single-note rule**: behaviour depends on the old tracker; there are no golden renders of bends or held notes; dynamics only scale volume; chords can trigger glide warble.
- F09 moves pitch detection to `core/listen` on a background thread; this plan switches the kit player to its note, frequency and confidence.

## Decisions already made (don't re-decide)

- D54 (Todd, 2026-12-07): **pitch follow applies to single notes only.** When more than one string rings (a chord), sounds trigger at their mapped pitch without glide.
- D25.x kit format v2 fields stay as they are; any new field goes through the F11 contract with a version bump.
- D50: detection runs on the background analysis thread; the kit player reads its results lock-free.

## Scope

**In:** single-note vs chord rule; dynamics (velocity from pick strength to gain, optional brightness); sustain loop seam and release quality; switching the player to `core/listen` results; measurable trigger latency and accuracy; golden renders; defaults per kit category.
**Out:** new kit content and polish (K03), duet harmony (G13), reactive kits (G14), MIDI out (G17), drum-layout changes.

## Requirements

1. **Single note vs chord:** the player uses the listen service's polyphony estimate (or pitch confidence) to decide; with one note sounding, glide and vibrato follow within the kit's `glideMs`; with a chord, each triggered sound plays at its mapped pitch with no glide. No audible warble when strumming chords on a glide kit.
2. **Dynamics:** each pluck's attack strength sets a velocity (0–1) with a gentle curve; velocity scales the sound's gain (±12 dB range, kit-adjustable) and, when the kit sets `followDynamics`, opens the tone filter a little with harder picking. Optional sound field `velocity: [lo, hi]` (F11 version bump) lets a kit pick a soft or hard recording; at least one test kit uses it.
3. **Sustain and release:** loops play seamlessly (a short equal-power crossfade at the seam when the kit's loop isn't already crossfaded); release follows the string's decay with the kit's `releaseMs`; muting the strings stops the sound within `releaseMs` + 20 ms.
4. **Uses `core/listen`:** note, exact frequency, confidence and onset come from the F09 listen service; the old in-player tracker paths are removed once renders match or improve.
5. **Measured quality** (scored by the Q08 harness on single-note material): right sound for the note ≥ 97%; median time from pluck to sound ≤ 25 ms; no double triggers on a single pluck in the test set.
6. **Per-category defaults** applied when a kit doesn't say: sustained instruments (strings, flute, pads) glide on, followLevel on, sustainHold on; plucked/decaying (piano, mallets) letRing on, glide off; drums oneShot. Documented in the kit format docs.

## Interfaces and files

Modify: `core/kits/KeyedPlayer.*` (after F06/F07 paths), the Kits module, `tools/kitbuilder` (velocity field, defaults), F11 schema (`velocity`), kit format docs.
Create: `tests/kits/` behaviour tests, golden renders `tests/golden/renders/kits/` (bend, vibrato, held note and release, soft vs hard pluck, chord on a glide kit, drum choke).

## Tasks

- [ ] Golden renders of today's behaviour on fixed recordings (so changes are visible), plus the Q08 kit metrics as a baseline.
- [ ] Switch the player to `core/listen` results; renders equal or better; remove the old tracker paths.
- [ ] Single-note vs chord rule; test with a strummed-chord recording on a glide kit.
- [ ] Velocity and brightness; `velocity` field through F11 and kitbuilder; one test kit.
- [ ] Loop seam crossfade and release; tests for seam clicks and mute-to-silence time.
- [ ] Per-category defaults; kit docs.
- [ ] Record before/after metrics in the PR report; ask Todd for the listening check.

## Acceptance criteria

- [ ] Requirement 5 numbers met on the benchmark single-note set, before/after recorded.
- [ ] Glide kit + strummed chord render has no pitch warble (pitch-deviation test).
- [ ] Loop seam: no sample jump above a set threshold; mute-to-silence within `releaseMs` + 20 ms.
- [ ] No allocation or locks on the audio thread; local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Play a slow bend and wide vibrato on a flute or strings kit: smooth, no steps.
2. Strum chords on the same kit: no warble.
3. Pick softly, then hard: clearly quieter and louder (and brighter on kits that allow it).
4. Hold a note on a sustained kit until the string dies: it fades with the string; mute the strings: it stops quickly.

## Risks and notes

- Polyphony estimation from a single mono input is imperfect; when unsure, prefer "chord" (no glide) to avoid warble.
- Velocity curves are taste; keep them kit-adjustable.

## Open questions

- None yet.
