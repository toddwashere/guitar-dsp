# F07: Split the processor into engine modules

**Status:** Ready
**Roadmap item:** F07 · **Size:** L (several PRs) · **App:** Infra (both apps later)
**Depends on:** F06 · **Branches:** `F07a-golden-renders`, `F07b-engine-skeleton`, `F07c-...` (one per step below)

## Goal

Replace the 2,391-line `PluginProcessor` and the fixed `AudioGraph` with a small engine that runs a list of feature modules, so any app or platform can pick the features it needs, while the sound stays exactly the same.

## Context

- `core/audio/AudioGraph.h` (after F06): one class owning every player (input stage, vocoder, TTS clip and stepped players, clip bank, sung direct path, pitch-tracked carrier, guitar synth, kit player, RAVE, carousel, mixer, limiter) and their fixed order.
- `apps/guitar-speech/plugin/PluginProcessor.*` also owns non-audio services: TTS sources and prewarmers (prebaked, Apple, Piper), phoneme extractor, per-word synth, Whisper, ConversationEngine, preferences, MIDI router, host-MIDI poller, assets poller, silence watchdog, parameter sync.
- Existing tests: `tests/` unit/integration/golden (`tests/golden/v1_speech`), `test_realtime_sentinel.cpp`.
- D27 (shared by default), D29 (portable core), D45 (golden renders first), AGENTS.md §6 (real-time rules).

## Decisions already made (don't re-decide)

- Golden renders land first, in their own PR, before any refactor (D45).
- Behaviour on the audio thread must not change: renders match within tolerance.
- Module interfaces use plain C++ types (no JUCE GUI, Apple or Swift types). `juce_audio_basics`/`juce_dsp` types are allowed inside modules.
- Per-app switches (F15) are not part of this; the engine just takes a list of modules.

## Scope

**In:** golden render tests; `Engine` with a module interface; moving each feature out of `AudioGraph`/`PluginProcessor` into a module; a services layer for background work; a thin `PluginProcessor`.
**Out:** UI changes (`SimpleView` split is G24), new features, platform interfaces (F08), changing DSP algorithms.

## Requirements

1. **Golden renders (F07a):** fixed input WAVs (a picked line, strummed chords, a sung phrase; small, in LFS) rendered through the current code for: each Sing, Talk and Synth mode default, 3 kits (one drum, one sustained, one plucked), and the scene presets most used. Stored outputs plus a test that re-renders and compares (sample-accurate where deterministic; otherwise spectral and level tolerance stated in the test). Rendering is offline (no audio device) and deterministic (fixed seeds, no wall-clock time).
2. **Module interface:** `prepare(sampleRate, maxBlock)`, `reset()`, `process(ProcessContext&)` on the audio thread; parameters and commands arrive through lock-free queues; each module declares its inputs/outputs (guitar in, voice in, MIDI/note events, audio out bus).
3. **Engine:** owns modules in a defined order, the input stage, mixer and limiter; built from an `EngineConfig` listing which modules exist; exposes a control-thread API (`setParameter`, `sendCommand`, `loadKit`, `loadPack`, `say(text)`, ...) that never blocks the audio thread.
4. **Modules** (names indicative): Input (input stage, onsets, pitch), Voice (vocoder, TTS clip and stepped players, sung direct, clip bank, pitch-tracked carrier), Kits (kit player and kit loading off the audio thread), Synth (guitar synth, carousel), RAVE (optional), Capture (recording), Output (mixer, limiter, NaN guard), Control (scenes, MIDI routing).
5. **Services** (background threads, not modules): TTS sources and prewarmers, phoneme extraction, AI conversation, speech-to-text, asset polling, preferences. They feed modules through the existing lock-free queues.
6. `PluginProcessor` becomes a thin JUCE adapter: host parameters, state save/restore (same state format, so saved Logic sessions and presets still load), MIDI from the host, editor creation, calling `Engine::process`. Target under ~400 lines.
7. Every step keeps golden renders, all tests and the real-time sentinel test passing.

## Interfaces and files

Create: `engine/Engine.h/.cpp`, `engine/Module.h`, `engine/ProcessContext.h`, `engine/EngineConfig.h`, `core/<feature>/...Module.h/.cpp`, `services/` (or `core/services/`), `tests/golden/renders/...`, `tests/engine/...`.
Modify: `apps/guitar-speech/plugin/PluginProcessor.*`, `core/audio/AudioGraph.*` (shrinks, then is removed), `PluginEditor`/panels only where they call into the processor (keep their behaviour).

## Tasks

- [ ] F07a. Golden renders and their test; merge alone.
- [ ] F07b. `Engine`, `Module`, `ProcessContext`, `EngineConfig`; wrap the existing `AudioGraph` as a single module so nothing moves yet; `PluginProcessor` calls the engine. Renders match.
- [ ] F07c. Move Output and Input out into modules.
- [ ] F07d. Move Voice.
- [ ] F07e. Move Kits and Synth (and RAVE).
- [ ] F07f. Move Capture and Control (scenes, MIDI).
- [ ] F07g. Move background work into services; shrink `PluginProcessor`; delete the empty `AudioGraph`.
- [ ] Each step: full local CI, golden renders, real-time sentinel; one PR each.

## Acceptance criteria

- [ ] Golden renders match at every step (diffs, if any, explained and approved by a listening check before merge).
- [ ] `PluginProcessor` under ~400 lines; `AudioGraph` gone; each module has its own tests or is covered by renders.
- [ ] A saved Logic session and a saved Mac preset from before F07 load and sound the same after.
- [ ] No allocation or locks added on the audio thread (sentinel test passes; reviewer checks).

## Manual checks (for Todd)

- After F07g: play through Sing, Talk, Synth and three kits on the Mac and the iPhone; compare with your memory of before. Any difference is a bug.

## Risks and notes

- Hidden coupling (panels reaching into the processor's internals) will surface; route it through the engine's control API rather than exposing modules.
- Keep each PR small enough to review in one sitting.

## Open questions

(none yet)
