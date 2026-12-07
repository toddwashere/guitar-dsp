# F11: `.gspeak` file format contract

**Status:** Ready
**Roadmap item:** F11 · **Size:** M · **App:** Both
**Depends on:** F06 (paths) · **Branch:** `F11-gspeak-format`

## Goal

The `.gspeak` format is written down, versioned and tested, read and written in one place, so every app, platform, tool and later the web can rely on it, and old files keep loading.

## Context

- Two writers/readers exist today: `GspeakBundle` (`core/audio/`, clip bundles: v1/v2 voice clips with slices) and `PackStore` (`apps/guitar-speech/plugin/`, packs and Speak Kits: manifest `{"kind":"pack","pack":{...}}`, `formatVersion: 2`, kit fields such as `root`, `recordedRoot`, `loopStart`/`loopEnd`, `shift`, `gm`, `play`, `preview`).
- Python tools also read/write kits: `tools/kitbuilder/` (`build.py`, `reference_player.py`, `add_previews.py`), `tools/kit_check`, `tools/pack_test`.
- Design history: `docs/superpowers/specs/2026-06-17-...gspeak...`, `2026-06-19-mp3-import-and-gspeak-persistence-design.md`, mobile-port design part 2 (D21.13, D21.15, D21.25, D21.27, D22.x, D24.4–D24.7).
- D27 (shared by default), D29 (portable core), D34 (licence field), D38 (LFS for binaries).

## Decisions already made (don't re-decide)

- One file type, `.gspeak` (zip + `manifest.json` + files).
- Readers accept older versions and ignore fields they don't know; writers write the latest version.
- `kind` values: `pack` (voice packs and Speak Kits, today), `rig` and `scene` reserved for later (designed with G08/G15, not here).
- Pack IDs: `gs_` + 16 alphanumeric characters, kept through edits (D21.27).

## Scope

**In:** the spec document, JSON Schemas, one shared C++ reader/writer in `core/formats/gspeak/`, version and migration rules, fixtures, tests (round-trip, old versions, malformed files, zip safety), the Python tools validating against the schema.
**Out:** the `rig`/`scene` details, new kit features, changing what the player does with the fields.

## Requirements

1. `docs/formats/gspeak.md`: container layout, manifest fields per `kind` and version (required/optional, types, units, defaults), file naming inside the zip, IDs, licence/credits fields, preview, how versions evolve.
2. JSON Schemas in `formats/schemas/` (one per kind and version) used by C++ tests and Python tools.
3. One C++ module `core/formats/gspeak/` reads and writes every existing kind and version (v1/v2 clip bundles, pack v2), replacing the duplicated logic in `GspeakBundle` and `PackStore` (they call the module).
4. Reading is safe: limits on zip entry count and sizes, no path traversal (`../`), rejects unknown compression, validates audio headers; a bad file returns an error, never crashes.
5. Every manifest has `formatVersion`; reading an old version upgrades it in memory to the latest model.
6. Fixtures in `tests/fixtures/gspeak/`: one file per existing kind/version (including real kits saved by today's app), plus malformed ones (truncated zip, bad JSON, path traversal, huge entry).
7. Tests: round-trip (read -> write -> read gives the same model), every fixture loads, malformed ones fail cleanly; a fuzz-style test feeding random bytes for a few seconds.
8. `tools/kitbuilder` and `tools/kit_check` validate output against the schema.

## Interfaces and files

Create: `docs/formats/gspeak.md`, `formats/schemas/*.json`, `core/formats/gspeak/*`, `tests/core/formats/*`, fixtures.
Modify: `GspeakBundle`, `PackStore` (delegate to the module), kitbuilder and kit_check.

## Tasks

- [ ] 1. Read both implementations and the tools; write the spec from what the code actually does (note any disagreement between them in the PR).
- [ ] 2. Write the schemas; validate all 62 kits and the bundled packs against them.
- [ ] 3. Build `core/formats/gspeak/` with tests and fixtures; make `GspeakBundle` and `PackStore` use it.
- [ ] 4. Add safety limits and the fuzz-style test.
- [ ] 5. Hook the schema into the Python tools; full local CI.

## Acceptance criteria

- [ ] All bundled kits and packs validate and load through the new module.
- [ ] Round-trip, old-version and malformed-file tests pass.
- [ ] One implementation for reading/writing `.gspeak` in C++.

## Manual checks (for Todd)

- Open the app: every kit and voice pack loads; save a copy of a pack and reopen it.

## Risks and notes

- Kits in users' folders may have been written by older builds; keep them loading (fixtures from real files).

## Open questions

(none yet)
