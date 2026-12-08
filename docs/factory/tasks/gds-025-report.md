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
| flaky-test (optional) | fail | 0 | Earlier fail-then-pass timing flake; tracked in gds-028. |
| blind-tests | pass | 5 | No blind-test changes. |
| test-integrity | pass | 5 | |
| scope (soft) | fail | 5 | Factory scope checker still reports the legal docs, packaged copy, kit manifests, generators, UI, and tests as unplanned despite the authored plan naming the work and the execution plan now listing `assets/legal/content-licence.md`. |
| references | pass | 5 | |
| dependencies | pass | 5 | |
| self-check | pass | 5 | Full Release plus ASan/UBSan; 1,308.009s of 14,400s budget. A prior fresh full run also passed in 1,947.597s. |
| push | pass | 0 | Prepared locally at `6e0e224`. |
| preview | skipped | 0 | Preview is off for this native project. |

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---:|---:|---|
| flaky-test (optional) | soft | fail | 0 | Flaky fail-then-pass during an earlier self-check; quarantined in gds-028. |
| blind-tests (optional) | hard | pass | 5 | |
| test-integrity (optional) | hard | pass | 5 | |
| scope (optional) | soft | fail | 5 | See Verdicts; this is a factory scope-observer finding. |
| references (optional) | hard | pass | 5 | |
| dependencies (optional) | hard | pass | 5 | |
| self-check | hard | pass | 5 | `requested=full effective=full changed=30`; full Release plus ASan/UBSan. |
| push | hard | pass | 0 | `6e0e2247454dc7bab17ae6c0dcb77b8a43ed0083`. |
| preview (optional) | soft | skipped | 0 | Preview is off. |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | Content licence summary and full draft terms | not-run | Covered by focused policy test and manual check. | |
| 2 | Incoming-content allowlist, blocklist, and ledger fields | not-run | Covered by focused policy test. | |
| 3 | Optional manifest licence round-trip | not-run | Covered by `guitar_dsp_tests` manifest regression test. | |
| 4 | About, kit info, packaged full text, and share behavior | not-run | Manual standalone/AU/iPhone checks listed above. | |
| 5 | Kitbuilder and bundled kit canonical licence metadata | not-run | Covered by focused policy test and archive byte-preservation check. | |

## Fixed

- Added `assets/legal/content-licence.md` to the execution plan’s Files likely touched list because Approach step 4 explicitly requires that packaged copy.
- Re-ran the full Release and ASan/UBSan self-check after reconciliation and after rebasing onto local `main`; both passed.

## Found, not fixed

- Scope observer continues to flag the authored K01 files as unplanned. This is a factory scope-checker issue; the approved plan names the files and the execution plan now includes the packaged legal path.

## Noticed, pre-existing

- The earlier `SungDirectPath` timing flake is tracked by gds-028 and was not changed here.
- The test runner reports slowest tests as unavailable because it emitted no parseable per-test durations.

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
