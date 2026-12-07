# T01–T03: music-theory-core: shared data and test vectors

**Status:** Ready
**Roadmap items:** T01 (tables to JSON), T03 (test vectors), T01b (guitar-dsp uses the repo); T02 (helpcalc reads the JSON) is a follow-up in the helpcalc repo · **Size:** M · **App:** Both
**Depends on:** none for T01/T03; T01b after F01 · **Repo for T01/T03:** `~/GIT/music-theory-core` (GitHub `toddwashere/music-theory-core`), branch `T01-data-and-vectors` · **Repo for T01b:** guitar-dsp, branch `T01b-theory-submodule`

## Goal

Start `music-theory-core`, the shared music theory repo: the chord, scale and instrument tables from helpcalc.com as versioned JSON with schemas, plus language-neutral test vectors, so the C++ port (T04), the apps, chord detection (Q11), helpcalc and later the web all use the same facts. guitar-dsp includes it as a git submodule.

## Context

- The repo exists and is empty (one README line, initial commit).
- Source: the helpcalc repo on Todd's Mac (`~/GIT/helpcalc`), `src/lib/calculators/chord-workstation/`:
  - `music-theory/chord-db.ts`: 42 chord formulas (`name`, `symbol`, `intervals`, `requiredIntervals`, `optionalIntervals`, `priority`);
  - `music-theory/scales.ts`: 14 scales and modes;
  - `instruments/presets.ts`: 37 instruments/tunings (guitar 6/7/8, bass 4/5, ukulele incl. low-G and baritone, banjo incl. high 5th string, mandolin, piano, custom);
  - tests: `*.test.ts` in `music-theory/`, `fretboard/`, `instruments/`, `voicing/`.
- Direction: project doc "product-and-architecture-direction" §4; D30, D48.
- guitar-dsp already uses git submodules (JUCE, Catch2, whisper.cpp under `external/`).

## Decisions already made (don't re-decide)

- D30: facts as versioned JSON; logic ported later (T04, C++ in this repo; T05, WebAssembly/TypeScript package) and checked against shared test vectors.
- D48: theory lives in its own repo, `music-theory-core`. guitar-dsp includes it as a submodule at `external/music-theory-core`, pinned to a tag. helpcalc consumes the JSON (T02).
- Same working rules as guitar-dsp's `AGENTS.md`: local checks only (no GitHub Actions that run automatically), one branch and PR per plan, second-agent review, squash-merge.

## Scope

**In (music-theory-core):** repo scaffolding (README, AGENTS.md, CHANGELOG, VERSION, LICENSE note, `.gitignore`), data, schemas, test vectors, validator and local check script, extraction script.
**In (guitar-dsp, T01b):** add the submodule, a local-CI check that validates the pinned data, `AGENTS.md` §2 mention.
**Out:** C++ or TypeScript logic (T04, T05), new theory content (T06–T13), helpcalc changes (T02).

## Requirements

1. music-theory-core layout:
   ```
   README.md        what it is, versioning, data and vector formats, how projects consume it
   AGENTS.md        rules for agents in this repo (short; mirrors guitar-dsp's: local checks only, PR flow, don't re-decide)
   CHANGELOG.md  VERSION (semver of the data set, start 0.1.0)  LICENSE (see 7)
   data/chords.json  data/scales.json  data/instruments.json
   schemas/chords.schema.json  scales.schema.json  instruments.schema.json  test-vectors.schema.json
   test-vectors/    identify-chord.json, parse-chord.json, spell-chord.json, spell-scale.json, intervals.json,
                    scales-for-chord.json, roman-numerals.json, voicings.json, barre.json, ...
   tools/validate.py              validates data and vectors against schemas
   tools/check.sh                 local check (runs validate.py); the merge gate in this repo
   tools/extract_from_helpcalc.mjs one-off extraction, kept for reference
   ```
2. Every data file has `schemaVersion`, the repo `VERSION`, and stable `id`s (chord `maj7`, scale `dorian`, instrument `guitar-6`, tuning `guitar-6/drop-d`). Symbols and aliases are lists (`"symbols": ["maj7", "M7", "Δ7"]`).
3. Data is a faithful copy of helpcalc's tables (no new chords or scales yet): the extraction script compares counts and every interval set with the TypeScript source; the PR shows the result.
4. Test vectors: each helpcalc test case that checks theory logic becomes `{ "id", "input", "expected", "note" }`, grouped by function; UI/URL-state cases are left out (listed in the PR). Expected values are copied from the tests, not recomputed.
5. Releases are git tags (`v0.1.0`) matching `VERSION`; consumers pin a tag.
6. **T01b (guitar-dsp):** `git submodule add https://github.com/toddwashere/music-theory-core external/music-theory-core`, pinned to `v0.1.0`; `scripts/ci/local.sh` (or the interim commands) runs the submodule's `tools/validate.py`; `AGENTS.md` §2 lists it. Code that needs theory data (F10, Q11) reads it from there.
7. Licence: Todd's call. Default for now: "All rights reserved" in LICENSE and README (D34 covers content), revisited if the repo goes public or open source.

## Interfaces and files

music-theory-core: everything in requirement 1.
guitar-dsp (T01b): `.gitmodules`, `external/music-theory-core`, `scripts/ci/local.sh`, `AGENTS.md`.
Read only: `~/GIT/helpcalc`.

## Tasks

- [ ] 1. (music-theory-core) Scaffold README, AGENTS.md, CHANGELOG, VERSION, LICENSE, `.gitignore`, `tools/check.sh`.
- [ ] 2. Schemas.
- [ ] 3. Extraction script; generate the three data files; verify counts and interval sets.
- [ ] 4. Test vectors from helpcalc's theory tests (list skipped ones).
- [ ] 5. `validate.py`; `tools/check.sh` passes; PR, review, squash-merge; tag `v0.1.0`.
- [ ] 6. (guitar-dsp, T01b) Add the submodule at the tag; validator in local CI; AGENTS.md; PR, review, merge.

## Acceptance criteria

- [ ] 42 chords, 14 scales, 37 instrument/tuning entries matching helpcalc exactly (script output in the PR).
- [ ] Vectors cover every theory test file in helpcalc (count per file in the PR).
- [ ] `v0.1.0` tag exists; guitar-dsp's submodule points to it and its local CI validates the data.

## Manual checks (for Todd)

- Skim `data/chords.json`: names and symbols read the way players write them.

## Follow-up T02 (in the helpcalc repo, separate session)

helpcalc reads the JSON instead of its own tables: add music-theory-core as a submodule (or a sync script that copies `data/*.json` from a tag), replace the TypeScript tables with imports of the JSON, and run the shared vectors with a small TypeScript runner in helpcalc's tests. helpcalc's own `CLAUDE.md` rules apply there.

## Risks and notes

- Some helpcalc tests check behaviour spanning several functions; keep input and expected output as the test states them and name the function exercised.

## Open questions

(none yet)
