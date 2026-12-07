# B01, B04: Brand update: docs and wordmark
Card: gds-006 · Project: guitar-dsp · Lane: full (touches more than 3 files) · Type: feature

## Intent

Implement the repository portion of the approved B01/B04 brand update: establish Guitar Speech as the current name in brand documentation, add a short rename note, and add a reusable Guitar Speech wordmark source plus dark/light preview renders. Do not change app code, bundled app icons, `.gspeak`, Speak Kit, historical design documents, or the external Claude project guide. The app title is currently drawn as text in `src/app/SimpleView.cpp`; record that B03 owns changing that runtime string.

## Acceptance criteria

1. [ui] Current brand documentation in `assets/brand/` and the new `docs/brand-name.md` use “Guitar Speech”, explain the rename and `guitarspeech.com`, preserve `.gspeak` and “Speak Kit”, and retain the approved taglines; historical documents under `docs/superpowers/` and historical plan text remain unchanged.
2. [ui] A master SVG wordmark reads exactly “Guitar Speech”, uses Bricolage Grotesque ExtraBold with -2% tracking and the approved brand colours (Stage Black `#0E0F12`, Bone `#F2F3F5`, teal `#2FD3B5`, blue `#3EAFFF`, and orange `#FF9A3C`), and has preview PNGs that render legibly on Stage Black and Bone backgrounds.
3. [ui] The builder’s completion report or PR records the status of the external `claude/brand-guide.md` update, and explicitly notes that the app header still draws its title as text for B03.

## Criteria tests

<!-- This is a documentation and generated-artwork change. The acceptance criteria are visual/content checks, so no new unit test is planned. -->

## Approach

1. Inspect `assets/brand/app-icon/README.md` and all current `assets/brand/**/*.md` files. Update only current brand guidance and add `assets/brand/README.md` if the root-level entry point is absent; do not rewrite historical plans or design specs.
2. Create a wordmark asset directory under `assets/brand/wordmark/`. Confirm Bricolage Grotesque ExtraBold is installed before rendering; if it is not available, stop the asset work and record the blocker rather than silently falling back. Generate the SVG master from that font with the text converted to outlines so the committed artwork is deterministic, and retain metadata/comments naming Bricolage Grotesque ExtraBold, -2% tracking, the literal “Guitar Speech” source text, and the exact palette. Because the current app does not consume an image wordmark, add static Stage Black (`#0E0F12`) and Bone (`#F2F3F5`) preview PNGs for review rather than wiring assets into CMake or JUCE.
3. Create `docs/brand-name.md` with the name, rationale, domain ownership, retained `.gspeak`/Speak Kit terms, approved taglines, wordmark typography, and the B03 note about the text-drawn header.
4. Run a case-insensitive search over current brand docs and the new note to prove no current brand documentation or wordmark says “Guitar Speak”; exclude historical docs/plans called out by the source plan. Check the wordmark SVG and both PNGs visually on Stage Black and Bone. Verify Bricolage Grotesque’s SIL Open Font License is recorded in the asset documentation; do not add a font binary unless the existing brand source already provides one.
5. Run `scripts/ci/local.sh --quick` if available; until F03 lands, run the repository’s documented Release build/test commands and the sanitizer Debug build/test commands from `AGENTS.md` §3. Include the external guide status and the local verification result in the completion report/PR.

This changes documentation and brand assets only. It does not change configuration, CI, authentication/authorization, schema, migrations, app code, or dependencies.

## Files likely touched

- `assets/brand/README.md` — current brand asset index, palette, typography, and licence note.
- `assets/brand/app-icon/README.md` — update the current header-logo description from Guitar Speak to Guitar Speech and clarify that the app icon is unchanged.
- `assets/brand/wordmark/guitar-speech.svg` — editable master wordmark.
- `assets/brand/wordmark/guitar-speech-stage-black.png` — Stage Black preview.
- `assets/brand/wordmark/guitar-speech-bone.png` — Bone preview.
- `docs/brand-name.md` — short repository brand note.

## Test strategy

- 1: none — prevents: stale current brand guidance would show the old product name or lose the retained file-type and kit terminology; content review and the required grep are the appropriate checks.
- 2: none — prevents: the wordmark could be unreadable or incorrectly styled on either approved background; visual inspection of the master and two previews is the appropriate check.
- 3: none — prevents: the handoff could omit the external guide status or mislead B03 about the current text-drawn header; completion-report review covers this.

## Test changes


## Dependencies


## Reference exceptions

- `claude/brand-guide.md`: external Claude project document intentionally not present in this repository; the completion report must state whether its update was completed elsewhere or remains pending.

## Out of scope

- Runtime strings, bundle identifiers, paths, file dialogs, and the text-drawn app header; B03 owns the code rename.
- Other current product-name references in `README.md`, `docs/au-logic-setup.md`, and `docs/presentation/*.md`: the AU/plugin installation names and code-facing paths belong to B03, while presentation scripts are historical talk content; list these exclusions and their rationale in the completion report so the source-plan grep is auditable.
- The Talking Pick app icon and its source/rendered files; the source plan says the icon is unchanged.
- Historical documents under `docs/superpowers/` and historical plan prose; preserving history is required by the source plan.
- The external Claude project guide edit; this worktree must not write outside the repository, so the completion report records its status for Todd.
- Landing page work; reserved for B05.

## Environment and setup

- No new environment variables, services, packages, or generated-code toolchain is required.
- Use the existing local asset-rendering tooling documented in `assets/brand/app-icon/README.md` when available. If a renderer is unavailable, preserve the SVG and record the missing renderer as a manual verification item rather than substituting a different font or changing scope.

## Risks

- Bricolage Grotesque may not be installed in the build environment. The master must retain explicit font-family/weight metadata and the builder must record whether the previews were rendered with the licensed font or require Todd’s local re-render.
- A broad grep can find intentional historical references. Limit the no-old-name check to current brand docs and the wordmark directory, while listing excluded historical paths in the report.
- Reusing icon artwork as a wordmark could accidentally change the product icon. Keep all new wordmark files separate from `assets/brand/app-icon/`.

## Plan review

Reviewer: claude (round 0)
- [major] The original plan did not define the Bone or wordmark colours → changed: fixed the existing repo palette in criterion 2 and the rendering approach (Stage Black `#0E0F12`, Bone `#F2F3F5`, teal `#2FD3B5`, blue `#3EAFFF`, orange `#FF9A3C`).
- [major] Live SVG text could silently fall back when Bricolage Grotesque is unavailable → changed: require a font-availability check and commit outlined SVG artwork with font/tracking/source metadata; stop and report if the licensed font is unavailable.
- [minor] Release-only fallback did not match the repo’s sanitizer requirement → changed: require both Release and sanitizer Debug commands until `scripts/ci/local.sh` exists.
- [minor] Other current docs still contain product-name references → changed: named `README.md`, `docs/au-logic-setup.md`, and `docs/presentation/*.md` as explicit B03/history exclusions with a report requirement.
- [minor] The app README could describe a header title that B03 has not changed yet → changed: require the current README wording and B03 handoff note to state that the runtime title remains text-drawn.

## Open questions
