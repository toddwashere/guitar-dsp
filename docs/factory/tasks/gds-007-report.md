# B02: Name and trademark check — factory report
Card: gds-007 · Branch: `factory/gds-007-b02-name-and-trademark-check` · Lane: express · Preview: not available

## What changed and why

Added the dated name-check research report for Guitar Speech and Fret Bard. It records the app-store, web, USPTO, social-handle, and domain checks, links each reported source, and calls out where dynamic sources could not be verified so the findings are not overstated.

## What to check

- [ ] Read `docs/research/gds-007-name-check.md` for the separate Guitar Speech and Fret Bard findings and risk ratings.
- [ ] Review the USPTO limitation and decide whether to run a browser-assisted clearance search or involve counsel.
- [ ] Reserve `fretbard.com` and the available-looking Fret Bard social handles if desired.
- [ ] Choose a distinct YouTube handle for Guitar Speech because `@guitarspeech` is occupied.

## Verdicts

| Gate | Verdict | Round | Notes |
|---|---|---|---|
| push | pending | — | Research card; no code or test gates required by the approved plan. |

## Fixed

none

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

The research workflow intentionally has no self-check, review, or verify gate. The required delivery gate is `push`.
