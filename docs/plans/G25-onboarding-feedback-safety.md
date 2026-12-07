# G25: Onboarding and feedback safety

**Status:** Ready
**Roadmap item:** G25 · **Size:** M · **App:** Guitar Speech
**Depends on:** G24b (components) preferred; can start after F06 · **Branch:** `G25-onboarding`

## Goal

Opening Guitar Speech on an iPhone never produces a howl of feedback, and a first-time player is told, in the Talking Pick's voice, to plug in headphones or an interface, gets the mic permission explained, and sets a good input level in under a minute.

## Context

- Today the iPhone app plays live through the built-in speaker while listening on the built-in mic, which feeds back.
- Brand guide: Talking Pick app states, including **Headphones First (feedback risk)**, **Mic Permission**, **No Input**, **Too Loud (clipping)**; voice rules (short, playful, sound first); pick buddy rules (moments only, tap to dismiss, respects Reduce Motion).
- Mobile-port design §8: input profiles (built-in mic; 2-input interface; 1-input interface), `routeChangeNotification`, `.playAndRecord` + `.measurement`.
- Settings (D21.28) already has Output (route, ear-safe limiter, mute on iPhone speaker).
- D44 (standalone owns audio setup), D46 (UI written once; the container role decides what shows).

## Decisions already made (don't re-decide)

- **Auto-mute only in the feedback case:** output starts muted when audio would go to the built-in speaker while the built-in mic is the input. Headphones (wired or USB), an interface, or any non-speaker output: start live. (Todd, 2026-12-06.)
- A developer setting turns auto-mute off for testing.
- Onboarding is shared JUCE UI shown only when the container role is "standalone"; never inside a host (D46).
- Portrait only.

## Scope

**In:** route detection and the feedback rule; the Headphones First state; first-launch onboarding (welcome, mic permission explainer, level check); Bluetooth latency warning; Settings entries; the container-role flag.
**Out:** latency measurement (G02, deferred), interface channel mapping beyond what exists, account or signup (D31, D43).

## Requirements

1. **Container role:** the editor knows whether it runs as the standalone app (owns audio) or as a plugin in a host; set once at startup by the container (`AudioProcessor::wrapperType` or equivalent). Onboarding and all of this plan's screens show only in the standalone role.
2. **Feedback rule:** on launch and on every route change, if output is the built-in speaker (or receiver) and input is the built-in mic, mute output and show the Headphones First state. When headphones, an interface or another output appears, unmute automatically (respecting the user's own mute) and dismiss the state.
3. **Headphones First state:** the Talking Pick (animated, respects Reduce Motion) with one short line, e.g. "Plug in headphones or an interface, then play." and two actions: "Use the speaker anyway" (unmutes with the ear-safe limiter on and output capped low; the warning returns next launch) and a small "Why?" explaining feedback in one sentence.
4. **Bluetooth:** when output is Bluetooth, show a one-time, dismissible note: Bluetooth lags too much for playing live; wired headphones or an interface are better. Don't block.
5. **First-launch onboarding** (standalone only, once; re-openable from Settings > Help): (a) welcome card with the Talking Pick; (b) mic permission explainer before the iOS prompt, with a path to Settings if denied (Mic Permission state); (c) level check: "Play a few notes" with the input meter, adjusting input gain to a target range, with Too Loud / No Input states; (d) done, into the main screen. Skippable at every step.
6. **Developer setting** (hidden in debug builds or under Settings > Advanced): "Auto-mute on speaker" on/off.
7. Copy follows the brand voice; all strings in one place for later localization.
8. Works on the Mac standalone too where it makes sense (route rules: built-in speakers + built-in mic -> same warning; no auto-mute needed when an interface is selected).

## Interfaces and files

Create: `core/audio/RouteSafety.*` (pure rule: route description in, decision out; unit-tested), `platform/ios/AudioRouteMonitor.*` (AVAudioSession route + notifications -> route description), `platform/mac/AudioRouteMonitor.*`, `ui/juce/onboarding/*`, `ui/juce/states/HeadphonesFirst.*`.
Modify: editor startup (container role), Settings panel, output mute/limiter control.

## Tasks

- [ ] 1. `RouteSafety` rule with unit tests (speaker+built-in mic -> mute; headphones -> live; interface -> live; Bluetooth -> live + warning; user mute respected).
- [ ] 2. Route monitors for iOS and Mac feeding the rule.
- [ ] 3. Container-role flag; hide onboarding and states in plugin hosts.
- [ ] 4. Headphones First state and Bluetooth note with the Talking Pick.
- [ ] 5. Onboarding flow with mic permission and level check.
- [ ] 6. Developer setting; Settings > Help to re-open onboarding.
- [ ] 7. Full local CI; iPhone tested by hand (speaker, wired headphones, USB-C headphones, Bluetooth, plugging and unplugging during play).

## Acceptance criteria

- [ ] Launching on the iPhone with no headphones never feeds back.
- [ ] Plugging in headphones unmutes within a second; unplugging re-mutes and shows the state.
- [ ] Onboarding appears once on a fresh install, never inside GarageBand/AUM.
- [ ] Rule tests pass; local CI passes.

## Manual checks (for Todd)

1. Delete and reinstall the app: go through onboarding.
2. Without headphones: the app is muted with the Talking Pick message; "Use the speaker anyway" plays quietly.
3. Plug in headphones mid-session: sound comes on; unplug: it mutes.

## Risks and notes

- Some USB-C adapters report as headphones and some as a USB interface; test what you have.

## Open questions

(none yet)
