# gui-002 — factory report
Card: gui-002 · Branch: `factory/gui-002-b03-preflight-inventory-app-bundle-id-an` · Lane: express · Preview: not available

## What changed and why

Created the B03 preflight inventory for `gds-008`. It records all 133 matches from the exact search plus 15 supplemental lowercase/hyphen compatibility/content references, approved bundle/display values, persistence and install locations, and names intentionally deferred to F06. No product code, configuration, existing documentation, installed app, user data, or bundled content was changed.

## What to check

- [ ] Confirm the complete exact-search and supplemental tables are useful input for `gds-008`.
- [ ] Confirm D40–D42/D44 and stable serialized-ID/content exceptions are preserved.
- [ ] Confirm the one-time data-folder move and old AU cleanup/rescan notes are clear.

Research artifact: `docs/research/gui-002-b03-rename-inventory.md` (latest research commit on this branch).

## Verdicts

| Gate | Verdict | Round | Notes |
|---|---|---|---|
| push | pass | 0 | Local delivery preparation passed; latest ledger note `432b25648d18b9020bb96e89bdeba3c6e819d823`. |
| risk | pass | 0 | Low risk: no risk signals. |
| blind-tests | pass | 0 | No blind tests required for this research card. |
| preview | skipped | 0 | Preview is off for this project. |

## Fixed

- Added the explicit D42 no-migration decision, one-time folder move, and accepted old-data loss.
- Corrected the JUCE iPhone app ID versus AUv3 extension ID and added the approved Mac AUv2 component ID.
- Added an explicit F06 handoff list and a statement of the research card's no-change boundary.

## Found, not fixed

none

## Conflicts

none

## Declined

none

## Noticed, pre-existing

none

## Blind tests

Blind tests: off

## Break-it

Break-it: off

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| push | hard | pass | 0 | 432b25648d18b9020bb96e89bdeba3c6e819d823 |
| risk (optional) | soft | pass | 0 | low: no risk signals |
| blind-tests (optional) | hard | pass | 0 |  |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | The report `docs/research/gui-002-b03-rename-inventory.md` contains the required sections `Question`, `Summary`, `Findings`, `Recommendatio… | not-run | — |  |
| 2 | The report records every tracked match from the exact B03 search command on local `main` (`grep -rn "Guitar Speak\\\|guitarspeak\\\|GuitarSpe… | not-run | — |  |
| 3 | The report separately inventories app/product settings and approved target values: CMake Mac and iOS bundle IDs, SwiftUI lab bundle ID and … | not-run | — |  |
| 4 | The report maps persistence and install locations, including Application Support, logs, caches, iPhone container/Files paths, and the old-c… | not-run | — |  |
| 5 | The report gives `gds-008` an actionable implementation checklist and an explicit F06 handoff list for internal names, while confirming tha… | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing

## How to try it

```sh
git checkout factory/gui-002-b03-preflight-inventory-app-bundle-id-an
true
```

There is no preview URL or app/dev server for this research artifact. Read `docs/research/gui-002-b03-rename-inventory.md` and compare its recorded commands with the approved B03 plan.
