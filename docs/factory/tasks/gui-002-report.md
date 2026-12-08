# gui-002 — factory report
Card: gui-002 · Branch: `factory/gui-002-b03-preflight-inventory-app-bundle-id-an` · Lane: express · Preview: not available

## What changed and why

Created the B03 preflight inventory for `gds-008`. It records the exact and supplemental name searches, approved product and bundle values, persistence/install locations, and the internal names deferred to F06. No product code, application configuration, existing documentation, installed app, user data, bundled content, or source plan was changed.

## What to check

- [ ] Confirm the exact-search and supplemental tables are complete and useful input for `gds-008`.
- [ ] Confirm D40–D42/D44, stable serialized-ID, and bundled-content exceptions are preserved.
- [ ] Confirm the manual data-folder move explicitly has no automatic migration or fallback.
- [ ] Confirm the old AU component cleanup and Logic rescan note are clear.

## Verdicts

| Gate | Verdict | Round | Notes |
|---|---|---|---|
| push | pass | 0 | Local delivery preparation passed at `de4a6a7cb35f7e32961a6e13e67bd063b75c3559`. |
| risk | pass | 0 | Low risk: no risk signals. |
| blind-tests | pass | 2 | No blind tests required for this research card. |
| premerge-review | fail | 1 | Historical review findings were corrected in the research report; this research card does not run a review stage. |
| preview | skipped | 0 | Preview is off for this project. |

## Fixed

- Made D42's no-migration decision explicit: only a one-time manual `mv` is documented, with no automatic migration, old-folder fallback, or compatibility lookup.
- Corrected the JUCE iPhone standalone ID versus the AUv3 extension ID and recorded the approved Mac AUv2 component ID.
- Added a consolidated F06 handoff list and the explicit no-change boundary required by the acceptance criteria.

## Found, not fixed (with reasons)

none

## Conflicts for you to decide

none

## Declined as out of scope

none

## Noticed, pre-existing

none

## Soft gates

Preview skipped because preview is off for this project.

## Blind tests

Blind tests: off

## Break-it

Break-it: off

## Verification evidence

Trust: 50/100 (Low) · gates 40/40 · criteria 0/30 · review 10/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| risk (optional) | soft | pass | 0 | low: no risk signals |
| premerge-review (optional) | hard | fail | 1 | reviewer=claude sha=913f742ba88f0db2bae981a65250cbcada4f42bd builder=codex mode=ordinary protected=[] findingsVersion=1 |
| blind-tests (optional) | hard | pass | 2 |  |
| push | hard | pass | 0 | de4a6a7cb35f7e32961a6e13e67bd063b75c3559 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | Required report sections are present. | not-run | — |  |
| 2 | Exact and supplemental tracked-reference inventories are recorded. | not-run | — |  |
| 3 | Product settings, bundle IDs, display names, AU codes, and document identifiers are recorded. | not-run | — |  |
| 4 | Persistence and install locations, cleanup, and no-migration decision are recorded. | not-run | — |  |
| 5 | The `gds-008` checklist, explicit F06 handoff, and no-change boundary are recorded. | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 3, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing

## How to try it

```sh
git checkout factory/gui-002-b03-preflight-inventory-app-bundle-id-an
true
```

There is no preview URL or app/dev server for this research artifact. Read `docs/research/gui-002-b03-rename-inventory.md` and compare its recorded commands with the approved B03 plan.
