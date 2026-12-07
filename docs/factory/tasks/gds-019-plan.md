# Fix the 7 C++ tests failing on main so the local CMake gate can pass
Card: gds-019 · Project: guitar-dsp · Lane: full (touches more than 3 files (5)) · Type: feature

## Intent

Make the full C++ test suite pass on `main`, in both the Release build and the Debug ASan/UBSan build, so card gds-002 (the local CMake test gate) can be re-run unchanged. Seven tests fail on `main` (`25c4606`) under `ctest`. Planning already traced each failure to a stale test, not a product bug. The fixes change test code only and keep every test's intent. No test is deleted or skipped (AGENTS.md section 4, rule 11).

## Intake notes
- Card type: feature
- Assumed (not asked): no question survived intake. The card names the 7 tests, the commit and the design-doc section to check, and forbids deleting or skipping tests. The repo answers the rest (see Approach).
- Assumed (not asked): the persisted `selectedModelId` default stays `ollama:llama3.2`, because commit `ceb2ed2` ("default LLM = ollama:llama3.2") changed it on purpose, and since commit `1405247` it no longer picks the AI that answers. `PluginProcessor::rebuildLlmClient()` builds the chain from `prefs_->aiOrder()`, `claudeModel()` and `ollamaModel()`. Design doc `docs/superpowers/specs/2026-12-01-mobile-port-design.md` section 26 (D26.2 and D26.3) sets those prefs, not `PluginStateData::selectedModelId`. So the test is wrong, not the code.

## Failure signatures (confirmed during planning)

Planning reproduced these from the `ctest` log of gds-002's clean checkout (`~/.fabrica/runs/gds-002/stream.jsonl`) and from the Release binary built from `main`:

| Test | Assertion | Root cause |
|---|---|---|
| `ClipBankPlayer anchor mode picks closest pitch within bankKey` | `test_clip_bank_player.cpp:225 CHECK(found)` is false | Commit `2f663af` lowered the `OnsetDetector` re-arm threshold from 0.02 to 0.010 (-40 dBFS). The second spike at sample 6000 arrives while the envelope is about exp(-6064/1440) ≈ 0.0148. That is above 0.010, so the detector has not re-armed. |
| `PhonemeSteppedTTSPlayer: second onset during Sustain → Coda then advance` | `test_phoneme_stepped_player.cpp:93` gives state `2 == 3` (Sustain, not Coda) | Same cause. After 3520 + 2000 silent samples the envelope is about 0.8·exp(-5520/1440) ≈ 0.017. That is above 0.010, so the second onset is ignored. |
| `AnthropicClient: POST to /v1/messages with required headers` | `test_anthropic_client.cpp:37 reply.error.empty()` is false | The fixture is read with a path relative to the working directory (`"tests/fixtures/ai/..."`). `ctest` runs from the build tree, so the file is empty there. The test passes when the binary runs from the repo root. |
| `OllamaClient: POST /api/chat with system role IN messages array` | `test_ollama_client.cpp:34`: reply text is `""` | Same relative fixture path. |
| `OllamaClient: listInstalledModels parses tags response` | `test_ollama_client.cpp:81`: `0 == 2` | Same relative fixture path. |
| `PluginState: new AI fields have correct defaults` | `test_plugin_state.cpp:28`: `"ollama:llama3.2" == "claude-haiku-4-5"` | The test predates `ceb2ed2`, which changed the default on purpose. |
| `PluginState: legacy JSON (pre-AI fields) loads with AI defaults` | `test_plugin_state.cpp:47`, same | Same. |

## Acceptance criteria
1. `ClipBankPlayer anchor mode picks closest pitch within bankKey` passes under `ctest` with the production `OnsetDetector` defaults. Its second onset still lands only after the detector has re-armed, and it still checks the 220 Hz `sung_eh` grain (~0.23).
2. `PhonemeSteppedTTSPlayer: second onset during Sustain → Coda then advance` passes under `ctest`. It still drives Sustain → Coda through a second onset, not through the 1.5 s max-sustain timeout, and then advances to syllable 1 on the third onset.
3. The AnthropicClient and OllamaClient tests read their JSON fixtures through `GUITAR_DSP_TEST_FIXTURES`, the absolute path the tests target already defines in `tests/CMakeLists.txt`. They pass under `ctest` whatever the working directory. All three named tests pass, and the other tests in those two files that read fixtures pass too.
4. Both PluginState tests expect `selectedModelId == "ollama:llama3.2"`, and they pass. Product code keeps that default.
5. No product source under `src/` changes. No test is deleted, skipped, tagged hidden, or loosened beyond the expected-value updates listed under Test changes.
6. The project test command passes from a clean worktree based on local `main`. That command is the Release build plus `ctest`, then the Debug build with `GUITAR_DSP_ASAN=ON` and `GUITAR_DSP_UBSAN=ON` plus `ctest`. Both runs report 0 failed tests and no sanitizer reports.

## Criteria tests
| # | Test |
|---|---|
| 1 | tests/unit/audio/test_clip_bank_player.cpp > ClipBankPlayer anchor mode picks closest pitch within bankKey |
| 2 | tests/unit/audio/test_phoneme_stepped_player.cpp > PhonemeSteppedTTSPlayer: second onset during Sustain → Coda then advance |
| 3 | tests/unit/ai/test_anthropic_client.cpp > AnthropicClient: POST to /v1/messages with required headers |
| 3 | tests/unit/ai/test_ollama_client.cpp > OllamaClient: POST /api/chat with system role IN messages array |
| 3 | tests/unit/ai/test_ollama_client.cpp > OllamaClient: listInstalledModels parses tags response |
| 4 | tests/unit/app/test_plugin_state.cpp > PluginState: new AI fields have correct defaults |
| 4 | tests/unit/app/test_plugin_state.cpp > PluginState: legacy JSON (pre-AI fields) loads with AI defaults |
| 5 | tests/unit/app/test_plugin_state.cpp > PluginState: new AI fields have correct defaults |
| 6 | tests/unit/app/test_plugin_state.cpp > PluginState: legacy JSON (pre-AI fields) loads with AI defaults |

## Approach

Work in the Fabrica worktree, branched from local `main`. Change test code only.

1. **Confirm first.** Build Release and run `ctest --test-dir build --output-on-failure`. Check that exactly the 7 signatures in the table above fail, before changing anything. If the set differs, record the difference in the report. Fix only failures that are already on `main`.
2. **Onset timing (criteria 1 and 2).** The `OnsetDetector` envelope releases with a 30 ms time constant (1440 samples at 48 kHz). The production re-arm threshold is 0.010 (`2f663af`, also what `AudioGraph` broadcasts at the default -32 dBFS sensitivity). Lengthen the silent gaps so the envelope falls below 0.010 before the next onset. Update each test's comment with the arithmetic.
   - ClipBankPlayer: grow the second buffer, for example `N2 = 9000` with the spike at `in2[8000]` (envelope ≈ exp(-8064/1440) ≈ 0.0037), and scan from 8001.
   - PhonemeStepped: grow the re-arm silence from 2000 to 4000 samples, before both the second and the third onset (envelope ≈ 0.0043 before the second onset). The total stays far below the 72000-sample max-sustain timeout, so Coda still comes from the onset.
   - Fallback, only if the timing change cannot keep a test's intent: pin the old thresholds in that test with `setOnsetSensitivityDb(-26.0f)`, and say why in the comment.
   - Do not change `OnsetDetector` defaults. They are tuned live-performance behaviour (soft plucks).
3. **Fixture paths (criterion 3).** In `test_anthropic_client.cpp` and `test_ollama_client.cpp`, build each fixture path from `GUITAR_DSP_TEST_FIXTURES`, for example `slurp(GUITAR_DSP_TEST_FIXTURES "/ai/anthropic_response_200.json")`. This follows `test_talk_slicing.cpp:36`. Change every `"tests/fixtures/ai/..."` literal in both files: 3 in the Anthropic file, 3 in the Ollama file.
4. **Model default (criterion 4).** In `test_plugin_state.cpp`, lines 28 and 47 expect `"claude-haiku-4-5"`. Change both to `"ollama:llama3.2"`, with a one-line comment citing `ceb2ed2`.
5. **Sanitizer run (criterion 6).** Run the full project test command. The Release step stopped gds-002 before the Debug ASan/UBSan step ever ran. If ASan/UBSan reports a new failure that is already on `main`, fix it here only if the fix is test-only or an obvious memory-safety fix in test code. Otherwise park the card with the signature: a product-code sanitizer fix is a separate card.

Nothing touches configuration, CI, authentication, authorization or migrations. No `src/` file changes. No dependency changes.

## Files likely touched
- tests/unit/audio/test_clip_bank_player.cpp
- tests/unit/audio/test_phoneme_stepped_player.cpp
- tests/unit/ai/test_anthropic_client.cpp
- tests/unit/ai/test_ollama_client.cpp
- tests/unit/app/test_plugin_state.cpp

## Test strategy
- 1: test-after — prevents: an onset-detector change silently breaking pitch-anchored grain selection on the second note (scenes 2, 11 and 12), hidden today because the test is red.
- 2: test-after — prevents: phoneme-stepped speech failing to move to the next syllable on the next pluck, hidden today because the test is red.
- 3: test-after — prevents: the Claude and Ollama clients' request and response parsing regressing without notice, because their tests only pass from the repo root.
- 4: test-after — prevents: an accidental change of the persisted model default in saved plugin state.
- 5: none — prevents: nothing new. Covered by the test-integrity gate and review of the diff.
- 6: none — prevents: main going red again unnoticed. Covered by the project test command (Release + ASan/UBSan `ctest`), which gds-002 makes the merge gate.

## Test changes
- `tests/unit/audio/test_clip_bank_player.cpp`: second-onset buffer length and spike position change (6000 → about 8000 in a 9000-sample buffer) → criterion 1 keeps the test's intent under the production re-arm threshold set in `2f663af`.
- `tests/unit/audio/test_phoneme_stepped_player.cpp`: re-arm silence lengths change (2000 → 4000 samples) → criterion 2, same reason.
- `tests/unit/ai/test_anthropic_client.cpp`: fixture path literals change to `GUITAR_DSP_TEST_FIXTURES`-based paths → criterion 3. Assertions are unchanged.
- `tests/unit/ai/test_ollama_client.cpp`: fixture path literals change to `GUITAR_DSP_TEST_FIXTURES`-based paths → criterion 3. Assertions are unchanged.
- `tests/unit/app/test_plugin_state.cpp`: `REQUIRE(s.selectedModelId == "claude-haiku-4-5")` → `"ollama:llama3.2"` at lines 28 and 47 → criterion 4. The default changed on purpose in `ceb2ed2`.

## Dependencies

## Reference exceptions

## Out of scope
- gds-002 (the local CMake test gate). It is re-run unchanged after this card is done.
- Changing `OnsetDetector` thresholds, the persisted model default, or how the AI chain is chosen (Settings prefs, design doc section 26).
- Product-code fixes for any new ASan/UBSan finding. If one appears, the card parks with the signature, and the fix becomes a follow-up card.
- Removing the now-legacy `selectedModelId` field. A possible follow-up, not needed for a green suite.

## Environment and setup
- Submodules: run the project `install` command (local `git submodule update --init --recursive --no-fetch` with the file-protocol overrides from `.fabrica.json`).
- The configure step uses `-DGUITAR_DSP_AUTO_FETCH_ASSETS=OFF` and `-DFETCHCONTENT_SOURCE_DIR_WORLD=/Users/user/GIT/guitar-dsp/build-tests/_deps/world-src`, as in the project `test` command. There is no network fetch.
- Opt-in live tests (Piper and similar) report Skipped. That is expected and is not a failure.

## Risks
- **The ASan/UBSan run has never passed on `main`.** It may show failures beyond these 7. Approach step 5 limits what this card fixes and when it parks.
- **Timing tests stay tied to envelope arithmetic.** If `OnsetDetector` release or thresholds change again, these tests need new gaps. The updated comments spell out the arithmetic so that is quick to redo.
- **Run time.** The sanitizer build of the full suite is slow (several minutes). The project budget (`testSeconds` 7200) covers it.

## Plan review
Reviewer: codex (round 0)
No findings.

## Open questions
