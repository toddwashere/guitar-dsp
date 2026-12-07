# B02: Name and trademark check — factory report
Card: gds-007 · Branch: `factory/gds-007-b02-name-and-trademark-check` · Lane: express · Preview: not available

## What changed and why

Added the dated name-check research report for Guitar Speech and Fret Bard at the guard-compliant card-scoped path. It records the app-store, web, USPTO, social-handle, and domain checks, links each reported source, and calls out where dynamic sources could not be verified so the findings are not overstated.

## What to check

- [ ] Read `docs/research/gds-007-name-check.md` for the separate Guitar Speech and Fret Bard findings and risk ratings.
- [ ] Review the USPTO limitation and decide whether to run a browser-assisted clearance search or involve counsel.
- [ ] Reserve `fretbard.com` and the available-looking Fret Bard social handles if desired.
- [ ] Choose a distinct YouTube handle for Guitar Speech because `@guitarspeech` is occupied.

## Verdicts

| Gate | Verdict | Round | Notes |
|---|---|---|---|
| push | pass | 0 | Prepared locally at `fd8ad9d`; research card has no code or test gates. |
| preview | skipped | 0 | Preview is configured off. |

## Fixed

- Added `docs/factory/tasks/gds-007-selfreview.md` with the required lifecycle,
  concurrency, hangs/timeouts, stale-state, and config-source checks for local
  delivery.

## Found, not fixed (with reasons)

- USPTO dynamic result rows could not be captured by the text-only research environment. The report links the official search and records this as an open human/browser-assisted check rather than asserting clearance.
- Instagram pages returned only the platform shell, so handle availability remains unverified there.
- Domain purchase and social-handle claims were intentionally not made; the plan excludes those external actions.

## Conflicts for you to decide

none

## Declined as out of scope

- Trademark filing or legal clearance opinion.
- Buying `fretbard.com` or registering social handles.
- App code, tests, plan-index changes, and remote service changes.

## Noticed, pre-existing

none

## Soft gates

Preview is not available; project preview is configured off.

## How to try it

This is a docs-only research card. To inspect the branch locally:

```bash
git fetch && git checkout factory/gds-007-b02-name-and-trademark-check
```

Read `docs/research/gds-007-name-check.md`. The acceptance criteria are the report coverage, dated direct links and explicit limitations, and the required section headings.

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---|---|
| risk (optional) | soft | pass | 0 | low: no risk signals |
| push | hard | pass | 0 | fd8ad9d61995a8378a7451b7f2dcab50f02c0ca5 |
| preview (optional) | soft | skipped | 0 | preview is off |

### Acceptance criteria

| # | Criterion | Verdict | Proof | Screenshots |
|---|---|---|---|---|
| 1 | `docs/research/gds-007-name-check.md` covers, separately for Guitar Speech and Fret Bard, exact-match App Store iOS/Mac and Google Play app… | not-run | — |  |
| 2 | Every reported finding in `docs/research/gds-007-name-check.md` has a dated, direct source link; inaccessible or unverifiable sources are e… | not-run | — |  |
| 3 | `docs/research/gds-007-name-check.md` contains the required sections `Question`, `Summary`, `Findings`, `Recommendation`, `Sources` and `Op… | not-run | — |  |

### Coverage

Changed-line coverage: not measured

### Review

- Open findings: blocker 0, major 0, minor 0, nit 0
- Fixed during review: blocker 0, major 0, minor 0, nit 0

### Gaps

- verify.json: missing
- review-state.json: missing
