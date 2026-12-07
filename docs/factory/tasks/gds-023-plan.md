# Fix TTS prewarmer duplicate synthesis during an in-flight request
Card: gds-023 · Project: guitar-dsp · Lane: express (small, no risky surfaces) · Type: feature

## Intent

Make `TTSPrewarmer::enqueue()` idempotent while a key is actively being synthesized, so a second request cannot schedule a duplicate synthesis before the first result is cached.

## Acceptance criteria
1. A key enqueued again after the worker has taken it but before synthesis completes is synthesized exactly once, and the first result remains retrievable through the public prewarmer API.
2. Existing idempotency for cached success and failure results remains unchanged.

## Criteria tests
| # | Test |
|---|---|
| 1 | tests/unit/audio/test_tts_prewarmer.cpp > TTSPrewarmer: duplicate enqueue during in-flight synthesis does not re-synthesize |
| 2 | tests/unit/audio/test_tts_prewarmer.cpp > TTSPrewarmer: duplicate enqueue does not re-synthesize |
| 2 | tests/unit/audio/test_tts_prewarmer.cpp > TTSPrewarmer: synthesize failure caches nullptr (no retry loop) |

## Approach

1. Extend `TTSPrewarmer`'s synchronized bookkeeping with an in-flight key set. In `workerMain()`, move the dequeued key into that set while still holding `mu_`, before releasing the lock to call `source_.synthesize()`.
2. Update `enqueue()` to treat keys in the in-flight set like queued or cached keys and return without appending a duplicate request.
3. Remove the key from the in-flight set and cache the synthesis result in the same locked completion section, then notify waiters as today. Preserve the existing failure-cache behavior (`nullptr` is still a cached result) and shutdown/join behavior.
4. Add a deterministic regression test using a synchronized fake source: block the first synthesis after it starts, enqueue the same key again while blocked, release synthesis, and assert one call plus a retrievable clip. The fake's gate uses bounded waits and an RAII release guard so an assertion failure cannot leave the worker permanently blocked during destruction. Keep the existing queued/cached success and failure coverage.

This changes no configuration, CI, authentication, authorization, migration, or dependency behavior.

## Files likely touched

- `src/audio/TTSPrewarmer.h`: declare synchronized in-flight bookkeeping.
- `src/audio/TTSPrewarmer.cpp`: reserve and release in-flight keys around synthesis and reject duplicate enqueue requests.
- `tests/unit/audio/test_tts_prewarmer.cpp`: add the deterministic in-flight duplicate regression.

## Test strategy

- 1: strict — prevents a caller racing with an active synthesis from causing duplicate TTS work and potentially repeated side effects or latency.
- 2: test-after — prevents regressions in the existing queued and cached success/failure idempotency contract.

## Test changes


## Dependencies


## Reference exceptions


## Out of scope

- No changes to `ITTSSource` implementations, TTS clip formats, caller retry policy, or prewarmer behavior across multiple prewarmer instances; those are separate concerns and are not needed to close the in-flight duplicate race.

## Environment and setup

none

## Risks

- The in-flight set must be updated under the same mutex as the queue and cache; otherwise the regression remains timing-dependent. The synchronized fake source makes the race boundary deterministic.
- The worker must erase the in-flight marker even when synthesis returns failure, so failed keys remain represented by the cache and are not retried.
- The regression fake must always release its synthesis gate and use bounded waits, so a failed assertion cannot hang the test process while `TTSPrewarmer` joins its worker.

## Plan review

Reviewer: claude (round 0)
- [minor] Criterion 2 claimed queued-key coverage without a mapped queued-key test → changed: narrowed criterion 2 to cached success/failure idempotency; queued behavior remains untouched by the production change.
- [minor] A blocked fake source could deadlock teardown after an assertion failure → changed: required bounded fake waits and an RAII gate-release guard in the regression test.

## Open questions
