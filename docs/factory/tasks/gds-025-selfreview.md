# gds-025 self-review

## Lifecycle

The change adds no process, file watcher, lock, or temporary runtime resource. The manifest migration uses temporary
archives during authoring only; no temporary file is part of the commit. The app reads the packaged document on demand.

Conclusion: no lifecycle leak introduced.

## Concurrency

Licence metadata is ordinary pack state serialized through the existing `Pack::toVar`/`fromVar` path. The UI action is
message-thread-only like the existing share and alert actions. The checked-in archives are immutable app assets.

Conclusion: concurrent audio/UI callers do not share new mutable state.

## Hangs and timeouts

The implementation adds no spawn, network call, or wait. Loading the bundled text is a bounded local file read and is
only initiated by a user action (the About button or the kit menu item), both on the message thread.

Conclusion: no new unbounded operation.

## Stale state

The canonical `licence` value is written by all checked-in kit manifests and the kitbuilder. Incoming rights remain in
the separate unknown-field-preservation path as `sourceLicence`. No generated build output or fixture is included.

Conclusion: old manifests remain readable, and stale source rights are not confused with shipped rights.

## Config source

The full text is resolved through `AssetLocator` from `assets/legal/content-licence.md`, which is copied by the existing
runtime asset step for standalone, AU, and iPhone paths. No new environment variable or service is used.

The packaged copy and `docs/legal/content-licence.md` are two files; `test_packaged_content_licence_matches_the_docs_copy`
fails if they drift. Verified the Release standalone bundle contains `Resources/assets/legal/content-licence.md`.

Conclusion: packaging follows the repository's existing asset-root configuration.
