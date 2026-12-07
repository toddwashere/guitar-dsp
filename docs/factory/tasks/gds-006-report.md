# B01, B04: Brand update: docs and wordmark — factory report
Card: gds-006 · Branch: `factory/gds-006-b01-b04-brand-update-docs-and-wordmark` · Lane: full · Preview: not available

## What changed and why
The repository now presents Guitar Speech as the current product name, with a short rename note and updated brand-asset guidance. A deterministic outlined Guitar Speech wordmark and Stage Black/Bone previews were added using the approved palette and Bricolage Grotesque ExtraBold metadata. The external Claude project guide was not edited by this repository card; the app header remains text-drawn and is reserved for B03.

## What to check
- [ ] Review the Guitar Speech wordmark on both the Stage Black and Bone PNG previews.
- [ ] Look at the wordmark next to the unchanged Talking Pick icon.
- [ ] Confirm the retained `.gspeak`, Speak Kit, and approved tagline wording in the brand note.
- [ ] Update the external `claude/brand-guide.md` in the Claude project if it has not already been updated.

## Verdicts
| Gate | Verdict | Round | Notes |
|---|---|---:|---|
| blind-tests | pass | 3 | No affected blind tests. |
| test-integrity | pass | 3 | |
| scope | pass | 3 | Brand docs and assets only. |
| references | pass | 3 | |
| dependencies | pass | 3 | |
| self-check | pass | 3 | Full Release plus ASan/UBSan suite; 1332.965s, no retries. |
| evals | pass | 0 | No affected eval cases. |
| push | pass | 0 | Prepared for local delivery; nothing sent to GitHub. |

## Fixed
none

## Found, not fixed (with reasons)
- The self-check runner observed one fail-then-pass flaky command and quarantined it under gds-023; the final full checkpoint passed without retry. This is unrelated to the brand-only diff.

## Conflicts for you to decide
none

## Declined as out of scope
- Runtime strings and the text-drawn app header remain for B03.
- Other current product-name references in `README.md` and `docs/au-logic-setup.md` remain for B03; presentation scripts and historical plans remain unchanged by design.
- The Talking Pick icon and the external Claude project guide were not edited in this repository card.

## Noticed, pre-existing
- The host could not provide parseable per-test durations, so Fabrica reported slowest tests as unavailable.
- Fabrica's fixture cleanup reported that `ps` process discovery was unavailable on this host; the official self-check still completed and passed.

## Soft gates
preview: skipped (preview is off)

## How to try it
`git checkout factory/gds-006-b01-b04-brand-update-docs-and-wordmark`, then review `assets/brand/wordmark/guitar-speech.svg`, `assets/brand/wordmark/guitar-speech-stage-black.png`, and `assets/brand/wordmark/guitar-speech-bone.png`. There is no dev server. Acceptance criteria 1–3 are documented-content and visual checks; the local verification command was the configured full Release plus sanitizer test command.

## Verification evidence

Trust: 60/100 (Medium) · gates 40/40 · criteria 0/30 · review 20/20 · coverage 0/10 (informational, not a gate)

### Checks

| Gate | Kind | Verdict | Round | Note |
|---|---|---|---:|---|
| flaky-test (optional) | soft | fail | 2 | Flaky fail-then-pass was quarantined in gds-023. |
| blind-tests (optional) | hard | pass | 3 | |
| test-integrity (optional) | hard | pass | 3 | |
| scope (optional) | soft | pass | 3 | |
| references (optional) | hard | pass | 3 | |
| dependencies (optional) | hard | pass | 3 | |
| self-check | hard | pass | 3 | Full Release plus ASan/UBSan; 1332.965s. |
| push | hard | pass | 0 | Local branch prepared. |
| preview (optional) | soft | skipped | 0 | Preview is off. |

### Acceptance criteria

| # | Criterion | Verdict |
|---|---|---|
| 1 | Current brand docs and the new brand note use Guitar Speech and preserve the retained terms and taglines. | met by content review |
| 2 | Outlined SVG wordmark and Stage Black/Bone previews use the approved font metadata and palette. | met by asset review |
| 3 | External guide status and the text-drawn B03 header handoff are recorded above. | met by report |

### Coverage
Changed-line coverage: not measured

### Review
Open findings: none. The project uses yolo gates; independent review is performed by local delivery's pre-merge guard.

### Gaps
- `verify.json`: not applicable to this low-risk documentation/artwork card.
- `review-state.json`: not applicable; no separate reviewer stage under yolo gates.

Blind tests: off
Break-it: off
