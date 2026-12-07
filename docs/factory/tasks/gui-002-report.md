# gui-002 factory report

## What changed and why

Created the B03 preflight inventory for the later rename implementation. It records every tracked match from the exact B03 search, the supplemental lowercase/hyphen sweep, approved bundle/display values, persistence and install locations, and the names intentionally deferred to F06. No product code, configuration, existing documentation, installed app, user data, or bundled content was changed.

## What to check

- [ ] Confirm the complete exact-search table is useful input for `gds-008`.
- [ ] Confirm D40–D42/D44 and the stable-ID/serialized-content exceptions are preserved.
- [ ] Confirm the one-time data-folder move and old AU cleanup/rescan notes are clear.

## Commits

- `a14bae8 docs(research): gui-002 B03 rename inventory`
- Branch: `factory/gui-002-b03-preflight-inventory-app-bundle-id-an`
- Research artifact: `docs/research/gui-002-b03-rename-inventory.md`

## Verdicts

| Gate | Verdict | Notes |
|---|---|---|
| push | pass | Prepared locally at `a14bae85daa5c24565547cd150967f5bf8a2af81`. |
| preview | skipped | Preview is off for this project. |

## Fixed

none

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
| push | hard | pass | 0 | a14bae85daa5c24565547cd150967f5bf8a2af81 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

Research-card acceptance criteria are documented in `docs/research/gui-002-b03-rename-inventory.md`; no executable verification gate applies to this docs-only card.

### Coverage

Changed-line coverage: not measured

### Review

No review gate was required for this express research card.

### Gaps

- verify.json: missing (not required for research cards)
- review-state.json: missing (not required for express research cards)

## How to try it

```sh
git checkout factory/gui-002-b03-preflight-inventory-app-bundle-id-an
true
```

There is no preview URL and no app/dev server for this research artifact. Read `docs/research/gui-002-b03-rename-inventory.md` and compare its recorded commands with the approved B03 plan.
