# B02: Name and trademark check (Guitar Speech, Fret Bard)

**Status:** Ready
**Roadmap item:** B02 · **Size:** S · **App:** Guitar Speech, Fret Bard
**Depends on:** none · **Branch:** `B02-name-check`

## Goal

A short written check that "Guitar Speech" and "Fret Bard" are usable as app names before the rename lands everywhere: no existing App Store app, live trademark or obvious product with the same name in music software.

## Context

- D26 (Guitar Speech), D25 (Fret Bard as the second app). Todd owns guitarspeech.com.
- This is a research task for an agent with web search. It is not legal advice; Todd decides whether to involve a lawyer (L03 later covers registration).

## Decisions already made (don't re-decide)

- The names are chosen; this plan reports risks, it doesn't pick new names.

## Scope

**In:** App Store (iOS and Mac) and Google Play searches; USPTO trademark search (TESS / Trademark Search) for both names and close variants in classes 9 (software) and 41 (entertainment/education); web search; social handles (Instagram, TikTok, YouTube, X); .com domain for Fret Bard.
**Out:** filing trademarks (L03); buying domains or handles.

## Requirements

1. `docs/research/name-check-2026-12.md` with, for each name: exact-match apps found (store, developer, link), live trademarks found (owner, class, status, link), similar names worth noting, social handle availability, Fret Bard domain status, and a one-line risk rating (clear / some risk / conflict).
2. Every finding has a link. No guessing: if a source can't be checked, say so.
3. A short recommendation per name (e.g. "Guitar Speech looks clear in software; grab the handles").

## Interfaces and files

Create: `docs/research/name-check-2026-12.md`.

## Tasks

- [ ] 1. Search the stores and the USPTO database; search the web for both names in music and software.
- [ ] 2. Check social handles and the Fret Bard domain.
- [ ] 3. Write the report; run `scripts/ci/local.sh --quick` (or skip if F03 hasn't landed; docs only).

## Acceptance criteria

- [ ] Report covers every item in requirement 1, with links and dates checked.

## Manual checks (for Todd)

- Read the report; decide whether to grab handles now and whether to ask a trademark lawyer before launch.

## Risks and notes

- Search results change; the report records the date of each check.

## Open questions

(none yet)
