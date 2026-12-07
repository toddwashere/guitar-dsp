# G08, G09, G10: Rig engine, effect blocks, rig editor and NAM

**Status:** Approved
**Roadmap item:** G08 (rig engine and blocks), G09 (rig editor UI), G10 (NAM amp and drive block) · **Size:** L · **App:** Guitar Speech
**Depends on:** F07 (engine modules; at least F07b), F11 (`.gspeak` contract), G24c (native-feel kit, for G09 only) · **Branch:** `G08a-rig-format-and-blocks`, then one branch per step below

## Goal

Guitar Speech has a real effects rig: a chain of polished blocks (gate, compressor, EQ, drive, amp, cabinet, wah, octave, tremolo, chorus, phaser, delay, reverb) saved as small data-only `.gspeak` rig files, with about 8 great-sounding starter rigs, a simple editor to add, reorder, bypass and tweak blocks, and NAM amp captures and cabinet IRs that users can also load themselves. This is the base for the one-person band and for the talk box (G12).

## Context

- **What exists:** the scene "Carousel" chain (`src/audio/Carousel*`, `src/scenes/Scene.h` `CarouselConfig`): waveshaper, bit crusher, a filter with static, envelope or LFO modulation (an auto-wah in all but name), chorus, reverb, pitch shift (`PitchShifter`), harmonizer, comb, formant. It is built for the speaking scenes, not as a general rig. Reuse its DSP code where it's good; don't change how scenes sound.
- `KeyedPlayer` shows the house pattern for real-time safety: maps swapped by pointer, freed on the message thread.
- F07 defines `engine/Module.h`, `ProcessContext`, `EngineConfig`. The rig is one module.
- F11 reserves `kind: "rig"` and `kind: "scene"` in `.gspeak`; this plan specifies `rig`.
- Direction doc §3 (effects and tone), D35 (tone sources, no GPL).
- NAM: NeuralAmpModelerCore (MIT; uses Eigen, MPL-2.0, fine for closed apps with the licence notice).

## Decisions already made (don't re-decide)

- D35: drive and amp tone from NAM captures we own or commission; time-based effects as classic DSP; IRs for cabinets; no GPL.
- D53 (Todd, 2026-12-07): the first block set includes **wah, octave and tremolo** alongside the list below.
- Rigs are **data only** (`kind: "rig"`): block types are built into the app and versioned; a rig file only names blocks and parameter values (plus any `.nam`/IR files it carries).
- **Users may load their own `.nam` and IR files** in the first version (same code path as ours); a rig that uses them carries the files inside its `.gspeak`.
- Until Todd's own captures exist (R01, K04), starter rigs use the classic DSP drive and licence-clean IRs.
- Scenes keep their Carousel chain; moving scenes onto rigs is a later item, not this plan.

## Scope

**In:** rig format and schema; block interface; the blocks listed in Requirements; the rig module in the engine; parameter smoothing and MIDI/expression mapping for one or more parameters; NAM block; IR cabinet block; rig editor UI (G09); about 8 factory rigs; tests and CPU budgets.
**Out:** parallel paths beyond one optional split (later), modulation matrix (later), scenes on rigs, preset sharing online (no backend, D31), 20 polished defaults and the side-by-side with Helix/BIAS (G11), recording our own captures (R01/K04).

## Requirements

1. **Rig file:** `.gspeak` zip with manifest `{"kind":"rig","formatVersion":1,"rig":{...}}`: `name`, `description`, `tags`, `credits`, `input` (`"guitar"` default, or `"all"` to run on the whole mix), `blocks` (ordered list of `{id, type, typeVersion, bypass, params:{paramId: value}, files:{...}}`), optional `controls` (expression/MIDI mappings). JSON Schema added beside F11's schemas; round-trip and hostile-file tests like F11.
2. **Block interface** (`core/rig/Block.h`): `prepare(sampleRate, maxBlock, channels)`, `reset()`, `process(ProcessContext&)` with no allocation or locks, `latencySamples()`, `tailSeconds()`, and a static parameter list (`ParamSpec`: id, name, unit, min, max, default, skew, step, display format). Parameter changes arrive lock-free and are smoothed (no zipper noise).
3. **Unknown or newer blocks** in a rig file load as bypassed placeholders with a visible note; parameters missing from a file take defaults; unknown parameters are kept on save.
4. **Blocks, first set:**
   - Gate (threshold, release); Compressor (threshold, ratio, attack, release, makeup, mix); EQ (low, mid with frequency, high, level); Level/Volume.
   - Drive (classic DSP: gain, tone, level, character soft/hard/asymmetric; 2x oversampling).
   - Amp (NAM, G10) and Cabinet (IR, G10).
   - **Wah:** a swept resonant band-pass (about 350 Hz to 2.2 kHz) with position, resonance and mode: manual (position from an on-screen pedal or an expression pedal) or auto (position follows your picking, envelope follower with sensitivity, attack, release). Reuse the Carousel filter code.
   - **Octave:** octave down (single notes, via the existing `PitchShifter`), octave up (full-wave rectifier style), with levels for down, up and dry. Single notes track best; say so in the block's help line.
   - **Tremolo:** rate (Hz or tempo sync), depth, shape (sine, triangle, square).
   - Chorus, Phaser, Delay (time or tempo sync, feedback, tone, mix, digital/tape character), Reverb (room, hall, plate; size, decay, tone, mix).
5. **Rig module:** one rig is active; switching rigs is click-free (short crossfade, new rig prepared off the audio thread). Reported latency equals the sum of block latencies.
6. **Controls:** a mapping from a MIDI CC (expression pedal) or an on-screen control to any parameter, with range and curve; the wah position is the first use.
7. **NAM block (G10):** loads standard and smaller (lite/feather) NAM models on a background thread; input calibration uses the model's recorded input level where present; output normalised to a common loudness. Per-device CPU budget: if a model is too heavy for the device (measured at load), say so and suggest a lighter one instead of glitching.
8. **Cabinet block (G10):** IR convolution (JUCE `dsp::Convolution`), IRs up to 500 ms, resampled to the engine rate, loaded off the audio thread; a few licence-clean IRs ship (CC0/CC-BY or our own, recorded in the licence ledger); if none pass the licence check, ship a speaker-simulation EQ block until K05.
9. **Rig editor (G09):** list of blocks with on/off switches, drag to reorder, add and remove; tap a block for its parameters (native-feel controls, G24c); save, save as, rename, delete; factory rigs are read-only (duplicate to edit); import and share `.gspeak` rigs through the system file picker and share sheet; import `.nam` and IR files. Works in the compact (plugin) and full (standalone) layouts.
10. **Factory rigs (about 8):** Clean Sparkle, Edge of Breakup, Classic Crunch, Lead Drive, Funk Wah (auto-wah), Surf Tremolo, Ambient Wash (delay + reverb), Octave Fuzz. Levels matched within 1 dB loudness of each other.
11. **Safety for every block and factory rig:** silence in gives silence out (after the tail); no NaN, Inf or denormals; output bounded; reported latency correct; bypass is click-free.
12. **CPU:** each factory rig under 15% of one core on the reference Mac at 48 kHz/128 samples; measured on Todd's iPhone by hand (Manual checks), and the numbers recorded in the plan.

## Interfaces and files

Create: `core/rig/` (`Block.h`, `ParamSpec.h`, `Rig.h/.cpp`, `RigModule.h/.cpp`, `RigFile.h/.cpp`, `blocks/*.h/.cpp`), `core/formats/gspeak/schemas/rig.schema.json`, `assets/rigs/factory/*.gspeak`, `assets/irs/` (with licence notes), `external/NeuralAmpModelerCore` (git submodule, pinned), `ui/juce/rig/` (editor), `tests/rig/...`, golden renders under `tests/golden/renders/rigs/`.
Modify: engine module list (F07), CMake, the licence ledger file, `docs/plans/README.md`.

## Tasks

- [ ] G08a. Rig format and schema, `Block`/`ParamSpec`, `Rig` and `RigModule` with click-free switching; blocks Gate, Compressor, EQ, Level, Drive; block safety test suite that every later block joins; one golden render per block. Deliver.
- [ ] G08b. Wah (manual and auto), Octave, Tremolo, Chorus, Phaser, Delay, Reverb; controls mapping (MIDI CC and on-screen) with the wah as first use; tests and renders. Deliver.
- [ ] G10a. Cabinet IR block; IR licence check and ledger entries; speaker-sim fallback if needed. Deliver.
- [ ] G10b. NAM submodule and Amp block; background loading; calibration; per-device CPU check; tests with a small MIT-licensed test model. Deliver.
- [ ] G09. Rig editor UI on the native-feel kit; import/share rigs, `.nam` and IRs. Deliver.
- [ ] G08c. Factory rigs, loudness matching, CPU benchmark per rig; ask Todd for the listening check before marking Done.

## Acceptance criteria

- [ ] Rig files round-trip; unknown blocks/params survive a save; hostile files are rejected without a crash (fuzz test).
- [ ] Every block passes the safety suite (Requirement 11) and has a golden render.
- [ ] Switching rigs and toggling bypass are click-free (test measures the largest sample jump at the switch).
- [ ] No allocation or locks on the audio thread (real-time sentinel).
- [ ] CPU numbers per factory rig recorded; under budget on the Mac.
- [ ] NAM and IR files load off the audio thread; a too-heavy model gives a message, not glitches.
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Play each factory rig with your guitar on the Mac and the iPhone; note any that sound bad. Sound changes need your OK (listening review gate).
2. Wah: try manual mode with an on-screen pedal and with an expression pedal if you have one; try auto mode on funk strumming.
3. Octave: single notes and chords (chords will warble; that's expected).
4. Load a `.nam` file from TONE3000 and an IR you own; save a rig with them and reopen it.
5. Watch for crackles while switching rigs during playing; note CPU on the iPhone (Settings > Advanced shows it).

## Risks and notes

- NAM CPU on older iPhones: standard models may be too heavy; the lighter models and the budget check cover it.
- Octave down on chords is inherently rough with a single-voice shifter; good polyphonic octave is later work if wanted.
- Getting tone "excellent" is listening work (G11); this plan aims for good and safe.

## Open questions

- None yet.
