# G12: Digital talk box

**Status:** Approved
**Roadmap item:** G12 · **Size:** M · **App:** Guitar Speech
**Depends on:** G08a (rig blocks and controls) for G12a; G25 (feedback safety) for G12b · **Branch:** `G12a-vowel-talk-box`, then `G12b-mic-talk-box`

## Goal

Your guitar "talks" like a real talk box: first by shaping vowels with a touch pad or expression pedal (works with just a guitar plugged in), then by your own mouth through a mic, shaping the guitar in real time.

## Context

- **What exists:** `Formant` with a continuous vowel position (EE–EH–AH–OH–OO) and static, LFO and envelope modes (`CarouselConfig` formant fields); `ChannelVocoder` (`IVocoder`), used by the typed-words Talk scenes (scene 7 "talkbox", design doc) with text-to-speech as the modulator; `PitchTrackedCarrier`.
- Talk mode with typed words stays as it is; this plan adds two live-voice ways.
- The 2-input case needs guitar on one input and a mic on another: Todd's Scarlett 18i20 on the Mac first; a 2-input interface on iPhone later.

## Decisions already made (don't re-decide)

- D56 (Todd, 2026-12-07): **easiest and iterative first**: G12a vowel talk box (no mic), then G12b real mouth with a mic.
- D47/G25 feedback rule applies, extended: whenever a mic is a live input and output is the built-in speaker, mute and show Headphones First.

## Scope

**In:** G12a vowel talk-box block (rig block) with touch-pad and expression-pedal control and an auto mode; G12b mic-driven vocoder talk box with input channel selection.
**Out:** pitch-correcting the voice, harmonies, AI voice changes, using an iPhone's built-in mic with a guitar on the same port.

## Requirements

1. **G12a Vowel talk box block:** guitar → formant filter whose vowel position and openness come from (a) an on-screen XY pad (x = vowel, y = mouth open), (b) an expression pedal or MIDI CC via the G08 controls mapping, or (c) auto: picking envelope opens the mouth ("wah-wow"). Parameters: vowel, open, resonance, mix, smoothing. Lives in the rig as a block (any position; sounds best after drive).
2. Vowel sweeps are smooth (no zipper noise) and land on recognisable vowels (golden renders for each anchor vowel; formant peak frequencies within 10% of the reference values in a spectrum test).
3. **G12b Mic talk box:** guitar input is the carrier, a chosen mic input is the modulator, through the existing `ChannelVocoder` (or a dedicated talk-box voicing of it): band count, sibilance pass-through, mic gate threshold so mic bleed doesn't open it, mix. Input channel picker for guitar and mic (standalone role).
4. Mic latency path adds no more than one audio block over the guitar path.
5. If only one input is available, the mic talk box explains in one line that it needs two inputs (or a headset mic plus interface) and offers the vowel talk box instead.

## Interfaces and files

Create: `core/rig/blocks/VowelTalkBox.*`, `core/rig/blocks/MicTalkBox.*` (or a talk-box module if the mic routing doesn't fit a block), XY pad in `ui/juce/native`, tests and renders.
Modify: input setup (channel selection), feedback rule (G25) for mic inputs.

## Tasks

- [x] G12a. Vowel block, XY pad, pedal mapping, auto mode; renders and spectrum test. Deliver.
  Built 2026-12-11 without the G08 rig (not built yet) as the synth's fifth sound, "Talk box": the guitar
  alone (no oscillator, no 900 Hz pre-filter) through EE–EH–AH–OH–OO formants plus a mouth-closing low-pass.
  The pad replaces the synth scope (across = vowel, up = open; touching takes over, "Auto" hands it back to
  picking). FCB1010 pedal A (CC 27) works the mouth while the Talk box sound is on. Host parameters
  talkVowel / talkMouth / talkManual let Logic automate it. Tests: `[talkbox]` (formant peaks within 10%,
  25 ms glide, bounded sweeps, auto opens on picking). Move it into a rig block when G08a lands.
- [ ] G12b. Mic input routing and channel picker; mic-driven vocoder voicing; gate; feedback rule for mic input; tests with recorded guitar + voice pairs. Deliver.

## Acceptance criteria

- [ ] Vowel renders pass the formant spectrum test; sweeps have no zipper noise.
- [ ] Mic talk box renders from recorded guitar + speech pairs are intelligible in a listening check (Todd) and stable (no NaN, bounded).
- [ ] No allocation or locks on the audio thread; local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Vowel talk box: drag the XY pad while holding a chord; try an expression pedal; try auto mode on a funky riff.
2. Mic talk box on the Mac with the 18i20: guitar in 1, mic in 2, headphones on; say "talk box" while playing. Is it intelligible? Does mic bleed open it when you're silent?

## Risks and notes

- Intelligibility depends heavily on a bright carrier; suggest a drive block before it.

## Open questions

- None yet.
