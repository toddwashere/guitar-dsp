# Q05: Crash reports and diagnostics behind a swappable interface

**Status:** Approved
**Roadmap item:** Q05 · **Size:** S · **App:** Both
**Depends on:** F08 (platform interfaces) · **Branch:** `Q05-diagnostics`

## Goal

When the app or plugin crashes or misbehaves for a tester, we find out what happened, using each platform's own crash tools behind one interface, so Windows and Android can plug in their own reporter later without touching shared code.

## Context

- F08 adds `PlatformServices` with `IPlatformPaths`, `ILogger` and `IInferenceBackend`, plus fakes. This plan adds a diagnostics service the same way.
- Apple gives crash reports for TestFlight and App Store builds (TestFlight feedback, Xcode Organizer), and MetricKit delivers crash, hang and CPU/disk diagnostics to the app.
- **Plugins are guests in someone else's app** (Logic, GarageBand, AUM). A plugin must not install crash handlers there: it would catch the host's crashes and can break the host. AUv3 extensions run in their own process, and Apple's crash reports still cover them; inside hosts we only log.

## Decisions already made (don't re-decide)

- D61 (Todd, 2026-12-07): **swappable behind an interface.** Apple: built-in crash reports plus MetricKit, no third-party SDK. Windows and Android get their own implementations later (for example Sentry or Crashpad), chosen then.
- D61: no usage analytics in the beta.
- No data leaves the device unless the user sends it (TestFlight feedback or the "Send diagnostics" share sheet).

## Scope

**In:** `IDiagnostics` interface; Apple implementation (MetricKit subscriber in the standalone app; log-only in plugin role); a rolling local log file via `ILogger`; breadcrumbs (mode, kit, rig, audio route changes, dropouts); "Send diagnostics" in Settings (share sheet with the last logs and MetricKit payloads); a fake for tests.
**Out:** third-party SDKs, analytics, server-side collection, Windows/Android implementations.

## Requirements

1. `core/services/IDiagnostics.h`: `breadcrumb(category, message)`, `nonFatal(error, context)`, `setContext(key, value)`, `collectReport() -> files`. Real-time safe to call from the audio thread for breadcrumbs (lock-free queue, written by a background thread), never allocating on the audio thread.
2. Apple implementation (`platform/apple/AppleDiagnostics`): MetricKit subscriber in the standalone app saves payloads to the app's diagnostics folder; plugin role: no MetricKit subscription and no signal handlers, log only.
3. Rolling log files (a few MB at most) in the App Group container so the app can include the plugin's recent logs in a report.
4. Audio dropouts and CPU overloads are counted and logged with the current mode/kit/rig.
5. Settings > Help > "Send diagnostics": shows what will be shared, then opens the share sheet (no automatic upload).
6. Breadcrumbs never contain recordings, typed AI questions or API keys (test).
7. Fake implementation for tests; selected through `PlatformServices` like F08's services.

## Interfaces and files

Create: `core/services/IDiagnostics.h`, `platform/apple/AppleDiagnostics.*`, `tests/services/diagnostics/*`.
Modify: `PlatformServices` factories, Settings > Help, audio callback dropout counter.

## Tasks

- [ ] Interface, fake, lock-free breadcrumb queue and log writer; tests including a no-allocation test on the audio thread.
- [ ] Apple implementation with MetricKit (standalone only) and plugin-role behaviour.
- [ ] Dropout/CPU counters; Send diagnostics flow; redaction test.

## Acceptance criteria

- [ ] Plugin role installs no crash handlers and no MetricKit subscriber (test on role flag).
- [ ] Redaction test passes; logs capped in size.
- [ ] Local gate passes; second-agent review approves.

## Manual checks (for Todd)

1. In a TestFlight build, Settings > Help > Send diagnostics: the share sheet shows the files; open them and check nothing private is in there.

## Risks and notes

- MetricKit delivers some payloads a day later; that's normal.

## Open questions

- None yet.
