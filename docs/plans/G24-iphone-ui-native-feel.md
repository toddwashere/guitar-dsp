# G24: iPhone UI fix pass and native feel (includes G03)

**Status:** Ready (task 1 needs Todd's walkthrough list)
**Roadmap items:** G24, G03 (merged: the iPhone already runs the same simple screen as the Mac) · **Size:** L (several PRs) · **App:** Guitar Speech
**Depends on:** F06 (paths); can start before F07 lands. · **Branches:** `G24a-ui-walkthrough`, `G24b-simpleview-split`, `G24c-native-feel-kit`, `G24d-fixes`

## Goal

The iPhone app feels like a good iPhone app: no keyboard surprises, nothing cut off, controls that move and respond like iOS ones. Done once in the shared JUCE UI, so the Mac app, the AU, the iPhone app and later Android all benefit.

## Context

- `apps/guitar-speech/plugin/SimpleView.cpp` (3,122 lines, after F06): the main screen (header, Sing/Talk/Synth switch, readout card with waveform, mode panels, bottom card with Sensitivity and Voice/Synth mix, volume pill, Say box, Ask the AI box). Design: mobile-port design part 2, D21.1–D21.28 (sliders not knobs on touch, multi-line Say/Ask boxes, volume pill as meter, Settings button).
- Brand guide: colours, type (Bricolage Grotesque for display; the app uses the system font for controls), Talking Pick states.
- Todd's complaints (2026-12-06): the UI doesn't feel iPhone-native; the keyboard shows and hides oddly and covers things.
- D44 (one iPhone app, compact vs full layouts), D45 (SimpleView split here), D46 (where UI lines are drawn).

## Decisions already made (don't re-decide)

- D46: one JUCE UI for all platforms, standalone and plugin. Native-feel comes from a shared component layer, not from rewriting screens natively. Native system pieces only where JUCE hands off to the OS (file picker, share sheet, permission prompts).
- Portrait only on iPhone for now (Todd, 2026-12-06); lock orientation in the standalone app.
- Keep the D21 layout and features; this plan changes how it behaves and feels, not what it offers.

## Scope

**In:** the walkthrough issue list; splitting `SimpleView` into components; a native-feel component kit in `ui/juce/`; keyboard handling; safe areas; touch targets; compact (plugin window) and full (standalone) layouts; portrait lock.
**Out:** new features, onboarding (G25), latency (G02, deferred), landscape, iPad-specific layouts, theming for Fret Bard.

## Requirements

1. **Walkthrough (G24a):** a list in `docs/plans/G24-walkthrough.md` of every issue on Todd's iPhone, each with a screenshot or screen recording, numbered, tagged (keyboard / layout / feel / bug). Todd adds his own items. This list is the checklist for G24d.
2. **SimpleView split (G24b):** `SimpleView` becomes a thin screen that composes components (e.g. `HeaderBar`, `ModeSwitch`, `ReadoutCard`, `SingPanel`, `TalkPanel`, `SynthPanel`, `KitPanel`, `BottomCard`, `VolumePill`, `SayBox`, `AskBox`), each in its own file under `ui/juce/`, none over ~600 lines. No visual or behaviour change in this step (screenshots before/after match).
3. **Native-feel kit (G24c)** in `ui/juce/native/`:
   - scrolling with iOS-like inertia, rubber-band bounce and momentum (one reusable scroll container);
   - controls that look and respond like iOS: switch, segmented control, slider (large thumb, track tap jumps, haptic tick at detents), buttons with pressed states;
   - bottom sheet (drag to dismiss) and list rows with standard heights;
   - the system font for controls (San Francisco on Apple platforms), Dynamic Type-aware sizes where practical;
   - haptics through a small platform hook (UIKit feedback generators on iOS; no-op elsewhere);
   - minimum 44 x 44 pt touch targets.
4. **Keyboard (G24d):**
   - the keyboard opens only when the user taps a text field, never on screen open or mode switch;
   - when it opens, the focused field scrolls or moves above it; nothing it covers is needed while typing;
   - tapping outside the field, swiping down on the content, or pressing Done/Return (single-line) closes it;
   - Say and Ask boxes stay multi-line (D21.23) with a visible Send button.
5. **Layout (G24d):** respects safe areas (notch/Dynamic Island, home indicator) on every iPhone size from SE to Pro Max; nothing clipped; standalone uses the full layout, plugin windows inside hosts use the compact layout (chosen by available size and the container role from D46).
6. **Portrait lock** in the standalone iPhone app.
7. Every walkthrough item is fixed or explicitly deferred with Todd's OK.

## Interfaces and files

Create: `ui/juce/components/*`, `ui/juce/native/*`, `platform/ios/Haptics.*` (plus a no-op default), `docs/plans/G24-walkthrough.md`.
Modify: `SimpleView.*` (shrinks), editor setup, iOS standalone Info.plist/orientation settings.

## Tasks

- [ ] G24a. Todd runs the app; agent records issues from his notes and screenshots into the walkthrough file (or Todd writes them directly). Merge.
- [ ] G24b. Split `SimpleView` into components with no visual change; screenshots before/after on Mac and iPhone. Merge.
- [ ] G24c. Build the native-feel kit with a small demo screen (debug-only) to tune it on the phone; swap components over to it. Merge.
- [ ] G24d. Keyboard handling, safe areas, touch targets, compact/full layouts, portrait lock; work through the walkthrough list. Merge in small PRs if needed.
- [ ] Each step: full local CI; iPhone build checked by hand; screenshots in the PR.

## Acceptance criteria

- [ ] `SimpleView` and every new component under ~600 lines.
- [ ] Every walkthrough item fixed or deferred with Todd's OK.
- [ ] On an iPhone SE-size and a Pro Max-size screen (Simulator screenshots acceptable): nothing clipped; keyboard never covers the focused field.
- [ ] Mac app and AU still look right (screenshots).

## Manual checks (for Todd)

- Use the app for 10 minutes on your phone: type in Say and Ask, switch modes, change kits, move sliders, scroll lists. Note anything that still feels un-iPhone-like; it goes back on the walkthrough list.

## Risks and notes

- iOS-like scrolling physics in JUCE take tuning; do it on a real phone, not the Simulator.
- If after G24 the app still doesn't feel native enough, D46's fallback is native SwiftUI/Compose screens for app-level parts only. Decide that after G24, not before.

## Open questions

(none yet)
