# G25: Onboarding and feedback safety

**Status:** Ready
**Roadmap item:** G25 · **Size:** M · **App:** Guitar Speech
**Depends on:** nothing for G25a (built in today's `src/` layout; F06 moves the files later); G24b (components) preferred for G25b · **Branch:** `G25a-feedback-safety`, then `G25b-onboarding`

## Goal

Opening Guitar Speech never produces a howl of feedback, on the iPhone or the Mac. When the built-in mic would hear the built-in speaker, the app mutes itself and the Talking Pick says why in a small banner, with a way to play through the speaker anyway. Then (G25b) a first-time player gets the mic permission explained and sets a good input level in under a minute.

## Steps

- **G25a: feedback safety** (route rule, route monitors, banners, Mac parity). Ship first.
- **G25b: first-launch onboarding** (welcome, mic permission explainer, level check). After G25a.

## Context

- Designs (approved 2026-12-10, Option A, the targeted banner): [Feedback safety screens](https://claude.ai/artifact/QgePwmMmHQg2rj7pgHY2rr). Artboards A0–A4 are the spec; B1–B3 and M2 (full screen) were considered and not chosen.
- What already exists and gets built on, not rewritten:
  - Output mute: `PluginProcessor::isOutputMuted` / `setOutputMuted` and `OutputMuteGuard` in `processBlock` (`src/app/PluginProcessor.cpp`).
  - The iPhone JUCE standalone starts muted unconditionally (`PluginProcessor.cpp`, `#if JUCE_IOS` block in the constructor). G25a replaces that with the rule.
  - The volume/mute control in `SimpleView` (header volume button and drop-down).
  - The Mac standalone uses JUCE's stock "Mute audio input" switch (`juce_StandaloneFilterWindow.h`, `shouldMuteInput`), which mutes all input whatever is plugged in and is saved in settings. G25a replaces it with the rule.
  - The SwiftUI app (`apps/ios`, internal "GS Lab" per D44) has its own speaker guard (`SpeakView.swift`, `updateRoute()`). Leave it; it is not the shipped app.
- Brand guide: Talking Pick app states (Headphones First, Muted, Interface Connected); voice rules (short, playful, sound first); pick buddy rules (moments only, respects Reduce Motion).
- Mobile-port design §8: input profiles, `routeChangeNotification`, `.playAndRecord` + `.measurement`.
- D44 (standalone owns audio setup), D46 (UI written once; the container role decides what shows), D47 (auto-mute only for built-in speaker + built-in mic).

## Decisions already made (don't re-decide)

- **Auto-mute in the feedback case:** output mutes when the built-in mic is the input and the output is a speaker in the room: the built-in speaker (or receiver), a display or HDMI output, or AirPlay. Same rule on iPhone and Mac. Headphones (wired or USB), an interface, or Bluetooth: live (Bluetooth shows the latency note). (Todd, 2026-12-06, D47; widened to room speakers 2026-12-10.)
- **Banner, not full screen** (Todd, 2026-12-10). A rounded banner under the header, over the main screen, with the Talking Pick on the left. The app stays visible and usable.
- **Mute by default, the player can override** (Todd, 2026-12-10). "Play through speaker anyway" unmutes. Tapping the muted volume button in the header does the same. The override lasts until the next route change or the next launch, whichever comes first.
- **Clears itself:** plugging in headphones or an interface removes the banner and restores sound (unless the player muted it themselves). No "Done" button.
- **Plugin hosts show nothing:** inside Logic, GarageBand, AUM (AU, AUv3) the host owns audio; no route checks, no banners (D46). The limiter and NaN guard stay on everywhere.
- **The app can't tell whether a guitar is plugged into an interface,** so it doesn't try.
- A developer setting turns auto-mute off for testing.
- Portrait only on iPhone.

## Scope

**In (G25a):** route detection and the feedback rule; banners A1–A4; the container-role flag; Mac parity, including replacing JUCE's stock input mute; developer setting.
**In (G25b):** first-launch onboarding (welcome, mic permission explainer, level check); Settings > Help to re-open it.
**Out:** latency measurement (G02, deferred), interface channel mapping beyond what exists, account or signup (D31, D43), howl detection from the audio itself.

## Requirements

1. **Container role:** the editor knows whether it runs as the standalone app (owns audio) or as a plugin in a host; set once at startup (`juce::PluginHostType::getPluginLoadedAs()` / `wrapperType`). All of this plan's UI shows only in the standalone role.
2. **Feedback rule** (pure, shared, unit-tested): input is a route description (output kind: built-in speaker / receiver / wired headphones / USB / Bluetooth / HDMI-AirPlay / other; input kind: built-in mic / headset mic / USB / other; whether the player overrode; whether the player muted). Output is a decision: live or muted, plus which banner (none, Feedback, Unplugged, Speaker-anyway strip, Bluetooth).
   - built-in mic + a room speaker (built-in speaker or receiver, display/HDMI, AirPlay) -> muted, Feedback banner (A1);
   - the same, after the override -> live, Speaker-anyway strip (A2);
   - headphones were the output and disappear -> muted at once, Unplugged banner (A3);
   - Bluetooth output -> live, Bluetooth banner (A4), shown once per device, dismissible;
   - headphones or an interface -> live, no banner (A0);
   - a mute the player set themselves is never undone by the rule.
3. **Banners** (copy is final unless Todd changes it; all strings in one place for localization):
   - **A1 Feedback** (orange): pick covering his ears and wincing. Kicker "Sound is off". Title "Plug in headphones or the room will start screaming." Body "The phone's mic hears its own speaker. Headphones or an interface fixes it, and sound comes straight back." (Mac: "Your Mac's mic hears its own speakers…") Button "Play through speaker anyway".
   - **A2 Speaker-anyway strip** (slim, orange): speaker icon, "Playing through the speaker. Keep it low.", button "Mute".
   - **A3 Unplugged** (orange): startled pick with a dangling plug. Kicker "Muted". Title "Headphones out. I muted you so nothing howls." Body "Plug back in and you're live again." Button "Play through speaker anyway".
   - **A4 Bluetooth** (blue, dismissible with ×): pick with a laggy echo. Kicker "Heads up". Title "Bluetooth is too laggy for live playing." Body "Wired works best. You'll hear every note about a quarter second late."
   - The header volume button shows the muted icon whenever the rule mutes.
   - Pick poses are drawn in code from the mockup shapes until final artwork arrives; they respect Reduce Motion.
4. **Route monitors:** iOS (`AVAudioSession.currentRoute`, `routeChangeNotification`, including old-device-unavailable for unplugging) and Mac (Core Audio default devices and their transport type and data source, so the headphone jack, USB, Bluetooth and HDMI/AirPlay are told apart; device-change listeners). They only describe the route and hand it to the rule.
5. **Mac parity:** the same rule and banners in the Mac standalone. JUCE's stock "Mute audio input" switch and its yellow notification bar are turned off.
6. **Developer setting** (Settings > Advanced): "Auto-mute on speaker" on/off.
7. **G25b onboarding** (standalone only, once; re-openable from Settings > Help): (a) welcome card with the Talking Pick; (b) mic permission explainer before the system prompt, with a path to Settings if denied; (c) level check, "Play a few notes" with the input meter, Too Loud / No Input states; (d) done. Skippable at every step.

## Interfaces and files

G25a, in today's layout (F06 moves them to `core/`, `platform/`, `ui/`):
Create: `src/audio/RouteSafety.{h,cpp}` (pure rule; no Apple or JUCE GUI types), `src/app/AudioRouteMonitor.h` with `AudioRouteMonitor_ios.mm` and `AudioRouteMonitor_mac.mm`, `src/app/SafetyBanner.{h,cpp}` (banner component and pick poses), `tests/unit/RouteSafetyTests.cpp`.
Modify: `PluginProcessor.cpp` (drop the unconditional iOS start-muted; expose the rule's decision), `StandaloneApp.cpp` (container role; turn off JUCE's input mute), `SimpleView.cpp` (host the banner; volume button reflects the rule), Settings (developer setting).

## Tasks

G25a:
- [ ] 1. `RouteSafety` rule with unit tests (every case in Requirement 2, plus override cleared by a route change, Bluetooth shown once per device, player mute respected).
- [ ] 2. Route monitors for iOS and Mac feeding the rule.
- [ ] 3. Container-role flag; nothing shows in plugin hosts; JUCE's stock input mute off in the Mac standalone.
- [ ] 4. Banners A1–A4 with the Talking Pick poses; volume button reflects the mute.
- [ ] 5. Developer setting.
- [ ] 6. Full local CI; iPhone and Mac tested by hand (speaker, wired headphones, USB-C headphones, interface, Bluetooth, plugging and unplugging during play).

G25b:
- [x] 7. Onboarding flow with mic permission and level check; Settings > Help to re-open it.
  Built 2026-12-11, cut to the bone per Todd: three cards (Headphones in · Plug in your guitar · Pluck a
  string, with a live meter that turns to "Got it"), Skip on each, standalone only, once
  (`welcome_seen`); Settings > Help > "Show the welcome cards". The Mac mic permission was already
  handled by the wait window before the first launch (515de78); iOS asks on its own.

## Acceptance criteria

- [ ] Launching on the iPhone or a MacBook with no headphones never feeds back.
- [ ] Plugging in headphones unmutes within a second and removes the banner; unplugging mutes at once and shows the Unplugged banner.
- [ ] "Play through speaker anyway" plays; the next plug, unplug or launch brings the protection back.
- [ ] Nothing from this plan appears inside Logic, GarageBand or AUM.
- [ ] (G25b) Onboarding appears once on a fresh install, never inside a host.
- [ ] Rule tests pass; local CI passes.

## Manual checks (for Todd)

1. iPhone, no headphones: app opens muted with the A1 banner; "Play through speaker anyway" plays quietly with the A2 strip.
2. Plug in headphones mid-session: banner goes, sound comes on. Pull them out while playing: instant mute, A3 banner.
3. Bluetooth headphones: sound plays, A4 banner once; dismiss it.
4. MacBook speakers + MacBook mic: same as 1. With an interface selected: no banner.
5. Logic with the AU: no banners, no muting.

## Risks and notes

- Some USB-C adapters report as headphones and some as a USB interface; test what you have.
- Bluetooth can't be told apart from a Bluetooth speaker, so it stays live; a Bluetooth speaker plus the built-in mic can still feed back, slowly. The override and the volume control are the answer there.

## G25a status (2026-12-10)

Built on branch `G25a-feedback-safety`; not merged. What landed, and where it differs from the file list above:

- `src/audio/RouteSafety.{h,cpp}`: the pure rule, plus `endOverride()` for the strip's "Mute". Tests: `tests/unit/audio/test_route_safety.cpp` (22 cases).
- `src/app/AudioRouteMonitor.{h,mm}`: one Objective-C++ file with an iPhone and a Mac branch (not two files). It reads the route and hosts `RouteChangeListener`, which listens for AVAudioSession route changes and for Core Audio default-device and device-list changes.
- `src/app/FeedbackSafety.{h,cpp}`: the standalone controller. It looks up the processor on every check, because "Reset to default state" replaces it. It refreshes as soon as a change is reported, and a 250 ms poll catches the rest, such as data-source switches on older Macs.
- `PluginProcessor`: a separate `safetyMuted_` flag, and `isOutputSilenced()` feeds the output guard. The standalone starts safety-muted until the first route is read, replacing the iPhone's blanket start-muted. Plugin hosts are never touched.
- `StandaloneApp.cpp`: JUCE's stock input mute and its yellow bar are turned off.
- `src/app/SafetyBanner.{h,cpp}`:
  - draws A1–A4 with the mockups' pick artwork;
  - appears in both the Simple and the Classic view;
  - the muted volume button (and the classic iPhone sound button) plays through anyway.
  - Tests: `tests/unit/app/test_safety_banner.cpp`. Setting `SAFETY_BANNER_PNG=<folder>` writes PNGs of each banner.
- Settings › Advanced has "Auto-mute on speaker", standalone only. The preference is stored in `AppPreferences`, together with the list of Bluetooth devices whose note was dismissed.
- Dev demos (`TalkDemo`, `KitDemo`) clear the safety mute so they still play through the speakers at -30 dB.

Known limits:
- A Bluetooth speaker is treated like AirPods, so it stays live.
- A user-made aggregate device counts as an interface, so it also stays live.
- Leaving an interface for the speaker shows the "Headphones out" wording.

## Proposed decision update (for Todd to apply to DECISIONS.md)

D47, widened 2026-12-10: "Auto-mute when the input is the built-in mic and the output is a speaker in the room (built-in, display or HDMI, AirPlay). Headphones, interfaces and Bluetooth stay live; Bluetooth shows the latency note. The player can override until the next route change or launch. A developer setting turns auto-mute off."

## Open questions

(none)
