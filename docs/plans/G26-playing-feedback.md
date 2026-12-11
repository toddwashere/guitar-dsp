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
| + | Keep the phone awake while the app is in front (Settings toggle, default on); background audio so a locked phone keeps playing | Built |
| + | Theremin squeal on tapped strings: pitch-following kits ignore pitch above E6 + a bend, and big jumps that don't hold 25 ms | Built |
| + | Drag the Talk waveform sideways to scroll it (tap still picks a word). The recorder waveform always shows the whole take, so it never needs to scroll | Built |
| + | Pluck-to-sound delay in the card's status line ("Listening · 11 ms"), amber above 25 ms. Device in + out latency (+ I/O buffers on iOS) | Built |
| + | Riff kits: each pluck plays the next note of the kit's riff, whatever you play. Built-in "Kalimba Riff" (original 16-note riff) | Built |
| + | Distortion when several kit notes ring: a limiter on the kit player's output (stacked notes peaked at 1.86x full scale) | Built |
| + | iPhone: the pinned recorder/sliders stepped over the kit editor and other overlays; they now step aside while one is open | Built |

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

## Ticket: pro riff speak kits (Todd, 2026-12-10, revisit soon)

Pre-built speak kits whose riff is a real, advanced guitar recording, not single sampled notes.
Any pluck plays the next phrase of the recorded riff, in time with how you play.

- **Needs from Todd:** record the riffs raw (DI, dry, 48 kHz), one take per riff, plus a click/tempo note.
- **Build:** slice each take at its note onsets (the Edit slices tool already does this for voices); each slice
  becomes a riff step. The engine part exists: `KeyedPlayer::Map::riff` steps through notes. It needs to step
  through *slices of one recording* instead, and keep the phrasing (slides, bends, vibrato) inside each slice.
- **UI:** show the riff's position (`KeyedPlayer::riffStep()`) and a restart (`restartRiff()`), e.g. on the card.
- **Content:** only riffs Todd writes or records himself, or clearly licensed ones.

## Ideas: sound kits for famous songs (2026-12-10)

Todd asked which timbres suit which well-known songs. The guitar plays the notes, and the kit supplies the instrument's flavour.
The full list with sources is in the session notes. Candidates to build first:

- **NES-style pulse lead** (12.5 / 25 / 50% pulse, no filter, fast attack) for 1980s console game themes. It can be synthesised in-house, so licensing is clean.
- Music box / celesta, harpsichord, 1980s brass synth, theremin (have), pizzicato strings, steel drum, church organ, sitar, banjo, accordion, choir "aah" (have, as voice).

### Built (2026-12-10 / 12-11)

All built and checked (pitch within a few cents, clean loop seams, `kit_check` ok); Todd still has to listen.

- Synthesised (`scripts/starter_kits/song_kits.py`): 1-Up Pulse (renamed from 8-Bit Pulse), Korobeiniki Pocket Pulse,
  Toccata Pipe Organ, Bach Harpsichord, Mountain King Pizzicato, Steel Drum, Sitar, Banjo, Accordion, Calliope,
  Synth Brass '84, Cozy Felt Piano, Spooky Analog Arp, Polysynth Lead '85, Western Whistle (an octave above the guitar).
- Sampled from CC0 VSCO 2 CE / VCSL (`scripts/starter_kits/sampled_kits.py`): Mountain King Bassoon, Heroic French
  Horn, Shark Cellos, Bumblebee Solo Violin (an octave up), Ragtime Honky-Tonk Piano, Ocarina (an octave up),
  Sneaky Tenor Sax, FM Piano '89.
- Known limits: the horn's recordings stop at C4 and the ocarina's start at A4, so notes far outside those are
  stretched samples; the sax is a straight (non-vibrato) recording and may sound stiff note by note.
- Naming rule: public-domain titles are fine; no trademarks (game, film or band names).

## Batch 5: beta essentials (Todd, 2026-12-11)

Agreed with Todd; in this order:

1. **Mac mic permission without a hang.** Dev builds are ad-hoc signed, so every rebuild looks like a new app to macOS
   and the microphone prompt comes back; the audio device start blocks the window until it's answered. Fix: sign Mac
   dev builds with the team's Apple Development identity (macOS then remembers the answer), and open the window
   first, ask for the mic asynchronously, and open the input only once it's granted. Update the stale permission text
   ("conversational-AI feature") to say it listens to the guitar.
2. **Favourites become a heart; the star becomes a 1–5 rating** with a private note per kit (ratings phase 1, local).
   **Export** as one file through the share sheet (Messages, Mail, AirDrop), so remote testers can send it back; on
   the Mac, Save. Phase 2 (Todd's grades order a "Start here" section) follows; phase 3 (sent ratings) after the
   external beta.
3. **Remove the "(test)" trigger entries** once Todd picks the trigger level.
4. **A preview clip and a one-line hint for every kit.** Render a short phrase through each kit offline and ship it
   in the .gspeak (the ▶ in the Sounds list already plays previews); add a "Try:" line (a few fret numbers).
5. **G12a vowel talk box**, then **G12b mic talk box** (both, per the G12 plan).
6. **G25b onboarding, cut to the bone:** at most three short cards (headphones in, plug in, pluck), no extra text.
7. **Share a recording** from the recorder dock (same share sheet as kits).

Still open, not in this batch: B03 (rename to Guitar Speech, Fabrica card gds-008) is not done; G25a is done,
G25b is item 6.

### Batch 5 progress (2026-12-11)

- Done: Mac mic permission (wait window, async ask, stable signing option), hearts + ratings phase 1 with export,
  a preview clip and "Try:" frets in all 41 bundled kits (`scripts/starter_kits/kit_previews.py`; re-run it after
  any kit generator). Preview phrases are original or public domain: no copyrighted themes, even for kits named
  after a genre.
- Todd picked −44 dB (2026-12-11) but wants the "(test)" entries kept for now; the default is unchanged.
