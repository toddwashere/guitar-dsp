# G06: Kit library: every kit bundled, easy to browse and try

**Status:** Approved
**Roadmap item:** G06 · **Size:** M · **App:** Both
**Depends on:** F05 (LFS for kit binaries), F11 (format contract), G24c (native-feel kit) for the browser UI · **Branch:** `G06a-bundle-all-kits`, then `G06b-kit-browser`

## Goal

Every Speak Kit we have (about 60) ships inside the beta, and a tester can find, preview and play any of them in a few taps.

## Context

- Design doc §25 (D25.1–D25.7): 62 built kits, previews in every kit, size budgets per kit, kitbuilder in `tools/kitbuilder`.
- Today `assets/kits/` holds fewer kits plus `Drums/` and `Instruments/` folders; the Sounds list has a Kits family with Drums / Instrument / Sounds badges and ▶︎ previews.
- Freemium or demo decisions come later; for the beta everything is unlocked.

## Decisions already made (don't re-decide)

- D62 (Todd, 2026-12-07): **bundle all kits in the beta**, all unlocked. Gating (free set, packs, demo) is decided later and must be addable without moving files (keep a `tier` field ready but unused).
- Kits stay bundled, no downloads (D31).

## Scope

**In:** building and bundling all kits (kitbuilder run, validator, size report); a manifest index for fast listing; the kit browser (categories, search, favourites, recents, preview, kit info with credits and licence); app size report.
**Out:** pricing and gating (L01), downloads (W07), kit polish (K03), user kit sharing.

## Requirements

1. All kits built by `tools/kitbuilder` pass its validator and the F11 schema; each meets the D25.5 size budget or is listed as an accepted exception.
2. An index file (`kits/index.json`, generated at build) lists every bundled kit's id, name, category, tags, kitType, preview length and file size, so the browser never opens zips to list.
3. Kit browser: categories (Drums, Instruments, Voices, Sounds, FX), search by name and tag, favourites and recents (stored in the App Group), ▶︎ preview (existing D25.6 behaviour), kit info (description, credits, licence K01), and play.
4. Optional manifest field `tier` (`"free"`, `"pack:<id>"`), ignored for now; schema test.
5. App size report printed by the release script (G22): total kit bytes, app download size estimate; warn above 200 MB.
6. Works in the plugin's compact layout.

## Interfaces and files

Modify: `tools/kitbuilder`, `assets/kits/` (LFS), CMake bundling, the Sounds list / kit browser UI, F11 schema (`tier`).
Create: generated `kits/index.json`, `tests/kits/test_bundle.*`.

## Tasks

- [ ] G06a. Build and bundle all kits; validator, size budget check and index generation in the local gate. Deliver.
- [ ] G06b. Kit browser with categories, search, favourites, recents, info. Deliver.

## Acceptance criteria

- [ ] Every bundled kit passes the validator and schema (test); index matches the bundle.
- [ ] Listing all kits opens no zip (test with a counter).
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. Browse every category on the iPhone; preview a few kits from each; play them.
2. Check the app download size in TestFlight.

## Risks and notes

- App size: if it passes ~200 MB, revisit preview bitrate or kit sample rates before cutting kits.

## Open questions

- None yet.
