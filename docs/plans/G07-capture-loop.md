# G07: Capture and loop: a real looper

**Status:** Approved
**Roadmap item:** G07 · **Size:** L · **App:** Both (looper UI in Guitar Speech first)
**Depends on:** F07f (Capture module), F10 (take format) preferred for saving; G15 later adds set mode · **Branch:** `G07a-looper-core`, then `G07b`…

## Goal

You can build a song by yourself: record a loop with a free length, play over it, stack overdubs, undo the last one, and save the result as a take (with the dry guitar kept), all hands-free from a foot pedal if you have one.

## Context

- **What exists:** the Capture bar (`src/app/CaptureBar.*`, design doc D23.3) records a take that keeps the dry guitar and the sound as heard, waits for the first note, has a metronome with a one-bar count-in that keeps takes to whole bars, can loop the take's playback (`captureSetLoop`), plays back "as recorded", "through current sound" or "raw guitar", and exports. It's a recorder with loop playback, not a layered looper.
- MIDI input exists (`src/midi/`). Round-trip latency is reported by the audio device; real measurement (G02) is deferred.
- F07f moves capture into a module; F10 defines `core/takes` and the take format.

## Decisions already made (don't re-decide)

- D55 (2026-12-07): **free-length first**: the first recording sets the loop length; optional tempo lock (with the metronome on, the loop rounds to whole bars, as takes do today).
- D55: **the looper is a shared engine module; its UI ships in the standalone app first.** Inside a host (plugin role) it is off for now; turning it on in the plugin later is a separate item (host transport sync, saving audio in sessions, offline bounce).
- Every layer keeps its dry guitar as well as the sound you heard (so a take can be played through another kit or rig later).

## Scope

**In:** looper states and layers; overdub, undo/redo, clear, per-layer mute; loop seam; latency compensation; one-button and two-button pedal control (MIDI notes/CC, including Bluetooth MIDI pedals); saving the loop as a take; the looper UI in the Capture bar.
**Out:** looper in the plugin role; multiple independent loop tracks; reverse/half-speed; syncing to Ableton Link or host tempo; drums that follow you (G16); social clip export (G20).

## Requirements

1. **States:** Empty → Recording (starts on your first note, or after the count-in when tempo-locked) → Playing → Overdubbing ↔ Playing; Stop; Clear. Ending the first recording sets the loop length (free) or rounds to whole bars (tempo lock).
2. **Layers:** up to 16 overdub layers, each stored as dry and heard audio; undo removes the last layer, redo restores it; each layer can be muted; maximum first-loop length 3 minutes at 48 kHz (memory preallocated at start-up or on entering looper mode, never on the audio thread).
3. **Seam:** the loop boundary has a short crossfade (about 5–10 ms) so it never clicks; overdubs that run across the boundary wrap correctly.
4. **Latency compensation:** overdubs are shifted by the device's reported round-trip latency plus a user offset (Settings > Advanced, default 0) so they line up with what you heard.
5. **Hands-free:** one-button pedal cycle (tap: record → play → overdub → play; double tap: undo; hold: clear), and a two-button mode (record/overdub, stop/undo). Mappable to MIDI notes or CCs; Bluetooth MIDI pedals work on iPhone and Mac.
6. **Save as take:** saving writes a take (F10 format: mixed heard audio, each layer's dry and heard audio, loop length, tempo if locked, the kit or rig used); chords, key and tempo are tagged by the listen service after saving when F09/F10 are available.
7. **Playing over it:** while the loop plays you can switch kits and rigs freely; the loop keeps playing as recorded.
8. **UI:** the Capture bar gains the looper controls (record/overdub, undo, layer count, clear), large enough for a quick tap while playing (44 pt minimum), with the Talking Pick's Recording and Saved states.

## Interfaces and files

Create: `core/looper/` (`Looper.h/.cpp`, `LooperModule.h/.cpp`, `LoopLayer.h`), `tests/looper/`, pedal mapping in `core/control/` (or where F07f puts control).
Modify: `CaptureBar` (looper controls), the Capture module, Settings (pedal mapping, latency offset), take saving (F10).

## Tasks

- [ ] G07a. Looper core in `core/looper`: states, layers, undo/redo, seam, preallocation; deterministic offline tests (feed audio, script button presses, compare output). Deliver.
- [ ] G07b. Latency compensation and the Capture bar looper UI (standalone role only). Deliver.
- [ ] G07c. Pedal control: one- and two-button modes, MIDI learn, Bluetooth MIDI check. Deliver.
- [ ] G07d. Save as take (F10 format) and tagging after save. Deliver.

## Acceptance criteria

- [ ] Scripted tests: first-loop length correct (free and tempo-locked), overdub alignment within 1 ms after compensation, undo/redo restore exact audio, no click at the seam (largest sample jump under a set threshold).
- [ ] No allocation or locks on the audio thread in any looper state (sentinel test).
- [ ] Saved take reopens with every layer's dry and heard audio.
- [ ] Looper UI hidden in the plugin role.
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. On the iPhone with headphones or an interface: record a 4-bar chord loop, overdub a bass line on a kit, then a lead; undo the lead; save.
2. With a MIDI or Bluetooth pedal: do the same hands-free.
3. Listen at the loop point for clicks or timing drift over a few minutes.
4. Check that overdubs line up with the first loop; if not, note the offset you needed.

## Risks and notes

- Reported device latency can be wrong (especially Bluetooth); the user offset covers it until G02.
- Memory: 16 layers × dry + heard × 3 min is large; preallocate on entering looper mode and free on leaving.

## Open questions

- None yet.
