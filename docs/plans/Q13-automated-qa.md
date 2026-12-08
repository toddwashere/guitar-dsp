# Q13 (with Q01–Q04, K02): Automated QA that runs without Todd

**Status:** Approved
**Roadmap item:** Q01 listening regression, Q02 DSP safety, Q03 real-time safety, Q04 file fuzzing, K02 licence ledger, Q13 app smoke and screen checks (new), Q14 QA report (new) · **Size:** L · **App:** Both
**Depends on:** per step (below); the first steps can start once F03 and F07a land · **Branch:** one per step: `Q13a-render-sweep`, `Q13b-rt-safety`, …

## Goal

Most bugs are caught by machines before Todd ever opens the app: every kit, rig and mode is played through automatically, the app and plugin are launched and driven by script, screens are rendered and checked, files are fuzzed, and each build gets a short QA report that says what passed, what looks wrong, and which bugs were filed. Todd's time goes to taste (does it sound and feel great?), not to finding crashes.

## Context

- Existing pieces: F07a golden renders; F03 `scripts/ci/local.sh`; Q08 benchmark; F11 format contract and its fuzz test; G08 block safety suite; L02 privacy-file test; Q06 manual checklists (what machines can't judge).
- Direction doc §9 (testing: few tests, high value); D39 (local CI only); D52 (deliver small pieces to local `main`).
- Machines can't judge tone or feel. They can measure: silence, clipping, clicks, loudness, NaN, latency, CPU, memory, crashes, hangs, layout overlaps, and detection accuracy against labels.

## Decisions already made (don't re-decide)

- D73 (Todd, 2026-12-07): automated QA comes before wide user feedback; Todd tests by hand after the core work lands, agents refine from his notes, and automated checks run on every build.
- Everything runs locally (D39). Slow suites run in a nightly-style `scripts/qa/full.sh` that Todd or Fabrica starts; the per-change gate keeps a fast subset.
- Testing tools that aren't shipped (for example Apple's `auval`, or an external plugin validator) may have any licence; nothing GPL is linked into the apps (D35).

## Scope

**In:** the checks below, their scripts, a QA report per build, and automatic bug cards for failures.
**Out:** judging tone (Todd's listening review), real-hardware checks (Q06), usage analytics (D61).

## Requirements (one lettered step each)

**Q13a. Render sweep (Q02).** Play fixed guitar recordings (single notes, chords, strums, silence, a loud clipped take) offline through **every bundled kit, every factory rig, every mode (Sing, Talk, Synth) and the looper**. For each, assert: silence in gives silence out after the tail; no NaN, Inf or denormals; peak below 0 dBFS after the limiter; integrated loudness within a target window; no clicks (largest sample-to-sample jump under a threshold outside note onsets); output present when it should play (a kit that goes silent fails); render time per block within the CPU budget. Results table per item. Fast subset in the gate; full sweep in `qa/full.sh`. Depends on F07a (G08 and G06 add their items as they land).

**Q13b. Real-time safety (Q03).** Build the tests with Clang's RealtimeSanitizer (`-fsanitize=realtime`) where the toolchain supports it, mark the audio callbacks `[[clang::nonblocking]]`, and fail on any allocation, lock or blocking call on the audio thread; plus an allocation-counting hook in tests as a fallback. Depends on F03 and F07b.

**Q13c. Listening regression (Q01).** The recorded regression takes and the Q08 quick benchmark run in the gate with their expected notes and chords; a drop beyond the noise band fails. Depends on F09 and Q08a.

**Q13d. File fuzzing and migration (Q04).** libFuzzer targets for `.gspeak` packs, rigs, takes and app state blobs (crashes, hangs, memory errors under ASan); a corpus of every old format version that must still load or migrate. Short runs in `qa/full.sh`, a seconds-long smoke in the gate. Depends on F11 (rigs from G08a, takes from F10).

**Q13e. Headless app smoke test (Q13).** A test build of the Mac standalone with a fake audio device (file in, null out) and a scripted control interface (debug-only) that: launches; switches through every mode, kit and rig; records, loops, overdubs, undoes and saves a take; opens settings and onboarding; quits. Runs for a fixed time (for example 10 minutes accelerated) and asserts: no crash or hang, memory growth bounded, CPU within budget, no dropouts reported. Plugin: `auval` on the AU and AUv3, and an external plugin validator at a strict level; state save/restore round-trip in a test host. iOS: simulator build launches and runs the same script for a shorter time. Depends on F07, G24b.

**Q13f. Screen checks (Q13).** Render every screen and sheet offscreen at iPhone sizes (SE, standard, Pro Max) and Mac plugin sizes, in light and dark where relevant, at default and largest text size. Automated checks: no component outside its parent, no overlapping controls, no clipped or truncated text, tap targets ≥ 44 pt, contrast AA for text. Save the images for the QA report. Depends on G24b/G24c.

**Q13g. Licence ledger (K02).** `assets/LICENCES.json` lists every bundled kit, sample, capture, IR, font and third-party code with source, licence, author and link; the gate fails if a bundled file isn't listed or a licence isn't on the allowed list (D34, D35). Depends on F05.

**Q13h. QA report and bug cards (Q14).** `scripts/qa/full.sh` runs all of the above and writes `docs/qa/reports/<version>-<build>.md`: pass/fail per area, before/after numbers (loudness, CPU, detection scores), screenshots of any failing screens, spectrogram images for any kit or rig that failed the sweep, and a short "what looks wrong" list. An agent reviews the report and opens a Fabrica card for each new failure with the evidence attached (no duplicates: one card per failure signature). Todd reads the report's summary, not the raw logs.

## Interfaces and files

Create: `tests/qa/` (sweep, fuzz targets, smoke script), `scripts/qa/full.sh`, `scripts/qa/report.py`, `docs/qa/reports/`, `assets/LICENCES.json`, a debug-only control interface in the app (compiled out of release builds).
Modify: `scripts/ci/local.sh` (fast subsets), CMake (sanitizer and fuzz targets), the plans that add kits, rigs and screens (they join the sweep and screen checks).

## Tasks

- [ ] Q13a render sweep. Deliver.
- [ ] Q13b real-time safety. Deliver.
- [ ] Q13c listening regression. Deliver.
- [ ] Q13d fuzzing and migration corpus. Deliver.
- [ ] Q13e headless app and plugin smoke test. Deliver.
- [ ] Q13f screen checks. Deliver.
- [ ] Q13g licence ledger. Deliver.
- [ ] Q13h QA report and bug cards. Deliver.

## Acceptance criteria

- [ ] Each step's checks fail on a deliberately broken case (a kit made silent, an allocation added to the callback, a corrupted file, an overlapping control, an unlisted asset) and pass on `main`.
- [ ] The per-change gate stays fast (each step adds at most about a minute); slow suites live in `qa/full.sh`.
- [ ] Debug control interface is absent from release builds (test).
- [ ] Second-agent review approves each step.

## Manual checks (for Todd)

1. Read the first QA report; tell us what's noise and what's useful, and we tune thresholds.

## Risks and notes

- Thresholds (loudness window, click size) need tuning on real kits; start loose, tighten as false alarms disappear.
- RealtimeSanitizer support depends on the Clang version on the Mac; the allocation hook covers the gap.

## Open questions

- None yet.
