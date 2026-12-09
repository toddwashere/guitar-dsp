# K01: Content licence policy — factory report

Card: gds-025 · Branch: `factory/gds-025-k01-content-licence-policy` · Lane: full · Preview: not available

## What changed and why

Guitar Speech now has a musician-readable draft content licence and incoming-content rules, plus a consistent licence identifier for bundled kits. The app exposes the summary and full draft from About and kit information, blocks redistribution of canonical kits, and packages the full text for standalone, AU, and iPhone resources. Source-recording rights remain separate from the shipped-content licence.

## What to check

- [ ] In Settings/About, confirm the summary is understandable and “Read content licence” opens the draft text in standalone, AU, and iPhone builds.
- [ ] In a bundled kit’s “About this kit…” view, confirm the one-line licence note and source-recording attribution.
- [ ] Try sharing a bundled kit and confirm it says the kit stays with the user instead of offering redistribution.
- [ ] Read both legal documents; they remain drafts and require lawyer review before launch.
- [ ] Spot-listen to one or two kits; only manifest metadata changed in the archives (audio and preview members stayed byte-identical).

## Verdicts

| Gate | Verdict | Round | Notes |
|---|---|---:|---|
| flaky-test (optional) | fail | 0 | Earlier fail-then-pass timing flake (SungDirectPath); tracked in gds-028, not changed here. |
| blind-tests | pass | 6 | No blind-test changes. |
| test-integrity | pass | 6 | |
| scope (soft) | fail | 6 | Still flags `assets/legal/content-licence.md` and `tools/kit_builder/main.cpp`; owner ruled this a warning, not a blocker. |
| references | pass | 6 | |
| dependencies | pass | 6 | |
| self-check | pass | 6 | Final full Release + ASan/UBSan at `1d00b9a`: 961.6 s of 14,400 s budget. Slowest tests unavailable (runner emitted no parseable per-test durations). |
| review:craftsman | pass | 2 | Minors/nits only. |
| review:product | pass | 2 | |
| review:security | pass | 2 | |
| review:crossmodel | pass | 2 | |
| verify | pass | 2 | Owner-approved non-browser verify: cited tests for criteria 1, 2, 3, 5; criterion 4 by cited tests plus code inspection, on-device UI look is a manual check. |
| risk (soft) | pass | 0 | medium: 25 files. |
| push | pass | 0 | Prepared locally at `209938d`. |
| preview | skipped | 0 | Preview is off for this native project. |

Blind tests: pass (no new blind tests written).
Break-it: off.

## Verification evidence

Trust: 90/100 (High) · gates 40/40 · criteria 30/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| flaky-test (optional) | soft | fail | 0 | flaky fail-then-pass during self-check command failure 05a8867372f9c768 |
| preview (optional) | soft | skipped | 0 | preview is off |
| risk (optional) | soft | pass | 0 | medium: size: 50 lines in 25 files (medium above 500 lines or 20 files) |
| review:craftsman | hard | pass | 2 |  |
| review:product | hard | pass | 2 |  |
| review:security | hard | pass | 2 |  |
| review:crossmodel | hard | pass | 2 |  |
| verify | hard | pass | 2 | 5 criteria verified (1 in browser) criterion 1 → scripts/tests/test_content_licence_policy.py > test_content_licence_document_has_plain_summary_and_required_terms criterion 2 → scripts/tests/test_content_licence_policy.py > test_incoming_content_rules_define_allowlist_blocklist_and_ledger_fields criterion 3 → tests/unit/app/test_pack_store_v2.cpp > Gspeak manifest licence field round-trips and remains optional criterion 5 → scripts/tests/test_content_licence_policy.py > test_bundled_kit_manifests_use_guitar_speech_content_licence |
| blind-tests (optional) | hard | pass | 6 |  |
| test-integrity (optional) | hard | pass | 6 |  |
| scope (optional) | soft | fail | 6 | assets/legal/content-licence.md tools/kit_builder/main.cpp |
| references (optional) | hard | pass | 6 |  |
| dependencies (optional) | hard | pass | 6 |  |
| self-check | hard | pass | 6 | test-selection: requested=full effective=full changed=33 selected=unknown fallback=none head=1d00b9a43a09798ea867cdee28f33fc78a58c76c |
| push | hard | pass | 0 | 209938d5d919712dc454f1bf67057ebe1da56462 |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | docs/legal/content-licence.md plain summary + full draft terms, marked draft | pass | test: scripts/tests/test_content_licence_policy.py > test_content_licence_document_has_plain_summary_and_required_terms |  |
| 2 | docs/legal/incoming-content-rules.md allowlist/blocklist/ledger fields | pass | test: scripts/tests/test_content_licence_policy.py > test_incoming_content_rules_define_allowlist_blocklist_and_ledger_fields |  |
| 3 | F11 .gspeak manifest optional licence field round-trips; sourceLicence provenance preserved | pass | test: tests/unit/app/test_pack_store_v2.cpp > Gspeak manifest licence field round-trips and remains optional |  |
| 4 | About summary, kit info licence note, full text opens from packaged resources, share blocked for guitar-speech-content-1 | pass | Owner-approved non-browser verify (native JUCE app, dev command is 'true'; Todd picked option 1 on 2026-12-08T23:40Z: accept verify by cited tests/manual check). Share block: tests/unit/app/test_pack_store_v2.cpp > Saving a built-in kit as your own keeps its licence, so it still can't be shared (REQUIRE_FALSE licenceAllowsSharing for guitar-speech-content-1). Packaged text: scripts/tests/test_content_licence_policy.py > test_packaged_content_licence_matches_the_docs_copy (assets/legal/content-licence.md, copied by the CMake runtime-assets step). About text/button and kit-menu licence note: code inspection of src/app/SimpleView.cpp (showContentLicenceText via AssetLocator, About licence label + 'Read content licence' button, kit info licence line). On-device visual check of the About/kit-info UI remains a manual check for Todd. |  |
| 5 | kitbuilder + checked-in assets/kits/**/*.gspeak carry licence guitar-speech-content-1 without changing audio bytes; local gates pass | pass | test: scripts/tests/test_content_licence_policy.py > test_bundled_kit_manifests_use_guitar_speech_content_licence |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 2, minor 2, nit 0

## Fixed

- Review r1 (f2, f6, f7, f8; 2 major, 2 minor): kit licence now follows the audio. kit_builder forces the canonical licence and keeps the original `sourceLicence`; "save a copy" carries the licence over, so a copied built-in kit still can't be shared; plain-language share-block message; one shared licence constant.
- Added `assets/legal/content-licence.md` to the execution plan's Files likely touched (Approach step 4 requires it); later restored the plan to the approved text at the owner's direction.
- Removed a stale git index lock from an earlier run before the final checkpoint commit.

## Found, not fixed

- left as-is (minor): product name reads "Guitar Speech" in the licence and new strings, but the About screen says "Guitar Speak" (f1).
- left as-is (minor): full licence opens as raw markdown in a single alert box (f3).
- left as-is (minor): kit info shows the raw identifier `guitar-speech-content-1` (f4).
- left as-is (minor): the full licence opens from a separate "Read content licence…" menu item next to "About this kit…", not from inside the kit info view (f5).
- left as-is (nit): a kitbuilder comment points to `assets/licences` where the files live in `assets/legal/` (f7).
- Scope soft gate keeps flagging two planned files (see Verdicts).

## Noticed, pre-existing

- Duplicate clone-then-set-sourceLicence block in `carryLicenceFrom` / `setShippedLicence` (f2, round 2).
- A test inspects `copy.extra.getDynamicObject()` directly instead of only observable behaviour (f6, round 2).
- SungDirectPath timing flake, tracked by gds-028.

## Conflicts for you to decide

none

## Declined as out of scope

none

## Soft gates

Preview skipped because preview is off.

## How to try it

```text
git fetch && git checkout factory/gds-025-k01-content-licence-policy
true
```

There is no dev URL because this is a native JUCE app. Build the configured standalone target, then inspect Settings → About and a bundled kit’s information/share actions. Criteria 1, 2, and 5 are covered by `scripts/tests/test_content_licence_policy.py`; criterion 3 is covered by the manifest regression test in `guitar_dsp_tests`.

Lawyer review of `docs/legal/content-licence.md` remains required before public launch.
