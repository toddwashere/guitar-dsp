# F08: Platform interfaces

**Status:** Ready
**Roadmap item:** F08 · **Size:** M · **App:** Infra
**Depends on:** F06 (can run alongside F07 after F07b) · **Branch:** `F08-platform-interfaces`

## Goal

Everything that differs by platform (where files live, logging, ML inference, TTS, speech-to-text, the language model, HTTP, mic capture) is reached through an interface, and each platform plugs in its versions at startup. Core code never asks "which platform am I on?", so Windows, Android and the web can be added later without touching core.

## Context

- Existing interfaces: `ITTSSource`, `ITranscriber`, `ILlmClient`, `IHttpTransport`, `IMicCapture`, `IVocoder`; fallbacks (`FallbackLlmClient`) and stubs (`*Stub.cpp`) for iOS.
- After F06, Apple/Mac-only implementations live in `platform/apple/` and `platform/mac/`.
- Paths today: `AssetLocator`, `PluginLogger` (logs in `~/Library/Logs`), `AppPreferences`, `PackStore` folder logic; B03 introduced one product-name constant for folder paths.
- D28 (targets), D29 (portable core, injected services), D33 (AI in tiers).

## Decisions already made (don't re-decide)

- Services are injected at startup; no `#ifdef` for platforms inside `core/` (the layout check enforces no Apple headers in core).
- No purchases, accounts or sync interfaces yet (D31).

## Scope

**In:** new interfaces `IPlatformPaths`, `ILogger`, `IInferenceBackend`; a `PlatformServices` bundle and one factory per platform (Mac, iOS); moving existing `#ifdef GUITAR_DSP_IOS` / `__APPLE__` choices out of core into the factories; tests with fake services.
**Out:** new platforms (Windows, Android, web), new AI providers, behaviour changes.

## Requirements

1. `IPlatformPaths`: app data folder, kits/packs folder, songs/takes folder, caches, logs, bundled resources, temporary files; implemented for Mac (Application Support, Logs, Caches under "Guitar Speech") and iOS (app container).
2. `ILogger`: levels, non-allocating fast path safe to call from non-audio threads; the audio thread never logs directly (it posts to a queue). Mac and iOS implementations write where they do today.
3. `IInferenceBackend`: load a model, run inference off the audio thread; Mac implementation wraps the current ONNX/RAVE path; iOS returns "not available" for now (Core AI later).
4. `PlatformServices` holds every platform interface (paths, logger, inference, TTS sources, transcriber, LLM chain, HTTP, mic capture); `createPlatformServices()` exists per platform in `platform/mac` and `platform/ios` (shared Apple parts in `platform/apple`).
5. The engine and services (F07) receive `PlatformServices` at construction; no core file includes a platform header or checks platform macros (the layout check from F06 is extended to macros).
6. Fake implementations in `tests/fakes/` let core tests run without real files, network or devices.

## Interfaces and files

Create: `core/platform/IPlatformPaths.h`, `ILogger.h`, `IInferenceBackend.h`, `PlatformServices.h`; `platform/mac/MacPlatformServices.*`, `platform/ios/IosPlatformServices.*`, `platform/apple/*` shared parts; `tests/fakes/*`.
Modify: `AssetLocator`, `PluginLogger`, `AppPreferences`, `PackStore`, RAVE/ONNX glue, the app's startup code, `scripts/ci/check_layout.py`.

## Tasks

- [ ] 1. List every platform `#if`/`#ifdef` and Apple include outside `platform/` (table in the PR).
- [ ] 2. Add the interfaces and fakes, with tests.
- [ ] 3. Implement Mac and iOS factories by moving existing code; switch callers to the interfaces.
- [ ] 4. Extend the layout check to platform macros in `core/`.
- [ ] 5. Full local CI; build the iPhone JUCE target by hand.

## Acceptance criteria

- [ ] No platform macro or Apple include in `core/` (layout check passes).
- [ ] Core tests run with fakes only.
- [ ] Mac app, AU and iPhone build behave as before (files, logs, AI fallbacks, TTS).

## Manual checks (for Todd)

- Mac: kits and songs still appear; Ask the AI still works (Apple first, then Claude, then Ollama).
- iPhone: kits load; logs/diagnostics still show.

## Risks and notes

- `PluginLogger` is used widely; keep a compatible wrapper while callers move.

## Open questions

(none yet)
