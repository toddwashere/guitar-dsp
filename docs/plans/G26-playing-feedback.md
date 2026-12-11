# G26: Playing feedback (Todd's 2026-12-10 list)

**Status:** In progress (built in today's `src/` layout, like G25a)
**Roadmap item:** G26 · **Size:** M · **App:** Guitar Speech
**Depends on:** G25a (the safety banner it moves) · **Branch:** `G26-playing-feedback`

## Goal

Todd played the iPhone and Mac builds and listed what got in the way. This plan covers that list:

- Banners stop covering controls.
- Browsing sounds is quick: next/previous, plus colours and icons per family.
- Mute is one tap.
- Every sound triggers from the same playing.
- Sensitivity shows what the guitar is doing.
- The recorder is always at hand, with a demo riff so any sound can be heard without a guitar.
- Tapping a word on the Talk waveform makes the next pluck start there.

## Steps and status

| # | What | Status |
|---|---|---|
| 0 | Safety banners sit in the page flow (push content down, scroll with it) instead of covering controls | Done (39f2ef9) |
| 3 | Speaker button: tap = mute/unmute (or override the safety mute); hold or right-click = volume. Bypass pill relabelled **Dry** | Done (24e8305) |
| 1 | ‹ › beside the sound name, and swipe on the card: next/previous sound in the same family, wrapping; sounds only, not the Type it / Ask the AI rows | Done (85a939d, af1b3f4) |
| 6, 7 | Sensitivity slider: live input meter (dBFS, same scale as the handle) with a peak tick; a trigger light that flashes solid on a pluck the players took and faint on a near miss (within 6 dB under) | Done (cf2a605) |
| 2 | Families: Instruments (teal, note), Voices (orange, speech bubble), Effects (purple, sparkle) on tiles, list badges, section headers; filter chips All · ★ · Instruments · Voices · Effects · Mine | Built |
| 5 | Consistent triggering (see below) | Built |
| 4 | Recorder always at hand: iPhone pins recorder + Sensitivity to the screen bottom; a bundled demo riff loads when nothing is recorded | Built (demo riff is a placeholder) |
| + | Tap a word on the Talk waveform (Type it / Ask the AI): the next pluck plays from that word | Built |

## Triggering: what was wrong and what changed

The guitar synth and the voices decided "a note started" differently:

- **Guitar synth.** It follows the level continuously, with a gate at −50 dBFS that sits within 26 dB of the recent peak. It ignores the Sensitivity slider.
- **Voices, kits and Talk words.** They use `OnsetDetector`, which fires above the Sensitivity level (default −32 dBFS, 18 dB less sensitive). It then re-arms only after the level falls 8 dB below that. A ringing string often never falls that far, so quick re-plucks were missed.
- **Input noise gate.** It is off (−120 dB). It was not the cause.

What changed:

1. **Re-pluck on a ringing string.**
   - The detector also re-arms once the level falls to half the pluck's peak.
   - It then fires only on a real rise of at least 6 dB above the lowest level since it re-armed.
   - The old hysteresis still works the same way. All earlier detector tests pass.
2. **Adaptive trigger, opt-in.** Settings › Advanced › "Auto trigger".
   - Plucks also count when they are within 20 dB of your recent loudest (about 3 s memory).
   - It never goes below −54 dBFS, so hiss can't trigger it.
   - Default off until Todd has tried it live.
3. **Test kits.** "Mighty Man −32/−38/−44/−50 dB (test)" in Sounds: the same voice, with only the trigger level changed in 6 dB steps.
   - Pick the one that feels like the synth.
   - Then either set that level as the default, or turn on Auto trigger and delete the test kits. The block is marked "Trigger test" in `SimpleView::soundEntries_`.

## For Todd

- Replace `assets/demo/riff/guitar.wav` with a real DI riff. `assets/demo/README.md` has the spec.
- Try the four test kits and the Auto trigger toggle with the guitar, then pick a default.
- Hand-test on the phone: the pinned dock, swipe between sounds, tap-to-mute, and tap a word to start from it.

## Not done / later

- The Classic (full plugin) view still shows the safety banner as an overlay.
- The Mac window has a fixed height, so a visible banner takes its height from the middle panel. Fine at the default size, but tight on a very short window.
- Next/previous follows the current sound's family. It does not also follow the Sounds list's chip.
