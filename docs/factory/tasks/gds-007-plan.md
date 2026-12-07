# B02: Name and trademark check (Guitar Speech, Fret Bard)
Card: gds-007 · Project: guitar-dsp · Lane: express (one research document, no risky surfaces) · Type: research

## Intent

Produce the dated name and trademark research report specified by `docs/plans/B02-name-check.md`, covering Guitar Speech and Fret Bard before the rename lands. The report is research, not legal advice, and does not select replacement names.

## Acceptance criteria
1. `docs/research/name-check-2026-12.md` covers, separately for Guitar Speech and Fret Bard, exact-match App Store iOS/Mac and Google Play apps (store, developer, link), live USPTO trademarks and close variants in classes 9 and 41 (owner, class, status, link), similar music/software names, social handle availability for Instagram, TikTok, YouTube and X, Fret Bard `.com` domain status, and a one-line risk rating of clear, some risk, or conflict.
2. Every reported finding in `docs/research/name-check-2026-12.md` has a dated, direct source link; inaccessible or unverifiable sources are explicitly marked as unchecked rather than guessed.
3. `docs/research/name-check-2026-12.md` contains the required sections `Question`, `Summary`, `Findings`, `Recommendation`, `Sources` and `Open questions`, and gives a short recommendation for each name.

## Approach

1. Read the source plan and confirm the research date is 2026-12; record the actual check date in the report if it differs.
2. Search Apple App Store listings for iOS and Mac, Google Play, general web results focused on music/software, and social platforms for exact names and meaningful close variants. Record exact matches with store, developer, URL and date checked; distinguish no-result searches from unavailable services.
3. Search the current USPTO trademark search service for exact names and close variants, focusing on software class 9 and entertainment/education class 41. Record owner, serial/registration when shown, classes, live/dead or other displayed status, URL and date; state when a result cannot be verified.
4. Check `fretbard.com` and record the observed domain status and source/date. Do not buy domains, handles or trademarks.
5. Write the report with the required headings, a separate findings and recommendation subsection for each name, direct links beside findings, a compact source list, and explicit open questions for legal review or follow-up checks.

## Files likely touched

- `docs/research/name-check-2026-12.md`

## Out of scope

- App, plugin, iPhone, website or documentation rename work; that belongs to B03 and later plans.
- Trademark filing, legal clearance opinions, domain or social-handle purchases; the source plan assigns filing to L03 and reserves decisions for Todd.
- Changes to `docs/plans/README.md`, the B02 source plan, CI, tests, configuration, or remote services.

## Environment and setup

none

## Risks

- Store, trademark, social and domain results change over time or may be region/login dependent; each check must carry its date and an explicit source or an unchecked note.
- Search results are not legal clearance; the report must preserve uncertainty and leave the final launch decision to Todd.

## Plan review

Reviewer: claude (round 0)
No findings.

## Open questions

none
