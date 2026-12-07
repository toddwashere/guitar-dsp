# Decisions

Numbered decisions that plans and agents rely on. Agents don't change these; they propose changes in a PR description and Todd decides. Numbering continues the D-numbers of `docs/superpowers/specs/2026-12-01-mobile-port-design.md` (D1–D24).

| # | Decision | Date |
|---|---|---|
| D25 | **Two apps.** Guitar Speech (when you're playing: looper, effects rigs, Speak Kits, Sing/Talk/Synth, talking guitar and talk box, set mode, plugin) and Fret Bard (when you're growing: songwriting notebook, practice and coaching, games, theory). | 2026-12-06 |
| D26 | **Rename Guitar Speak to Guitar Speech** (Todd owns the domain; "Guitar Speak" has other uses online). The file type stays `.gspeak`; "Speak Kit" stays. | 2026-12-06 |
| D27 | **Shared by default.** Logic lives in shared modules; apps pick features with a per-app switch list. Share UI components, not whole screens; each app has its own screens and theme. | 2026-12-06 |
| D28 | **Targets:** iOS, Mac, Windows, Android with the JUCE UI; web with a web UI plus the core compiled to WebAssembly (no JUCE on web). Order: iOS, Mac, Windows, Android, web. | 2026-12-06 |
| D29 | **Core is plain portable C++** (at most JUCE audio basics and DSP), with platform services injected; a C API later for WebAssembly, Android and game engines. | 2026-12-06 |
| D30 | **Music theory:** facts as versioned JSON, logic in `core/theory`; start from helpcalc.com's tested TypeScript library, share its tables as JSON first, port the logic to C++ with shared test vectors, run it on the web via WebAssembly. | 2026-12-06 |
| D31 | **No backend yet.** Ship the apps working first; accounts, sync and servers come later. Kits stay bundled in the app. | 2026-12-06 |
| D32 | **Web stack when needed:** TypeScript (Next.js, Tailwind, shadcn) for web app and admin; a batteries-included backend (e.g. Supabase) plus a small TypeScript API; one OpenAPI contract. | 2026-12-06 |
| D33 | **AI in tiers:** on-device model where available, then our backend proxy, then off. Never ship an AI API key in an app. | 2026-12-06 |
| D34 | **Content licence (proposed, K01):** content stays ours; users may use it in their own music, recordings and shows royalty-free, but not redistribute or resell the kits, captures or rigs. Sources stay CC0 or CC-BY with credits; no share-alike or non-commercial sources. | 2026-12-06 |
| D35 | **Tone:** drive and amp tone from NAM captures we own or commission (never captures of modelers or plugins); modulation, delay and reverb as classic DSP; IRs for cabinets and rooms; no GPL code in the apps. | 2026-12-06 |
| D36 | **Coaching claims only what can be measured** (timing against the app's click, single-note pitch and bends, change speed, presence of the expected chord). Detection quality is tracked with a labeled benchmark. | 2026-12-06 |
| D37 | **Plans live in this repo** (`docs/plans/`). Todd reviews plans up front. Each plan is one short-lived branch and PR; agents watch their own CI; a second agent reviews; once CI is green and the review approves, an agent squash-merges into `main`. Merge often; revert fast if `main` breaks. | 2026-12-06 |
| D38 | **Large binaries go through Git LFS** from now on; no history rewrite. Generated files are committed only when their content changes. | 2026-12-06 |
| D39 | **CI covers the Mac build and tests.** iPhone builds are checked by hand until CI runners have Xcode 27. | 2026-12-06 |
