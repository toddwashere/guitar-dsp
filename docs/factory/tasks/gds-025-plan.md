# K01: Content licence policy
Card: gds-025 · Project: guitar-dsp · Lane: full (content policy spans legal docs, package manifests, kit tooling, and app UI) · Type: feature

## Intent

Turn the approved K01/D34 content policy into musician-readable licence documents and a consistent `.gspeak` content-licence contract, then expose that contract in kit metadata, the kitbuilder, bundled kits, About, and kit information UI.

## Acceptance criteria

1. `docs/legal/content-licence.md` contains a plain-language five- or six-point summary followed by full draft terms covering grant, permitted uses, restrictions, user-made content, third-party credits, termination, and no warranty, and is marked “Draft: lawyer review required before launch”.
2. `docs/legal/incoming-content-rules.md` documents allowed sources (CC0, CC BY with credit, our own recordings, and commissioned work with written assignment/licence), prohibited sources (CC BY-SA, CC BY-NC, unclear sources, captures of other companies’ modelers/plugins, and D35), and the source/licence/author/date/link fields needed by the K02 ledger.
3. The F11 `.gspeak` manifest schema accepts an optional `licence` field, preserves it on read/write, and has a regression test; `licence` describes the rights granted for the shipped content, while a separate preserved provenance field (for example `sourceLicence`) retains the incoming CC0/CC BY source licence where needed. User-created content may name its own licence; Guitar Speech content uses `guitar-speech-content-1`.
4. [ui] The app’s About screen shows the plain-language summary, each kit’s information view shows a one-line licence note, the full licence text opens from those surfaces in packaged standalone/AU/iPhone resources, and the share action does not offer redistribution of kits carrying `guitar-speech-content-1`.
5. The kitbuilder and all checked-in files under `assets/kits/**/*.gspeak` write/carry `licence: "guitar-speech-content-1"` without changing audio bytes; factory rigs are explicitly deferred until their G08–G10 files exist. The configured local Release and sanitizer gates pass and the independent review gate approves the result.

## Criteria tests

| # | Test |
|---|---|
| 1 | `scripts/tests/test_content_licence_policy.py` > `test_content_licence_document_has_plain_summary_and_required_terms` |
| 2 | `scripts/tests/test_content_licence_policy.py` > `test_incoming_content_rules_define_allowlist_blocklist_and_ledger_fields` |
| 3 | `tests/unit/app/test_pack_store_v2.cpp` > `Gspeak manifest licence field round-trips and remains optional` |
| 5 | `scripts/tests/test_content_licence_policy.py` > `test_bundled_kit_manifests_use_guitar_speech_content_licence` |

## Approach

1. Add the two legal-content documents under `docs/legal/`, using D34 as the source of truth and plain language for the summary. Keep the legal text explicitly draft-only; do not present it as lawyer-approved.
2. Follow the F11 manifest/schema implementation already present or introduced by the dependency branch. Add `licence` as optional metadata, retain third-party provenance separately (using the existing unknown-field preservation path if F11 names the field differently), preserve user-defined values through `Pack::fromVar`/`Pack::toVar`, and add the round-trip test before implementation changes.
3. Update the canonical writers in `tools/kitbuilder/gs_kits/common.py`, `tools/kit_builder`, and `scripts/starter_kits` so shipped Guitar Speech content gets the canonical content licence while source provenance remains available. Update only `manifest.json` entries in `assets/kits/**/*.gspeak`; validate those archives and compare all non-manifest zip members byte-for-byte.
4. Add the shared licence summary/open-full-text affordance to the About surface and the kit info view. Reuse the existing kit metadata/licence path, make the canonical licence a blocked-share case, and package `docs/legal/content-licence.md` as `assets/legal/content-licence.md` through the existing CMake runtime-assets copy step so it works from standalone, AU, and iPhone bundles.
5. Run the repository’s configured local checks and record any manual listening/UI checks for the builder report. A lawyer review remains a Todd launch check, not an agent approval.

This changes content metadata, bundled content metadata, and UI copy. It does not change authentication, authorization, CI triggers, or a database/schema migration.

## Files likely touched

- `docs/legal/content-licence.md`
- `docs/legal/incoming-content-rules.md`
- `src/app/PackStore.h`
- `src/app/PackStore.cpp`
- `tests/unit/app/test_pack_store_v2.cpp`
- `tools/kitbuilder/gs_kits/common.py`
- `tools/kitbuilder/gs_kits/common.py`, `tools/kit_builder`, and `scripts/starter_kits/*.py`
- `tools/kitbuilder/validate.py`
- `scripts/tests/test_content_licence_policy.py`
- `src/app/SimpleView.cpp`, `src/app/CMakeLists.txt`, and any focused About/kit-info view files
- `assets/legal/content-licence.md` (packaged copy of the draft licence used by standalone, AU, and iPhone bundles)
- `assets/kits/**/*.gspeak` and factory-rig `.gspeak` manifests only, with audio bytes unchanged
- the existing app asset/resource manifest needed to package the legal document

## Test strategy

- 1: test-after — prevents: a future edit removing required plain-language rights or draft-status wording from the public licence document.
- 2: test-after — prevents: an incoming asset being accepted without a recorded source, licence, author, date, or link, or a prohibited licence being omitted from the rules.
- 3: strict — prevents: saving or reloading a kit silently dropping its licence metadata, which would make redistribution rights unknowable to the app and ledger.
- 4: none — prevents: nothing new; this is presentational UI copy and resource navigation, covered by the manual standalone/AU/iPhone About, kit-info, and share checks in the report.
- 5: test-after — prevents: a bundled kit shipping without the canonical content licence identifier, making the app’s displayed rights inconsistent with the shipped content.

## Test changes

None planned. Existing tests are extended where the manifest behavior is covered; no assertion is weakened or deleted.

## Dependencies

None.

## Reference exceptions

- F11 manifest schema files and tests, if introduced by the dependency branch rather than present in this checkout: K01 must integrate with the existing F11 public interface and must not recreate a competing schema.
- The K02 licence ledger and CI check: K01 documents the fields K02 will consume but does not implement K02.

## Out of scope

- K02 licence ledger and CI enforcement; it depends on this policy and is a follow-up card.
- L02 general EULA and privacy policy, and L03 trademark registration.
- Lawyer approval of the final terms; Todd must obtain it before public launch.
- New sharing/hosting behavior for user-made kits; if sharing is added later, its host licence is a separate product decision.
- Changes to audio, kit sound design, or bundled third-party assets beyond manifest metadata.

## Environment and setup

No new environment variables or services. Use the repository’s configured local commands from `.fabrica.json`; the kitbuilder validation may require its existing Python dependencies and any already-configured kit source directory. Do not fetch new content or regenerate audio solely for this card.

## Risks

- The legal documents are drafts and must not be described as legal advice or final approval.
- The current checkout already carries some legacy licence values such as CC0; the builder must distinguish incoming-source provenance from the shipped Guitar Speech content licence and must not rewrite third-party attribution into the wrong legal identifier. The share gate must treat `guitar-speech-content-1` as non-redistributable.
- `.gspeak` files are binary archives; update only manifest entries and verify audio members remain byte-identical.
- The authored plan references F11 and app surfaces that may land in a dependency branch; stop for a human decision if the dependency’s interface or packaged-document mechanism contradicts this plan.

## Plan review

Reviewer: claude (round 0)
- [blocker] Existing `licence` values describe source rights and the share gate would mis-handle the canonical value → changed: separate shipped-content `licence` from preserved source provenance, require the canonical value to block sharing, and add the UI/manual check.
- [major] Existing share/import/About paths were not covered → changed: make the UI criterion include the share decision and name the existing metadata path and manual standalone/AU/iPhone checks.
- [major] Multiple kit generators can emit manifests → changed: list `tools/kitbuilder/gs_kits/common.py`, `tools/kit_builder`, and `scripts/starter_kits/*.py` as canonical writer paths.
- [minor] The manifest field already exists in this checkout and factory rigs do not → changed: frame the work as the F11 contract/test plus canonical value, limit bundled archives to `assets/kits/**/*.gspeak`, and defer factory rigs until G08–G10.
- [minor] The bundled-manifest test scope was ambiguous → changed: name `assets/kits/**/*.gspeak` explicitly and use a scoped test title.
- [minor] Full-text packaging was unspecified → changed: copy `docs/legal/content-licence.md` to `assets/legal/content-licence.md` through the existing CMake runtime-assets step and require packaged manual checks.

## Open questions
