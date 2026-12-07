# F09: Port the fast lane to C++ (`core/listen`)

**Status:** Ready
**Roadmap item:** F09 · **Size:** L · **App:** Both
**Depends on:** F06, F08 (paths/logging), Q08a (benchmark harness) preferred · **Branch:** `F09-listen-fast-lane`

## Goal

Note and chord detection runs in shared C++ so the Mac app, the AU, the iPhone app, later Android and Fret Bard all use one implementation, measured by the benchmark, and the lab app uses it too.

## Context

- Swift today (after F06 in `apps/gs-lab-ios/`): `Live/FastLane.swift` (561 lines: chord + single note per 2048-sample hop), `Live/LiveListener.swift` (input capture, three lanes), `Live/SampleRing.swift`.
- Spec: `apps/gs-lab-ios/prototypes/fastlane_reference.py` (the Swift is a line-by-line port) and `regression.py` (6 takes: Mary, slow/fast strums, strum + sing, lab fast riff, Songs riff take); recordings in `apps/gs-lab-ios/test-results/Recordings/`.
- Algorithm (mobile-port design §15–17): 8192-point Hann FFT every 2048 samples; 12-bin chroma + bass chroma; overtone-aware templates for 24 major/minor chords with root bonus and hysteresis; YIN for single notes; spectral-flux onsets with attack-jump rules ("one pluck, one note"); picked-vs-strummed chord hiding; low-pick last-chance rule.
- The Mac plugin has its own C++ pitch tracker (`PitchTrackedCarrier`, `NewNoteDetector`, `OnsetDetector`): don't merge them in this plan; note overlaps in the PR.
- D29, D36, D50.

## Decisions already made (don't re-decide)

- D50: analysis runs on a background thread fed by a lock-free ring buffer from the audio input, not on the audio thread. Results are events with confidence, delivered through a lock-free queue.
- Use native platform speed: FFTs through JUCE `dsp::FFT`, which uses Apple's Accelerate/vDSP on Mac and iOS (check the build enables it; record the engine in use in the PR). Apple has no native note or chord detection API (Music Understanding has key/tempo/structure only), so this algorithm stays ours; Apple frameworks remain behind interfaces for tempo/key (Music Understanding), speech and TTS (F08).
- D50: the lab app switches to the C++ implementation (Swift/C++ interop) as soon as parity is reached; the Swift `FastLane` is then deleted.
- Behaviour must match the reference first; improvements are Q10/Q11, measured by Q08.

## Scope

**In:** `core/listen/` (analysis engine, chroma, chord matcher, YIN, onset detector, picking logic), a listener service on a background thread, the regression takes as C++ tests, Swift interop in the lab, removal of the Swift fast lane.
**Out:** tempo/key (Apple Music Understanding stays in the lab; C++ versions are P05), fretboard and takes (F10), accuracy improvements (Q10, Q11), UI.

## Requirements

1. `core/listen/FastLane` processes mono float audio in hops and returns per-hop results identical (within float tolerance) to `fastlane_reference.py` on the regression takes: chord name and score, single note and cents, onsets.
2. All buffers are allocated in `prepare()`; `process()` does no allocation (testable with the real-time sentinel), even though it runs off the audio thread, so it can later run anywhere.
3. `ListenService`: owns a background thread, reads from a lock-free ring fed by the audio callback (the callback only copies samples), runs `FastLane`, publishes `ListenEvent`s (note-on with pitch/cents/confidence, chord-change with name/confidence, onset) on a lock-free queue for UI and takes.
4. Sample-rate independent (44.1 and 48 kHz tested).
5. Regression: the 6 takes in `regression.py` become C++ tests with the same expected outputs; the harness also runs the Q08 benchmark if present and prints the scores.
6. The lab app calls the C++ fast lane through Swift/C++ interop; Live and Songs behave as before (Todd checks on the phone); then `FastLane.swift` is removed.
7. Plugin/app: the engine (F07) can host `ListenService` as an optional module so the main app can show live chords later (no UI in this plan).

## Interfaces and files

Create: `core/listen/*` (FastLane, Chroma, ChordMatcher, Yin, OnsetDetector, PickingRules, ListenService, ListenEvent), `tests/core/listen/*`, a small C header or Swift-friendly C++ API for the lab.
Modify: lab Xcode project (link the core library, use the C++ API), `LiveListener.swift`; delete `FastLane.swift` at the end.

## Tasks

- [ ] 1. Make the Python reference runnable as a test oracle: dump per-hop results for each regression take to JSON fixtures.
- [ ] 2. Port module by module (chroma, matcher, YIN, onsets, picking rules), each with tests against the fixtures.
- [ ] 3. `ListenService` with ring buffer, thread and event queue; tests with fake audio.
- [ ] 4. Regression tests for the 6 takes; hook the Q08 benchmark if available.
- [ ] 5. Lab switches to C++ via interop; Todd checks Live and Songs on the phone; remove the Swift fast lane.
- [ ] 6. Full local CI.

## Acceptance criteria

- [ ] Per-hop outputs match the Python reference on all 6 takes (tolerances stated in the tests).
- [ ] No allocation in `process()` (sentinel test).
- [ ] Lab Live tab and Songs tab work on the phone with the C++ engine (Todd's check, noted in the PR).
- [ ] Benchmark scores (if Q08 is in) are no worse than the Swift version's.

## Manual checks (for Todd)

- Open GS Lab on the phone: strum Bm-G-D-A, pick Mary Had a Little Lamb; chords and notes behave as before.

## Risks and notes

- Swift's `vDSP` FFT and JUCE `dsp::FFT` differ in scaling and layout; normalise so templates match. Compare CPU per hop on the iPhone before and after (should be equal or better).

## Open questions

(none yet)
