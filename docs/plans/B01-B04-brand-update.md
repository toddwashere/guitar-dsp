# B01 + B04: Brand update to Guitar Speech (docs and wordmark)

**Status:** Ready
**Roadmap items:** B01, B04 · **Size:** S · **App:** Guitar Speech
**Depends on:** none · **Branch:** `B01-brand-update`

## Goal

Every brand reference in the repo says Guitar Speech, and the wordmark assets read "Guitar Speech", so the code rename (B03) and anything new start from one name.

## Context

- D26: the name is Guitar Speech; the file type stays `.gspeak`; "Speak Kit" stays. Domain: guitarspeech.com (owned by Todd).
- Brand guide: the Guitar Speech project doc `claude/brand-guide.md` (outside the repo) and brand assets in `assets/brand/` (app icon sources, README, Icon Composer layers).
- The app icon is the Talking Pick (no text), so it does not change. Header logo in the app: "T07 Tilted Talker" beside the title.

## Decisions already made (don't re-decide)

- D26 (name), D42 (user-facing names now, internal names in F06).
- Taglines stay: "Make your guitar speak." "One guitar. Many voices." "Pluck a word." "Every note has something to say." "Your guitar, in disguise."
- Wordmark type: Bricolage Grotesque ExtraBold, -2% tracking (brand guide).

## Scope

**In:** `assets/brand/` docs and wordmark files; repo docs that describe the brand; a short brand note in `docs/`.
**Out:** code and app strings (B03); app icon (unchanged); landing page (B05, later).

## Requirements

1. `assets/brand/README.md` and any brand docs in the repo use "Guitar Speech" and mention the rename and the domain.
2. Wordmark files (SVG master plus the PNG sizes the app uses, if any) are regenerated with the text "Guitar Speech" in Bricolage Grotesque ExtraBold, -2% tracking, in the brand colours. If the app draws the title as text instead of an image, note that for B03.
3. `docs/brand-name.md` (short): the name, why it changed (domain owned; the earlier name has other uses online), what keeps the old word (`.gspeak`, Speak Kit), and the taglines.
4. The project brand guide (`claude/brand-guide.md`, edited in the Claude project, not in the repo) gets the same change; the PR says this was done or that it needs doing.

## Interfaces and files

Modify: `assets/brand/**` (docs, wordmark SVG/PNGs). Create: `docs/brand-name.md`.

## Tasks

- [ ] 1. `grep -ri "guitar speak" assets/brand docs --include=*.md` and update brand docs (not historical specs/plans in `docs/superpowers/`: those stay as written).
- [ ] 2. Regenerate the wordmark files; check the font licence allows embedding in app assets (Bricolage Grotesque is under the SIL Open Font License).
- [ ] 3. Write `docs/brand-name.md`.
- [ ] 4. Run `scripts/ci/local.sh --quick` (or the AGENTS.md §3 commands if F03 hasn't landed).

## Acceptance criteria

- [ ] No current brand doc or wordmark in `assets/brand/` uses the earlier name (historical docs excepted).
- [ ] Wordmark renders correctly on Stage Black and on Bone backgrounds (PNG previews in the PR).

## Manual checks (for Todd)

- Look at the new wordmark next to the Talking Pick icon.

## Risks and notes

- Keep old wordmark files only if something still references them; otherwise replace.

## Open questions

(none yet)
