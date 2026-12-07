# R05, R06, R07: Guitar Live Notes model: operating point, saved-take transcription, live hybrid

**Status:** R05 Approved · R06 Approved (build after G07 and F10) · R07 Held (decide after Q10's final report)
**Roadmap item:** R05, R06, R07 · **Size:** S + L + M · **App:** Both
**Depends on:** gln-002 (phase-one branch landed on guitar-live-notes `main`), Q08a; R06b also G07d and F10 · **Branch:** in `~/GIT/guitar-live-notes`: `R05-operating-point`, `R06a-offline-transcription`; in guitar-dsp: `R06b-take-transcription`

## Goal

Get real value from the Guitar Live Notes model where it can win: pick its best settings (R05), and use it after you stop recording to turn a saved take into a draft of the notes and tab (R06), where it can look at longer stretches of audio than it can live. Keep the live model-assisted pitch idea (R07) on hold until we know whether the simpler detector reaches its targets.

## Context

- Repo `~/GIT/guitar-live-notes` (MIT, Todd's): streaming Conv1D + GRU, RTNeural export (`exports/`), `src/glnotes/evaluate.py` calibrates the onset threshold on validation (`choose_threshold`, precision-first option), CLI `glnotes` with `--threshold` override, reports in `reports/` (RESULTS, PITCH_RANKER, ELECTRIC_TRANSFER), datasets GuitarSet and Guitar-TECHS (CC BY 4.0), `INTEGRATION.md` for guitar-dsp.
- Its best is about 45% note F1 on held-out GuitarSet; the 24 ms window is too short to separate low notes; the packaged default threshold isn't the best operating point (D51).
- Fabrica: gln-002 lands the phase-one branch with its Python test gate; gln-003 checks preview parity in guitar-dsp.
- D49: draft tab ≥ 85% of notes.

## Decisions already made (don't re-decide)

- D51: the model is not used live for now; it is aimed at saved takes first.
- D57 (Todd, 2026-12-07): do R05 now; plan R06 now and build its app part after the looper (G07) and takes (F10); hold R07.
- Benchmark scoring stays shared with Q08 (mir_eval, 50 ms onset tolerance).

## Scope

**In:** R05 threshold and decision-parameter sweep with a written choice per use (offline draft vs live preview); R06a an offline transcription pipeline in the model repo (longer lookahead, note merging, minimum durations, optional pitch-ranker correction) with scores; R06b running it on a saved take in the app on a background service and writing notes into the take for a draft tab.
**Out:** retraining with longer windows (R08) and more data (R09) unless R06a shows the pipeline alone can't get close; live use (R07); polyphonic live notes (Q12).

## Requirements

1. **R05:** sweep the onset threshold, re-arm ratio and minimum gap on the validation split; report precision/recall/F1 curves on held-out test per subset; record two operating points in the model manifest: `offline_draft` (best F1) and `live_preview` (precision-first). Update `MODEL_CARD.md` and `reports/RESULTS.md`.
2. **R06a:** an offline mode that processes a whole take non-causally (it may look ahead several hundred ms), merges fragmented notes, drops notes shorter than a minimum, and optionally corrects pitch with the pitch ranker; scored on held-out GuitarSet and the lab takes; report against the 85% draft-tab target and the gap.
3. If R06a is below 70% note F1, write a short recommendation for R08 (longer-window features or a non-causal model) with expected gains, and stop there; don't start training without Todd's go-ahead.
4. **R06b (after G07d, F10):** in guitar-dsp, a background `TranscribeService` runs the exported model (RTNeural, already a dependency path in `INTEGRATION.md`) on a saved take's dry guitar, writes note events into the take (F10 format) with confidence, and F10's fretboard code turns them into a draft tab. Never runs on the audio thread; can be cancelled; shows progress.
5. **R07 (held):** no work. Revisit when Q10's final report says whether the signal-processing detector meets the D49 single-note target.

## Interfaces and files

guitar-live-notes: `src/glnotes/evaluate.py` (sweep), a new `src/glnotes/offline.py`, manifest fields `operating_points`, reports, tests.
guitar-dsp: `core/listen/transcribe/` (`TranscribeService`), take format note events (F10), tests with a short labelled take.

## Tasks

- [ ] R05 (gln repo): sweep, curves, two operating points, model card and results update. Deliver.
- [ ] R06a (gln repo): offline pipeline, scores, recommendation. Deliver.
- [ ] R06b (guitar-dsp, after G07d and F10): `TranscribeService`, take note events, draft tab; tests. Deliver.

## Acceptance criteria

- [ ] R05: curves and operating points committed; held-out numbers reported, chosen on validation only; Python test gate passes.
- [ ] R06a: held-out scores reported with the gap to 85%; recommendation written if below 70%.
- [ ] R06b: a labelled test take produces note events within the R06a score; no audio-thread work; local gate passes.
- [ ] Second-agent review approves each step.

## Manual checks (for Todd)

1. After R06b: record a short single-note riff and a fingerpicked pattern, save, and open the draft tab. How close is it? Note the worst mistakes.

## Risks and notes

- Offline accuracy may still fall short of 85%; the draft tab is labelled "draft" and editable (D03) either way.

## Open questions

- None yet.
