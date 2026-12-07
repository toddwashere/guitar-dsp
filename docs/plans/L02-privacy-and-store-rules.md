# L02: Privacy policy and App Store privacy rules

**Status:** Approved
**Roadmap item:** L02 · **Size:** M · **App:** Both
**Depends on:** none (the policy page goes live with the website group; the text and in-app parts don't wait) · **Branch:** `L02-privacy`

## Goal

Guitar Speech meets Apple's privacy rules before any external tester sees it: a clear privacy policy, accurate App Store privacy answers, a privacy manifest in the app and the plugin, the right permission texts, and an explicit consent step before anything is sent to a cloud AI.

## Context

- What the app handles: microphone/guitar audio (processed on device), recordings and takes (saved on device), kits and rigs (on device), settings. No accounts, no backend (D31), no ads, no tracking.
- AI: Apple's on-device model first, then Claude (Anthropic API, using the user's own API key), then Ollama on the local network (design doc §26). Todd keeps the cloud option in the beta (D60).
- Apple rules that apply:
  - **5.1.2(i):** before sharing personal data with a third party, including third-party AI, the app must clearly say what is sent and to whom, and get explicit permission first. A sentence in the privacy policy alone is not enough; App Review has rejected apps without an in-app consent step.
  - **5.1.1(v):** apps that let people create accounts must let them delete the account in the app. Not applicable while there are no accounts (D31); this plan records that, and any future account feature must add deletion.
  - A privacy policy URL is required in App Store Connect and in the app.
  - App Privacy "nutrition label" answers in App Store Connect.
  - Privacy manifest (`PrivacyInfo.xcprivacy`) declaring required-reason APIs, in the app and in each extension.
  - Purpose strings for every permission (microphone; Bluetooth for MIDI pedals; local network for Ollama).
  - Export compliance (encryption) declaration.
- GDPR/CCPA-style requests (access, deletion): data is on the device, so the policy explains how to delete it and gives a contact email.

## Decisions already made (don't re-decide)

- D60 (Todd, 2026-12-07): keep the cloud AI option (Claude with the user's own key) in the beta, behind the consent step. Never ship our own key (D33). The key is stored in the Keychain.
- D60: the privacy policy is published on guitarspeech.com (`/privacy`); the website itself is planned in its own group. Until then the text lives in the repo, and the external beta waits for the URL.

## Scope

**In:** policy text; App Privacy answers (as a doc Todd copies into App Store Connect); privacy manifests; purpose strings; AI consent screen and Settings switch; Keychain storage for the API key; export-compliance key; a "Delete all my recordings" action in Settings; a data-handling note for the AUv3 (shares the App Group store).
**Out:** the website (own group), analytics (none in the beta), accounts and account deletion (later, with W03).

## Requirements

1. `docs/legal/privacy-policy.md`: plain language, covering what's collected (nothing by us), what stays on device (audio, recordings, takes, kits, rigs, settings), the cloud AI option (what's sent: your typed question and the conversation, plus any app context included, such as the current kit or chord; to Anthropic; only after you turn it on; under Anthropic's terms; your own key), Ollama (stays on your network), crash reports (Apple's, if the user shares them with developers; Q05), children (not directed at under-13s; no data collected), how to delete data, contact email, effective date. Marked for lawyer review before App Store launch.
2. `docs/legal/app-privacy-answers.md`: the App Store Connect privacy questionnaire answers with reasons, kept in sync with the policy.
3. **AI consent at key entry (D64):** when the user turns on a cloud AI provider by entering their own API key, the same screen says what will be sent (their typed questions and the conversation, plus any app context such as the current kit or chord), to whom (Anthropic), and why, with an "I agree" step; the key is not saved and nothing is sent until they agree. Settings shows the provider and consent state, and removing the key or switching it off withdraws consent. Any future cloud path that does not use the user's own key (for example our own proxy, W06) must add its own consent step.
4. API key stored in the Keychain (not in preferences or files); never logged.
5. `PrivacyInfo.xcprivacy` for the iPhone app, the iPhone AUv3, the Mac app and the Mac AUv3: tracking false, no tracking domains, collected data types (none by us), and every required-reason API the code or JUCE uses (audit: UserDefaults/preferences, file timestamps, disk space, system boot time), each with the right reason code.
6. Purpose strings: microphone ("Guitar Speech listens to your guitar to play sounds that follow it."), Bluetooth (MIDI pedals), local network (Ollama), in the brand voice.
7. `ITSAppUsesNonExemptEncryption` set to false (only standard OS networking).
8. Settings > Privacy: "Delete all recordings and takes" (with confirmation), link to the policy.
9. A test checks the plist keys and the manifests exist in every bundle.

## Interfaces and files

Create: `docs/legal/privacy-policy.md`, `docs/legal/app-privacy-answers.md`, `PrivacyInfo.xcprivacy` files, AI consent UI in `ui/juce/...`, `tests/release/test_privacy_files.*`.
Modify: Info.plist generation in CMake (purpose strings, encryption key), AI client chain (consent gate, Keychain), Settings.

## Tasks

- [ ] Policy and App Privacy answers documents.
- [ ] Required-reason API audit; manifests for all four bundles; plist keys; test.
- [ ] AI consent screen and Settings switch; Keychain for the key; test that no request is made without consent.
- [ ] Delete-all-recordings action.

## Acceptance criteria

- [ ] No cloud AI request can be made before consent (unit test with a fake transport).
- [ ] Manifests and purpose strings present in every bundle (test).
- [ ] Policy, answers and app behaviour agree (reviewer checks).
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Read the privacy policy summary; is it true and clear?
2. Turn on Claude in Settings: the consent screen appears before anything is sent; withdraw it and check it's off.
3. Before the external beta: publish the policy at guitarspeech.com/privacy and enter the App Privacy answers in App Store Connect.

## Risks and notes

- Apple's guidelines change; recheck 5.1.1 and 5.1.2 at submission time.
- Not legal advice; a lawyer reviews before the App Store launch.

## Open questions

- None yet.
