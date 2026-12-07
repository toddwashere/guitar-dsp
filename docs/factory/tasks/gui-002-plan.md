# B03 preflight: inventory app, bundle ID, and install-path references
Card: gui-002 · Project: guitar-dsp · Lane: express (small, no risky surfaces) · Type: research

## Intent

Produce the read-only B03 preflight inventory requested by `docs/plans/B03-rename-in-code.md` Task 1, so the later implementation card `gds-008` can rename only user-facing names and disk paths while preserving approved internal exceptions.

## Acceptance criteria

1. The report `docs/research/gui-002-b03-rename-inventory.md` contains the required sections `Question`, `Summary`, `Findings`, `Recommendation`, `Sources`, and `Open questions`, and explains why the inventory is needed before B03 implementation.
2. The report records every tracked match from the exact B03 search command on local `main` (`grep -rn "Guitar Speak\\|guitarspeak\\|GuitarSpeak" src apps tools scripts assets --include=*`), with repository-relative path and line reference, and classifies each match as user-facing name, persistence/install path, or internal identifier/content; unchanged D40–D42/D44 exceptions are called out rather than silently treated as rename work. It also records a separate case-insensitive `guitar[ _-]?speak` sweep for variants the prescribed command misses, including stable-ID seeds, `savedBy` format strings, and `GUITAR_SPEAK_*` environment variables.
3. The report separately inventories app/product settings and approved target values: CMake Mac and iOS bundle IDs, SwiftUI lab bundle ID and display name, product/display names, `TdBF`/`GtSp` AU codes, document-type identifiers, and the current install-component path and cleanup requirement.
4. The report maps persistence and install locations, including Application Support, logs, caches, iPhone container/Files paths, and the old-component removal/rescan note, and states the approved one-time data-folder move and the no-migration decision.
5. The report gives `gds-008` an actionable implementation checklist and an explicit F06 handoff list for internal names, while confirming that this card changes no product code, configuration, existing documentation, installed apps, user data, bundled content, or source plan.

## Approach

1. Use a clean worktree based on the latest local `main`, record `git rev-parse HEAD`, and confirm each result with `git ls-files` before including it as repository rename work. Run the B03 Task 1 search exactly over `src`, `apps`, `tools`, `scripts`, and `assets`; use repository-relative paths and stable line numbers in the report. List any ignored/untracked hits separately as local-only and not rename work.
2. Run a supplemental case-insensitive `guitar[ _-]?speak` sweep over the same trees to catch lowercase-hyphen variants and `GUITAR_SPEAK_*` names; explicitly keep stable-ID hash seeds and serialized `savedBy` values unless B03 has an approved replacement. Add focused reads for `README.md`, `apps/ios/README.md`, `src/app/CMakeLists.txt`, `src/app/GSpeakDocumentType.plist`, the SwiftUI Xcode project and plist, and path/log/cache implementations so bundle IDs, display names, install behavior, and persistence locations are not lost when the broad search has no old-name literal.
3. Classify findings into user-visible text, on-disk persistence/install path, generated/content metadata, and internal identifiers; apply D40 (AU codes unchanged), D41/D44 (new bundle IDs and `GS Lab`), and D42 (internal folders/targets/classes/files wait for F06; no migration code) as explicit exception rules.
4. Write only the single research report, including the exact search provenance, a complete findings table, target-value table, implementation recommendation for `gds-008`, F06 handoff, and sources. Do not edit the source plan or any implementation file.

## Files likely touched

- `docs/research/gui-002-b03-rename-inventory.md`

## Test strategy

- 1: none — prevents: nothing new; this is a read-only research document.
- 2: none — prevents: missing or unclassified B03 search hits are caught by report review against the recorded command output.
- 3: none — prevents: incorrect bundle IDs, product names, AU codes, or document identifiers reaching the implementation card.
- 4: none — prevents: an install-path or data-location rename being implemented without the required cleanup and migration note.
- 5: none — prevents: scope leakage into product code or F06 internal renames.

## Test changes


## Dependencies


## Reference exceptions

- `gds-008`: the later implementation card is intentionally not built by this research card.
- `F06`: the later folder-restructure plan owns internal source/target/class/file renames.

## Out of scope

- Product code, CMake/Xcode configuration, README or existing-plan edits: this card is inventory only; `gds-008` owns implementation.
- Renaming source folders, targets, classes, or files: explicitly deferred to F06 by D42.
- Editing bundled kits, starter-kit metadata, installed applications, Logic components, or user data: the report may describe them but must not mutate them.
- Running a Mac app, Xcode build, Logic rescan, or iPhone install: these are implementation/manual checks for B03, not evidence needed for the preflight inventory.

## Environment and setup

- Work from the current local `main` checkout and record `git rev-parse HEAD` in the report.
- Use the project-local cached submodules and assets if inspection requires them; do not fetch or download anything.
- Use the exact B03 grep command plus the named supplemental file reads. No external services, package installs, or generated build artifacts are needed.

## Risks

- Broad text search can include comments, generated/content metadata, and historical-looking strings; preserve each tracked hit in the classification table and explain the approved exception instead of deleting it from the inventory. Keep ignored/untracked hits in a separate local-only section.
- Line numbers can drift after implementation; record the clean local-main commit and treat the report as a preflight snapshot for `gds-008`.
- The repository contains an unrelated untracked `.fabrica.json`; do not include or modify it.

## Plan review

Reviewer: claude (round 0)
- [minor] The prescribed exact grep misses lowercase-hyphen variants, stable-ID seeds, serialized `savedBy` values, and `GUITAR_SPEAK_*` variables → changed: added a supplemental case-insensitive sweep and explicit keep-as-is classification.
- [minor] Working-tree grep can include ignored files and the checkout is not currently `main` → changed: require a clean latest-local-main worktree, tracked-file confirmation, and a separate ignored/untracked section.

## Open questions
