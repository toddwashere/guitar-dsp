# K01: Content licence policy

**Status:** Approved
**Roadmap item:** K01 · **Size:** S · **App:** Both
**Depends on:** none · **Branch:** `K01-content-licence`

## Goal

Every sound and rig we ship comes with a clear, musician-friendly licence that works the way Splice and Native Instruments do: use it freely in your music, but don't resell or redistribute the content itself. The rules for what we may bring in from outside are written down too, so the content stays a clean company asset.

## Context

- D34 (approved by Todd 2026-12-07) is the policy; this plan turns it into files.
- Content covered: Speak Kits (`.gspeak` packs and their audio), rigs, NAM captures, cabinet and room IRs, previews, and any bundled voices or samples.
- Industry models to follow: Splice sample licence, Native Instruments EULA for sound content (royalty-free use in your own productions; no redistribution as samples, sample packs or in competing products).
- Code is covered separately (the app is closed source; open-source code we use keeps its own licences and notices).

## Decisions already made (don't re-decide)

- D34: content stays ours; users may use it in their own music, recordings, performances, videos and streams royalty-free, commercially or not; they may not redistribute, resell, share the kit files, or repackage the sounds (as is or lightly changed) as samples, sample packs, presets or in another product. Outside sources must be CC0 or CC BY (credits kept); no share-alike or non-commercial sources.
- Kits and rigs users make stay theirs; if sharing is added later, they grant us a licence to host and show what they share.
- A lawyer reviews the final wording before public launch (tracked here as a manual check, not done by an agent).

## Scope

**In:** the content licence text (plain-language summary plus the full terms); the incoming-content rules; where the licence is shown (app About screen, kit info, rig files' `licence` field); a `licence` field in `.gspeak` manifests pointing at it.
**Out:** the licence ledger and its CI check (K02), the app's general EULA and privacy policy (L02), trademark registration (L03).

## Requirements

1. `docs/legal/content-licence.md`: a plain-language summary (five or six short points a musician understands) followed by full terms modelled on the Splice and Native Instruments approach: grant, permitted uses, restrictions, user-made content, third-party credits, termination, no warranty. Marked "Draft: lawyer review required before launch".
2. `docs/legal/incoming-content-rules.md`: what we may bring in (CC0, CC BY with credit, our own recordings, commissioned work with a written assignment or licence), what we may not (CC BY-SA, CC BY-NC, unclear sources, captures of other companies' modelers or plugins, D35), and what to record for each item (source, licence, author, date, link) for the K02 ledger.
3. `.gspeak` manifests get an optional `licence` field (`"guitar-speech-content-1"` for ours; user-made content may name their own); the F11 schema adds it with a test.
4. The app shows the summary in About and a one-line licence note on each kit's info view; the full text opens from there.
5. Bundled kits and factory rigs carry `licence: "guitar-speech-content-1"` (kitbuilder sets it).

## Interfaces and files

Create: `docs/legal/content-licence.md`, `docs/legal/incoming-content-rules.md`.
Modify: F11 schema (`licence` field), `tools/kitbuilder`, About screen and kit info view strings.

## Tasks

- [ ] Write both documents.
- [ ] Add the `licence` field to the schema, kitbuilder and bundled kits; schema test.
- [ ] Show the summary in About and the note in kit info.

## Acceptance criteria

- [ ] Both documents exist and match D34; the summary reads plainly.
- [ ] Schema test for `licence`; bundled kits carry it.
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Read the plain-language summary: would a guitarist understand it in 30 seconds?
2. Before public launch: have a lawyer review the full terms.

## Risks and notes

- Not legal advice; the lawyer review is the real check.

## Open questions

- None yet.
