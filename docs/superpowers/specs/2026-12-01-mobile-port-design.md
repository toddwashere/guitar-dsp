# Guitar Speech: mobile port design (iOS first, Android later)

**Status:** Draft, living document · **Started:** 2026-12-01 · **Updated:** 2026-12-04 · **Owner:** Todd B Fisher

This is where we keep the context for taking the Guitar Speech JUCE plugin and standalone app (the *While My Guitar Gently Speaks* instrument) to iPhone, and later to Android, while sharing as much code as possible with the Mac standalone and AU plugin. Update it as decisions change.

---

## 1. Goal

One codebase, several products:

| Product | Status | Notes |
|---|---|---|
| macOS Standalone app | Exists | JUCE, CMake |
| macOS AU (Logic Pro) | Exists | AUv2 `aufx`, "Todd B Fisher > Guitar Speech" |
| **iOS app** | **Next** | The same JUCE UI as the Mac (D23.1), hosted in the iOS app |
| iOS / macOS AUv3 | Later | Lets it run inside GarageBand, AUM, Logic |
| Android app | A few months out | Not a priority yet, but the code structure has to allow it from day one |

The core sound engine (DSP, scenes, conversation logic) is written once. Each platform plugs in its own versions of the services that depend on the operating system: speech-to-text, LLM, text-to-speech, ML inference, audio I/O, file paths.

---

## 2. Decisions made

| # | Decision | Date |
|---|---|---|
| D1 | Minimum iOS is **iOS 27**, on Apple Intelligence-capable iPhones. We don't support older devices, because we get the most built-in ML for free on 27. | 2026-12-01 |
| D2 | ~~The iOS UI is a SwiftUI shell~~ **Revised 2026-12-04 (D23.1): one JUCE UI everywhere** (Mac, iPhone, iPad, later Android/Windows), with responsive layouts and a thin native shell only for system features. The existing SwiftUI Live Listen / Songs screens stay for now; no new screens are built in SwiftUI. | 2026-12-01, rev. 2026-12-04 |
| D3 | On iOS, **Apple's on-device frameworks replace** Ollama, Whisper and Piper (mapping in §6). Claude stays available as an optional cloud mode. | 2026-12-01 |
| D4 | Audio input: **the built-in mic works out of the box**, and external USB-C interfaces are supported, starting with the **iRig Pro Duo I/O** (§8). | 2026-12-01 |
| D5 | **Android is planned.** Nothing Apple-specific goes into shared code. Android will have more code outside the `apple/` folder, and that's expected. | 2026-12-01 |
| D6 | **The first iOS deliverable is the "Live Listen" dashboard proof of concept (§13):** press a button, the app listens to guitar and vocals, and shows key, tempo, beats, energy, loudness, instruments and structure live. It's Swift only and doesn't need the C++ engine port. Everything other than loudness is analyzed in rolling chunks; loudness streams. | 2026-12-01 |
| D7 | **Live analysis runs in three lanes (§15):** chord + single note on every input buffer (our own signal processing, ~43 ms), tempo every 2 s, key/energy/instruments every 6 s. Apple's framework has no chord or note detection, and the first single-lane build took 5–10 s to notice a chord change. | 2026-12-02 |
| D8 | **Live tab is a proof of concept built on our own fast lane (§16)**, not on Basic Pitch: single notes become fret numbers, chord changes become shape columns with tappable chord diagrams. Full polyphonic transcription (Basic Pitch or a newer guitar model via Core AI) waits behind a swappable interface. | 2026-12-02 |
| D9 | **The app has four tabs: Live · Songs · Speak · Settings (§17)**, sharing one listener so switching tabs never restarts listening. Live is a glanceable jam companion; the tab lives in Songs, where you record **takes** (audio + chords + notes + bars + key + tempo) and read them as tab or a bar-by-bar chord chart. The take record is where lyrics and the sung melody get added later. | 2026-12-02 |

---

## 3. Open questions

- **Q1. Mac build target.** Should the Mac app and AU also move to the Apple services? Foundation Models and SpeechAnalyzer already work on macOS 26 (Tahoe). Core AI (for RAVE) needs macOS 27. The alternative is keeping Whisper, Ollama and Piper on the Mac. *Leaning:* use the Apple services on the Mac where the OS allows, and keep Ollama as an option for power users.
- **Q2. Mixing built-in mic and interface.** When a 1-input interface is used (guitar only), how does the voice get in? iOS normally captures from one input device at a time (§8). Options: push-to-talk that switches input, a 2-input interface, or a USB/Bluetooth headset mic.
- **Q3. How Claude plugs in on iOS.** Keep our C++ `AnthropicClient` (it works as is), or adopt an Anthropic provider for the Foundation Models framework if one ships. Anthropic is listed as a launch partner, but no details have been published as of 2026-12.
- **Q4. RAVE path.** Convert to Core AI on Apple and keep ONNX Runtime / LiteRT for Android, or keep one ONNX path everywhere?
- **Q5. Android shell.** ~~Kotlin/Compose shell~~ Settled by D23.1: the JUCE UI on Android too, with a thin Kotlin shell for system features.

---

## 4. Starting point: the repo as of 2026-12-01

Repo: `github.com/toddwashere/guitar-dsp`, branch `main` (clean, matches origin, last commit 2026-07-04).

- **Build:** CMake + JUCE (submodule), Catch2, whisper.cpp v1.7.4 (submodule). WORLD and ONNX Runtime 1.18 are downloaded at configure time (ONNX for macOS only). Hardcoded to macOS 13 and universal2 (arm64 + x86_64).
- **Code:** about 18k lines of C++ in `src/`:
  - `audio/` — vocoder, pitch-tracked carrier, formant shifting/WORLD, onset detection, word/syllable/phoneme players, effects carousel, TTS sources, RAVE synth
  - `ai/` — Whisper STT, Anthropic and Ollama clients, ConversationEngine, personas
  - `ml/` — RaveInference (ONNX)
  - `scenes/`, `midi/` (FCB1010)
  - `app/` — the JUCE processor and editor plus about 20 panels. `PluginProcessor.cpp` is 1,460 lines and ties everything together.
- **Interfaces that already exist and will carry the port:** `ITTSSource`, `ITranscriber`, `ILlmClient`, `IHttpTransport`, `IMicCapture`, `IVocoder`.
- **Mac-only code to isolate:**
  - `AppleTTSSource.mm` (ObjC++; portable to iOS)
  - `PiperTTSSource.cpp` (runs Piper as a separate program, which iOS doesn't allow)
  - ONNX dylib bundling
  - `~/Library/Logs` logger and `AssetLocator` paths
  - CMake settings for deployment target and architectures
  - AU post-build install steps
- **Tests:** 123 test files. The last run (2026-06-26) had 523 passing and 7 failing:
  - AnthropicClient and OllamaClient HTTP tests
  - 2 × PluginState AI defaults
  - ClipBankPlayer anchor mode
  - PhonemeSteppedTTSPlayer coda
- **Cleanup items:**
  - A stale stash ("pre-merge: stale subagent leakage", scene-11 changes)
  - `.clone/worktrees/` holds about 98 MB of old build output
  - Root-level ElevenLabs MP3s are committed, one named `.mp3.mp3`
  - `.git` is 602 MB because `.gspeak` packs were committed repeatedly (consider Git LFS)
  - The README still says "standalone macOS app" and shows Phase 5a status
  - Scene 5 (RAVE) is unfinished
- **Asset sizes to plan the app download around:** Whisper base.en (~150 MB, not needed on iOS), Piper (~113 MB, not needed on iOS), VocalSet clips (80 MB), `.gspeak` clips (13 MB), prebaked TTS (2 MB).

---

## 5. On-device ML on iOS 27: what's available

| Framework | What it is | Our use |
|---|---|---|
| **Foundation Models** | Swift API for Apple's on-device LLM (the same model as Apple Intelligence). Supports structured output (typed Swift values through `@Generable`) and tool calling. In iOS 27: a pluggable `LanguageModel` provider protocol (Gemini via Firebase is available; Anthropic is listed as a partner), an Apple cloud model on Private Cloud Compute (32K context), and image input. | Conversation persona replies. **Structured output can return syllable-split text directly**, which replaces the "please hyphenate" prompt workaround in the README. |
| **SpeechAnalyzer / SpeechTranscriber** | On-device speech-to-text. The system downloads and manages the model. Available since iOS 26 and macOS 26. Not supported on devices with the older 8-core Neural Engine, and doesn't run in the Simulator. | Replaces whisper.cpp, which drops about 150 MB from the app. |
| **AVSpeechSynthesizer** | System TTS. `write(_:toBufferCallback:)` hands us audio buffers. **Personal Voice can't be used with the buffer callback.** | Speech source for the vocoder (our `AppleTTSSource.mm` already does this on Mac). |
| **Core AI** (new in iOS 27 / macOS 27) | Successor to Core ML for running your own models. Converts PyTorch with `coreai-torch`, compiles models ahead of time, comes with Instruments profiling and a curated set of open models (Qwen, Mistral, …). | RAVE neural voice. An optional neural TTS voice. A fallback open LLM if Foundation Models isn't enough. |
| **Metal 4 tensors / GPU Neural Accelerators** | Low-level tensor ops and ML passes. Neural Accelerators are in the GPU of A19 (iPhone 17) and M5. | Only for custom kernels. Core AI uses it for us. |
| **MLX Swift** | Apple's open-source array and ML framework; MLX LM runs Hugging Face LLMs. | Research and experiments, not the shipping path. |
| **Accelerate / BNNSGraph** | CPU ML with strict latency and memory control, meant for real-time signal processing. | The **only** ML that's safe inside the audio callback (e.g., a small neural pitch or onset model). |
| **Music Understanding** (new in iOS 27) | On-device analysis of key, rhythm, structure, pace, instrument activity and loudness. Takes files or streaming buffers. | Give the LLM musical context ("you're in E minor, ~90 BPM"), drive visuals. *Not* for triggering words on each note: `OnsetDetector` stays. |

**Real-time rule:** nothing other than plain DSP or BNNSGraph runs on the audio thread. LLM, speech-to-text, TTS synthesis and Core AI inference all run on background threads and pass results to the audio thread through lock-free queues. `RaveSynthesizer` and `LockFreeSPSCRing` already work this way.

---

## 6. What each platform uses

| Concern | Interface (shared) | macOS | iOS | Android (future, to verify) |
|---|---|---|---|---|
| DSP: vocoder, carousel, pitch, onset, WORLD, players | — (shared C++) | ✅ shared | ✅ shared | ✅ shared |
| Scenes and scene JSON | — | ✅ | ✅ | ✅ |
| Conversation flow | `ConversationEngine` (C++) | ✅ | ✅ | ✅ |
| LLM | `ILlmClient` | Anthropic, Ollama (+ Foundation Models on macOS 26+) | **Foundation Models**; Anthropic as cloud option | On-device model through Android's AI APIs (e.g., Gemini Nano); Anthropic |
| Speech-to-text | `ITranscriber` | Whisper (+ SpeechAnalyzer on macOS 26+) | **SpeechAnalyzer** | Android on-device recognizer, or keep whisper.cpp |
| Text-to-speech | `ITTSSource` | Apple, Piper, prebaked | **Apple (AVSpeech)**, prebaked; optional Core AI voice | Android TextToSpeech, prebaked; Piper as a library |
| Neural inference (RAVE) | new `IInferenceBackend` | ONNX Runtime → Core AI on macOS 27 | **Core AI** | ONNX Runtime Mobile or LiteRT |
| HTTP | `IHttpTransport` | JUCE | URLSession or JUCE | JUCE or OkHttp |
| Audio I/O | JUCE AudioDeviceManager | CoreAudio | AVAudioSession (through JUCE or a thin shim) | Oboe / AAudio (JUCE) |
| MIDI (FCB1010) | `MidiRouter` | CoreMIDI | CoreMIDI (USB-C / BLE MIDI) | Android MIDI (JUCE) |
| Files, logs, preferences | new `IPlatformPaths` | `~/Library/...` | app sandbox | app-private storage |
| UI | — | JUCE editor | JUCE editor (D23.1); SwiftUI for the existing Live/Songs screens | JUCE editor + thin Kotlin shell |

---

## 7. Target architecture

```
src/
  core/                 # pure C++20. No Apple, Android or UI types. No ObjC.
    audio/  scenes/  midi/  ai/   (ConversationEngine, personas, buffers)
    ml/                 # IInferenceBackend + RAVE pre/post-processing
    platform/           # interfaces only: ILlmClient, ITranscriber, ITTSSource,
                        #   IInferenceBackend, IHttpTransport, IPlatformPaths, ILogger
    engine/             # GuitarSpeakEngine: the ONE public API every shell uses
  platform/
    apple/              # shared by macOS and iOS: AVSpeech TTS, SpeechAnalyzer,
                        #   Foundation Models, Core AI, Music Understanding
                        #   (Swift + a thin ObjC++/C++ bridge)
    mac/                # Whisper, Ollama, Piper, ONNX Runtime, ~/Library paths
    ios/                # AVAudioSession routing, sandbox paths, permissions
    android/            # (later) JNI bridge, Android AI/STT/TTS adapters, Oboe glue
  apps/
    juce-plugin/        # today's src/app: JUCE editor + AU/Standalone (Mac)
    ios/                # Xcode project: SwiftUI shell, Swift adapters, AUv3 later
    android/            # (later) Gradle project, Compose shell
```

**Layering rules (this is what makes Android cheap later):**
1. `core/` compiles and its tests pass with **no** Apple frameworks linked. CI builds it on Linux too, as a guard.
2. The engine exposes one facade, `GuitarSpeakEngine`, built from C++ value types and callbacks only: no JUCE GUI types, no `std::function`s that capture Swift objects, no ObjC. Swift reaches it through C++ interop, and Android will reach it through JNI. If necessary we add a small C API next to it.
3. Platform services are **injected** into the engine at startup (dependency injection) and never `#ifdef`'d inside core.
4. App logic (conversation flow, scene selection, syllable timing) stays in C++, so Android gets it for free. Swift adapters only translate between our interfaces and Apple's APIs.
5. JUCE remains acceptable in core for DSP and audio-device plumbing (`juce_dsp`, `juce_audio_basics`/`devices`), since JUCE also supports iOS and Android. JUCE GUI code stays in `apps/juce-plugin/`.
6. Scene JSON stays the single cross-platform source of truth. Mobile-only display hints go in optional fields.

---

## 8. Audio hardware and routing

**How hardware connects:** iPhones with USB-C (iPhone 15 and later) accept **class-compliant USB audio interfaces** directly through the charging port. No drivers are needed; the interface shows up as an AVAudioSession input and output route. Lightning iPhones need Apple's Lightning-to-USB 3 adapter. Bluetooth headsets work for monitoring, but their latency is too high for playing an instrument live.

**iRig Pro Duo I/O (Todd's first interface):**
- 2 combo XLR / ¼" inputs (mic or instrument Hi-Z) with phantom power
- 2 × ¼" TRS balanced outputs plus a headphone out
- MIDI in/out through 2.5 mm breakout cables
- 24-bit / 48 kHz
- Powered by 2 × AA batteries, USB bus power, or an optional PSU. Prefer batteries or the PSU on a phone to avoid draining it and causing dropouts.
- Comes with a USB-C cable for iPhone.

Planned signal flow: guitar → input 1, vocal mic → input 2, iPhone (Guitar Speech) → TRS out → guitar amp. The FCB1010 could connect to the Duo's MIDI in, so no separate MIDI interface is needed.

**Input profiles the app supports:**

| Profile | Guitar source | Voice source | Notes |
|---|---|---|---|
| A. Built-in only (default) | Built-in mic (acoustic guitar or amp in the room) | Same built-in mic | Works with no hardware. Headphones recommended to avoid feedback. Conversation uses push-to-talk. |
| B. 2-input interface (iRig Pro Duo I/O, etc.) | Interface channel 1 | Interface channel 2 | Best experience. The user chooses which channel is which in settings. |
| C. 1-input interface (iRig HD, etc.) | Interface | Built-in mic, if iOS allows it, otherwise push-to-talk switching the input | iOS normally captures from **one input device at a time**, so mixing the built-in mic with an external interface isn't reliable (Q2). |

**Implementation notes:**
- Use AVAudioSession category `.playAndRecord` with mode `.measurement` (to avoid voice processing and automatic gain), and request a small buffer (`setPreferredIOBufferDuration`, ~2.5–5 ms).
- Listen for `routeChangeNotification` so plugging in or unplugging hardware reconfigures channels live.
- Show the detected route and channel count in a settings screen.
- JUCE's iOS audio device has a known quirk: it can report only the "iPhone Microphone" channel if the interface was plugged in before launch. Test this early, and if it's a problem, own AVAudioSession setup in Swift.
- Measure round-trip latency on the actual iPhone with the Duo. The target is under ~15 ms for guitar to feel playable.

---

## 9. Toolchain

- **iOS 27 apps are built with Xcode 27,** which needs **macOS Tahoe 26.6 or later on Apple silicon.** You **don't** need to upgrade to macOS 27 (Golden Gate, released 2026-09-14) to build the iOS app. Update Tahoe to its latest point release and install Xcode 27.
- macOS 27 only matters if the **Mac app or plugin** is going to use Core AI (Q1/Q4), or for testing those features on the Mac. Xcode 26 doesn't run on macOS 27, so on that machine Xcode 27 becomes mandatory.
- macOS 27 supports Apple silicon only. Intel Macs stop at Tahoe.
- Swift 6.4 ships with Xcode 27. Use Swift/C++ interop (`-cxx-interoperability-mode=default`).
- Build approach: CMake builds the shared static libs for `iphoneos` (generator `-G Xcode -DCMAKE_SYSTEM_NAME=iOS`). The iOS Xcode project links them in. Alternatively, CMake generates the whole Xcode project; decide in Phase 1.
- SpeechAnalyzer and Foundation Models need a **physical device**: they don't run in the Simulator, or are limited there.

---

## 10. Phased plan

Each phase ends with something that runs.

> **Updated 2026-12-01 (D6):** the iOS work starts with **Phase 1A, the Live Listen dashboard POC (§13)**. It's pure Swift, has no dependency on Phases 0–1, and can run in parallel with them. Phase 2 then grows the POC app into the full app instead of starting a new shell.

**Phase 0: get a known-good baseline (Mac)**
- Rebuild, run the tests, and fix the 7 failures.
- Drop or apply the stale stash, remove `.clone/worktrees`, tidy the root-level MP3s, and update the README.
- *Exit:* tests pass, CI passes, the Standalone and AU work in Logic as before.

**Phase 1: separate core from platform (still Mac only)**
- Restructure into `core/`, `platform/mac/`, `apps/juce-plugin/` (§7).
- Add `IInferenceBackend`, `IPlatformPaths`, `ILogger` and the `GuitarSpeakEngine` facade. Move responsibility out of `PluginProcessor` into the engine.
- Add a Linux CI job that builds `core/` alone.
- *Exit:* the Mac app behaves identically, core builds on Linux, and core cross-compiles for `iphoneos`.

**Phase 2: iOS app, DSP only**
- SwiftUI shell with input-profile selection (A/B), the scene list, and the effects carousel and vocoder scenes.
- Speech from prebaked clips and AVSpeech TTS.
- FCB1010 support through MIDI.
- *Exit:* playing guitar through the iRig Pro Duo I/O to the amp, switching scenes, with measured latency.

**Phase 3: on-device AI**
- `platform/apple/`: SpeechAnalyzer (`ITranscriber`), Foundation Models (`ILlmClient`, with `@Generable` syllable output), AVSpeech TTS.
- Claude available as a cloud-mode toggle.
- Decide Q1 (whether the Mac adopts the same adapters).
- *Exit:* the Conversation scene works fully on-device in airplane mode.

**Phase 4: neural voice and musical context**
- Convert RAVE to Core AI, then run the Scene 5 soak test on device.
- Experiment with Music Understanding as context for the LLM and the visuals.

**Phase 5: AUv3 and shipping**
- iOS AUv3 (GarageBand, AUM), possibly a Mac AUv3.
- App Store requirements: privacy prompts for mic, speech and Bluetooth.
- TestFlight.

**Phase 6+: Android**
- Gradle/Compose shell, JNI to `GuitarSpeakEngine`, Oboe audio, Android adapters (§6).
- Re-check what Android offers for on-device LLM, speech-to-text and TTS at that point.

---

## 11. Risks

- **Latency on iOS** with a USB interface plus heavy DSP (WORLD, vocoder) at small buffer sizes. Profile early in Phase 2.
- **Foundation Models quality and guardrails** for the personas: its guardrails may refuse some prompts. Keep Claude as a fallback.
- **Size of the app bundle:** the VocalSet and `.gspeak` packs (~93 MB). Consider downloading them on demand (Background Assets).
- **JUCE iOS audio-route quirks.** We may need to own AVAudioSession in Swift.
- **Built-in mic plus speaker** feeds back. Default to headphones and warn the user.
- **Apple frameworks are still young:** SpeechTranscriber has had performance reports, and Personal Voice regressions appeared in iOS 26 betas. Wrap everything behind our interfaces so we can swap implementations.

- **Music Understanding on solo guitar.** It's probably tuned for full mixes; key, BPM and instrument detection on a single guitar plus voice still needs to be tested (§13, M0).

---

## 12. Sources

- Foundation Models / iOS 27: https://developer.apple.com/wwdc26/guides/ios/ · https://dev.to/arshtechpro/wwdc-2026-apple-just-opened-the-foundation-models-framework-to-any-llm-provider-5ejn
- SpeechAnalyzer: https://developer.apple.com/videos/play/wwdc2025/277/ · https://blog.addpipe.com/apple-speechanalyzer-api/ · https://developer.apple.com/forums/thread/806765
- AVSpeechSynthesizer / Personal Voice buffer limitation: https://developer.apple.com/forums/thread/736148
- Core AI: https://developer.apple.com/videos/play/wwdc2026/324 · https://infoq.com/news/2026/06/apple-core-ai-wwdc · https://developer.apple.com/videos/play/wwdc2026/326/
- Metal tensors / Neural Accelerators: https://developer.apple.com/videos/play/wwdc2026/330
- MLX: https://machinelearning.apple.com/research/exploring-llms-mlx-m5
- BNNSGraph / Apple ML overview: https://www.developer.apple.com/machine-learning/
- Music Understanding: https://developer.apple.com/videos/play/wwdc2026/253
- Xcode 27 requirements: https://developer.apple.com/support/xcode/ · https://blakecrosley.com/blog/xcode-27-release
- macOS 27 release: https://9to5mac.com/2026/09/09/apple-confirms-macos-27-golden-gate-launch-date-september-14/
- iRig Pro Duo I/O: https://www.sweetwater.com/store/detail/iRigProDuo · https://www.zzounds.com/item--IKMIRIGPRODUOIO
- iOS multi-device input limits: https://developer.apple.com/forums/thread/760376 · JUCE quirk: https://forum.juce.com/t/default-iosaudioiodevice-number-of-available-input-channels-is-weird/28730

- Music Understanding API details (result types, streaming = loudness only): https://blakecrosley.com/blog/music-understanding-framework-ios-27 · https://charleswiltgen.github.io/Axiom/skills/integration/music-understanding

---

## 13. Phase 1A: "Live Listen" dashboard POC

**Goal:** open the app, tap **Listen**, play and sing, and watch the screen show what the iPhone hears: key, tempo and beats, energy, loudness, which instruments are active, and where the phrases and sections fall. It shows off Apple's on-device music intelligence, and it's the base the jam companion (§14) builds on.

### What Music Understanding gives us (iOS 27)
| Analysis | Result | Live? |
|---|---|---|
| Key | time ranges → tonic + major/minor (captures key changes) | chunked |
| Rhythm | timestamp of every beat and bar, plus BPM (empty until 2+ beats are heard) | chunked |
| Structure | sections ⊃ segments ⊃ phrases (time ranges; no "verse/chorus" labels are documented) | chunked |
| Pace | energy over time (separate from BPM) | chunked |
| Instrument activity | presence and intensity per instrument (e.g., drums, bass, vocals) | chunked |
| Loudness | LUFS integrated, momentary (400 ms), short-term (3 s), and peak dB | **streams every 100 ms** |

One analysis per session, so each chunk gets a new `MusicUnderstandingSession`.

### Scope (in)
1. **Xcode project** `apps/ios/GuitarSpeak` with SwiftUI, deployment target iOS 27, mic permission string.
2. **Audio input** (`AudioInputManager`):
   - AVAudioSession `.playAndRecord` + `.measurement`
   - Input picker: built-in mic, or USB interface (iRig Pro Duo I/O) with channel assignment (Guitar = ch1, Vocal = ch2)
   - Handles plugging and unplugging (route change notification)
   - Shows input level meters for each channel
3. **Capture**: an AVAudioEngine input tap writes into **rolling ring buffers** (about the last 15 s) for each source (Guitar, Vocal, Mix).
4. **Analyzer** (`MusicAnalyzer` protocol → `AppleMusicAnalyzer`, so Android can add its own implementation later):
   - *Stream:* loudness through a custom `AudioProvider`, running continuously.
   - *Chunked:* every ~3–4 s, analyze the last ~8–12 s for key, rhythm, pace, instrument activity and structure, on a background task.
   - *Stabilizing:* key is decided by a vote across recent windows (with a confidence/"settling…" state); BPM is a running median; beat timestamps are extrapolated forward so the beat indicator pulses in real time between chunks.
   - Records how long each analysis takes, for tuning.
5. **Dashboard UI**:
   - Large **Listen** button with status (Idle / Listening / Analyzing)
   - Tiles: **Key** (with confidence), **BPM** + pulsing beat light + bar counter, **Energy/Pace** gauge, **Loudness** meter (momentary/short-term LUFS + peak)
   - **Instruments** activity bars, with **Vocals** highlighted as "singing detected"
   - A scrolling **timeline** of the last ~60 s showing phrase, segment and section boundaries and key changes
   - Debug drawer: analysis time per chunk, window settings, input route
6. **Session capture**: optionally save the session as a WAV, and run a **full-file analysis** afterwards to compare against the live chunked results (accuracy check).

### Scope (out, for later)
Speech/LLM, TTS, the vocoder and the C++ engine, scenes/MIDI, note-level pitch readout (could be a stretch goal using our existing C++ pitch detector), AUv3, App Store release.

### Milestones
| # | Milestone | Exit criteria |
|---|---|---|
| M0 | **Spike:** file analysis on device | Analyze a recorded guitar WAV on the iPhone; log key, BPM and instruments plus analysis time. Decides the window and chunk sizes. |
| M1 | Live input + loudness | Built-in mic + iRig Pro Duo I/O selectable; level meters; live LUFS streaming. |
| M2 | Chunked key / BPM / beats | Key and BPM tiles update while playing; the beat light pulses steadily. |
| M3 | Full dashboard | Pace, instruments, structure timeline, debug drawer, session save + full-file comparison. |
| M4 | Polish | Light and dark mode, layout for the stage, TestFlight build (optional). |

### Prerequisites
- Mac: macOS Tahoe 26.6+ (Apple silicon) and Xcode 27.
- iPhone on iOS 27 with Developer Mode on. Music Understanding runs on the device; test on hardware, not the Simulator.
- An Apple ID is enough to put builds on your own phone. A paid Apple Developer Program membership is needed for TestFlight and the App Store.
- iRig Pro Duo I/O + USB-C cable; batteries in the Duo.

### Open questions for M0
- How long a ~10 s chunk takes to analyze (decides how fast the dashboard updates).
- How accurate key and BPM are on solo guitar, and on sparse or rubato playing.
- Which instrument categories exist, and whether "guitar" is one of them.
- Whether analyzing the Guitar and Vocal channels separately or the mix gives better results.

---

## 14. Jam companion ideas (built on Music Understanding)

Grouped by how fast they react:

**Instant (loudness stream)**
- Dynamics change the voice: picking softly whispers, digging in shouts (persona, voice, or vocoder brightness follows the LUFS level).
- A hype meter: the guitar reacts to how hard you're playing.

**Every few seconds (rolling 4–16 bar windows)**
- **Loop, analyze, sing along:** play a riff, then the pitched carrier sings a line **in the detected key**. Sing mode currently snaps to the nearest of all 12 notes; this would snap to the key's scale.
- **Lyrics that fit the groove:** Foundation Models writes lines with a set number of syllables per bar (structured output), and they're placed on the **beat grid**. New word-sync mode **"Beat"**, next to Latch, Advance and Syllable.
- Key-aware harmonizer for the choir/pad scene; auto-wah, tremolo and delay synced to tempo.
- Call and response: when a phrase ends, the guitar answers in the gap.
- Auto scene switching at section changes, so the foot pedal is optional.

**After the jam (full-file analysis)**
- Jam recap: the LLM gets key, tempo, sections and energy and discusses the session ("want lyrics for that middle part?").
- Practice coach: tempo drift from the beat grid ("you rushed the chorus").
- Backing tracks (existing MP3 import): line up the guitar's speech with the track's bars; use vocal activity to keep the guitar quiet while the singer sings.
- Auto-select highlight clips (sections + energy) with visuals for social posts or talks.

**Portability:** Music Understanding is Apple-only. Keep it behind the `MusicAnalyzer` / `IMusicAnalyzer` interface; on Android (or if Apple's chunked analysis is too slow) we'd need a C++ key and beat tracker.

---

## 15. What M0 showed, and the three-lane live design (2026-12-02)

### On-device results (iPhone 17 Pro, iOS 27.2, built-in mic)
| Take | Key | Tempo | Notes |
|---|---|---|---|
| Strummed chords, 30 s (unboosted) | **not returned** | 126.5 BPM | Input at -46.7 LUFS: far too quiet. `.measurement` mode turns off automatic gain. |
| Same, with level boost (+13.6 dB) | **B minor ✓** | 141 BPM | Boosting before analysis fixed key detection. |
| Bm → G → D → A, slow, 30 s | B minor ✓ | 145.8 | |
| Bm → G → D → A, fast, 15 s | B minor ✓ | 120.3 | |
| Mary Had a Little Lamb (G♯ F♯ E B), 15 s | **E major ✓** | 90 | |
| Strumming + singing, 15 s | B minor ✓ | 72 | Vocal activity 0.61 avg, active 13.3 of 15 s ✓ |

- **Speed:** the first analysis after launch takes ~8–10 s (model loading); after that, 30 s of audio analyzes in ~0.5 s. The app now warms up at launch (`AnalyzerWarmup`).
- **Instruments:** guitar shows as **other** (the categories are only vocal, drum, bass and other); hard strumming registers partly as drum.
- **Level:** analysis needs a healthy level, so the app boosts quiet takes to a -1 dBFS peak first (`LevelNormalizer`); near-silence (< -55 dBFS peak) is skipped.
- Recordings and JSON results are in `apps/ios/test-results/`.

### Why three lanes
The first live build re-analyzed the last 10 s every 2.5 s and voted across windows. Fine for key, but a new chord took 5–10 s to show, and Music Understanding has no chord or note detection at all. So:

| Lane | Updates | Shows | Built with |
|---|---|---|---|
| **Fast** | every 2048 samples (~43 ms) | chord, single note + cents, level | `FastLane` (Swift + Accelerate) on the input tap |
| **Tempo** | every 2 s, last 8 s | BPM, beat grid → beat light, bar number | Music Understanding, rhythm only |
| **Context** | every 6 s, last 12 s | key (voted over 3 windows), energy, instruments | Music Understanding |

### Fast-lane algorithm (tuned on the M0 takes)
- **Chord:** 8192-point Hann FFT every 2048 samples → 12-bin chroma (70–1600 Hz, √magnitude) plus a bass chroma (70–260 Hz) → smoothing (α 0.4) → cosine match against 24 major/minor templates that include 6 overtones per chord tone (decay 0.7) and a root bonus → +0.25 × bass energy at the chord's root → a challenger must beat the current chord by 0.04 for 2 frames. Adaptive gate: within 30 dB of the recent loudest frame and above -75 dBFS.
  - Result: follows **Bm → G → D → A** on the slow and fast takes, switching about 0.2–0.3 s after each change. Brief **Em** blips appear mid-change (open strings ringing), and B major vs B minor sometimes blips on the first strums.
  - Overtone-aware templates fixed B vs Bm; the bass-root bonus fixed A vs C♯m.
- **Single note:** YIN on the newest 4096 samples (70–1200 Hz, threshold 0.15), with a 2-frame hold. It read the Mary Had a Little Lamb take note for note (G♯4 F♯4 E4 F♯4 G♯4 G♯4 G♯4 …).
- **Reference implementation:** `apps/ios/prototypes/fastlane_reference.py` runs against the takes; the Swift `FastLane` is a line-by-line port. It moves to shared C++ for the Mac plugin and Android.

### Vocals vs. guitar
- **iRig Pro Duo I/O:** guitar ch 1 → fast lane and chords; vocal ch 2 → singing detection and later speech-to-text. That's the clean separation. Not built yet (today both channels are mixed to mono).
- **Built-in mic only:** use Music Understanding's vocal activity (it worked on the singing take), plus our own cues later: pitch glides and vibrato (voice) vs. sharp attack and decay (guitar).

### Next
1. Run the three-lane build on the phone and check how responsive the chords feel.
2. Per-channel routing for the iRig (guitar → fast lane, vocal → its own analysis).
3. Use the detected key as a light preference in the chord detector; add 7th chords if needed.
4. Port `FastLane` to shared C++ (with the Mac plugin's existing pitch tracker).
5. Polyphonic note transcription (e.g. a Basic Pitch-style model through Core AI) only if needed.

---

## 16. Live tab strip (proof of concept, 2026-12-02)

**What it shows:** an endless six-line tab (first on the Live screen, now in the Songs tab, §17), scrolling right to left over the last 12 s. Single notes appear as fret numbers on their string; each chord change shows its shape as a faint column with the chord name above it. **Tap a chord name** (or the big chord, or a trail chip) for a chord diagram: dots, ×/○, barre and fret number. Bar lines come from the tempo lane's beat grid.

**How:**
- **Note starts:** spectral-flux peaks on the newest 2048 samples (log magnitude, 70–5000 Hz, above 2 × the recent median + 10, at least 2 frames apart). Each start takes the first confident YIN pitch within 3 frames. Measuring on a short window was the fix for double triggers; repeated notes (G♯ G♯ G♯) now come out separately on the Mary Had a Little Lamb take.
- **String and fret:** `Fretboard` keeps a 4-fret hand window, treats open strings as free in open position, adds a small cost for jumping strings and prefers low frets. It places each note once and never moves it afterwards. After a chord it moves the hand to that chord's position. On the test take it produces e|4 2 0 2 4 4 4 · 2 2 2 · 4 7 7, a playable, typical fingering.
- **Chord shapes:** `ChordShapes` has a common voicing for each of the 24 detected chords (open chords where they exist, otherwise E- or A-shape barres), all checked to contain exactly the chord's notes.
- **Reference:** `fastlane_reference.py` (`note_events`, `Fretboard`, `ascii_tab`) mirrors the Swift version.

**What we checked, and what's still a guess:**
- **Single notes:** pitch accuracy is high. Fret position is a guess, *a* playable fingering rather than necessarily *yours*.
- **Chords:** the shown shape is the library voicing, not the exact one played.
- **Not handled:** bends, slides and hammer-ons (a bend reads as pitch changes).

**Options for polyphonic transcription (later):**
- **Spotify Basic Pitch** (Apache-2.0; ships Core ML/ONNX). On Todd's slow take it recovered the real voicings (e.g. Bm barre B2 F♯3 B3 D4 F♯4) but added octave ghost notes, and the library hasn't changed in over a year. Fine as a frozen model behind an interface.
- **Newer guitar-specific research models** (e.g. TART, Fretting-Transformer, 2025) also predict string and fret.
- **A hexaphonic pickup** (Roland GK / Fishman TriplePlay) would make string detection exact.

---

## 17. App structure and takes (2026-12-02)

**Tabs:**
- **Live:** compact jam companion. Big chord (tap for the diagram) with recent chords and, when a single note is picked, the note and a tuner. One row of key · tempo (beat dots) · energy. Instruments, then a 60-second chord timeline. The listen button stays pinned at the bottom. The eraser clears the history (chords, timeline, key) for a new song.
- **Songs:** record panel with the live tab strip; turning the phone sideways while recording makes the tab full screen. Below it, the list of saved takes (title, length, key, BPM, chords). Swipe to delete.
- **Speak:** placeholder listing the Guitar Speech features coming from the plugin.
- **Settings** (4th tab, the only settings area): keep screen on, flats, chord shapes in tab, even out take volume, input info, the M0 Lab. A Settings tab fits Apple's guidance: tab bars are for top-level sections, and settings is one of the symbols Apple calls universally recognised.
- **Take page:** play, scrub bar, *New take*, rename (pencil), ⋯ → share audio / delete (with confirmation). Rotating no longer swaps the page for the recorder; the full-screen tab only appears while recording sideways.

**Takes:**
- While recording, the input tap also writes the audio to `Documents/Takes/<id>/audio.caf` (`AudioFileSink`, no extra audio engine). Chords, notes, bar lines, key and tempo are collected at the same time, with times relative to the take start.
- On stop, `TakeStore` saves `take.json` next to the audio. Stopping listening on the Live tab during a take saves it too.
- **Take page:** play/pause with a playhead; **Tab** view (whole take, scrolls sideways and follows the playhead) and **Chart** view (four bars per row, every chord heard in each bar, current bar highlighted; 4-second blocks when no steady tempo was found). Tap any chord for its diagram. Rename from the toolbar.

**Tab strip fixes (from the first device test):**
- A chord is only written once it has rung for 0.25 s (0.4 s dropped the D and A on the fast Bm–G–D–A take).
- Items keep a minimum spacing of 24 pt, and chord names closer than 40 pt are hidden instead of overlapping.
- The time span scales with the screen width (48 pt per second), so landscape shows more time instead of stretching.
- **Chords while picking:** single picked notes ring together, so the chord detector keeps reporting chords that nobody strummed. A chord's shape is drawn unless 3 or more picked notes fall within 1 s of it (a strum or the voice can produce the odd stray note; requiring just one hid strummed chords). Under picking, a chord held for at least 1.5 s shows its name only (arpeggios), and shorter ones are hidden and left out of the layout.

**Fast picking:** when the 4096-sample pitch window is unclear after an onset (it can still hold the previous note), the newest 2048 samples are tried too.

**One pluck, one note:** a pluck can make two flux bumps ~90 ms apart (pick noise, then the string), which gave double and triple notes. Each onset now records how much the level jumps at the attack (vs. the quietest of the 3 frames before). Re-picking the same note needs ≥ 4 dB and ≥ 0.15 s since the last one; a different note just mustn't fade. On the Mary take, real notes rose ≥ 5.9 dB and phantoms ≤ 2.7 dB, and the output is exactly the 26-note verse. Stray notes during strumming dropped from 12 to 8, during singing from 28 to 16.

**Hand position (fingering):**
- *Live:* a detected chord moves the hand to that chord's shape only while strumming. Mid-riff, passing "chords" (a Bm under a 12th-fret E-minor run) had yanked the tab to open position (7 5 3 0).
- *Saved takes:* `Fretboard.bestFingering` re-chooses string and fret for the whole take at once (dynamic programming), so it can see the notes that come next. Staying inside a 4-fret window is nearly free, shifts cost more, and the fret preference is only a tie-breaker (otherwise many repeats of one note drag the hand down). Older takes are re-fingered when loaded.
- *Octave slips:* fixed on saved takes only, where the next note is known: a lone note 10+ semitones from both neighbours (which are close to each other) moves by octaves toward them. A look-back-only rule live wrongly "corrected" real moves down the neck.
- *Low picks:* a low note picked while the last one rings is two pitches at once, so YIN rarely gets under 0.15 and the pick was lost (the chord detector then showed chords). On a pick's last chance, the best YIN dip is accepted if it's a new note under 250 Hz with dip < 0.5, from a dark (high/low band < 3), strong (flux ≥ 13 × median), rising (≥ 4 dB) attack. Low riff: 24 → 32 notes; strummed takes unchanged.
- *Slow single notes vs. chords:* a single low note's overtones match a chord template (low G → G/Gm), so slow picking down the low E string showed chord shapes. A chord is now also treated as picked when notes keep arriving at ≥ 1 per second (at least 2) for as long as it lasts; strums only throw the odd stray note. Picked takes: 19/20, 21/23, 9/9, 12/14 false chords hidden; strummed takes keep their chords (a long one may lose its shape but keeps its name). The chart view uses the same filter. Tried and rejected: "a note at the chord's start" alone (hid 2–9 real chords per strummed take), attack brightness (picked low notes overlap strums), overtone-series fit (a strum's low root explains most energy too).
- *Fingering costs:* inside the window only the step from the last note and a little stretch count (charging distance from the window start made 16 repeated notes drag the hand); shifting up puts the new note at the top of the window, not the bottom.
- *Regression:* `prototypes/regression.py` runs 6 takes (Mary, slow/fast strums, strum + sing, the lab fast riff, the Songs riff take); all pass.

**Playback level:** saved takes are leveled to about -20 dBFS RMS (quiet takes up to +36 dB, loud ones down up to -12 dB) with a soft limiter above 0.8 of full scale. Every take plays back at the same comfortable level, below commercial-music loudness.

**Next:** songwriter mode adds lyrics (SpeechAnalyzer, word timings) under the chords in the Chart view and exports ChordPro; the sung melody follows as a trail and later as notation.


---

## 18. Backlog (tabled 2026-12-02, revisit later)

### Take page
1. **Slow down without changing pitch** (50 % / 75 %; AVAudioUnitTimePitch) for learning fast passages.
2. **Loop a section:** drag across the tab or chart to repeat it. Together with 1, the biggest practice win.
3. **Tap a note or bar to jump there;** highlight the note that's playing.
4. **Editor:** tap a note to fix string, fret or pitch; rename, add or delete a chord; drag a chord's start. Needed before the tab can be trusted for anything you share. Edits are saved in `take.json` and the regression set can use edited takes as ground truth.
5. **Export:** tab as text/PDF, chords as ChordPro, later MusicXML (notation apps).
6. **Transpose / capo view.**
7. **Notes and tags:** a text field (lyric ideas), favourites.

### Speak
- **Note → sound bite mapping:** assign a specific clip (word, phrase, sound) to each note or fret, so playing a melody "says" a chosen sequence: a way to hold a conversation through the guitar. (Todd, 2026-12-02; idea only.)

### App
- Settings candidates: tuning reference (A = 440), chord commit speed, iRig channel roles (guitar / vocal).
- Live: per-channel routing for the iRig Pro Duo I/O.

## 19. Chord detection: honest status and the plan (2026-12-02)

**Status.** The fast lane names chords by matching a 12-note chroma against **24 templates (major and minor triads only)**. It can't name C7, Cmaj7, sus, add9, slash or power chords at all; it snaps them to the nearest triad. It's also thrown off by a phone mic a few feet away, strings ringing between chords and pick noise. In Todd's 2026-12-02 test it got about half the chords of a short take and added others. On clean synthetic audio the same detector gets C and the 0-0-2-0-0-2 shape (Em with F♯ and A on top) right, so most of the loss is real-world audio, not the chord list.

**Why "add every chord" alone won't fix it.** More templates on the same chroma make more chords look alike (Em7 vs G6 contain the same notes; 0-0-2-0-0-2 is Em(add9, add11) or Asus2/E depending on who names it). Template matching tops out well below what a guitarist expects; published chord-recognition systems that learn from data do clearly better, especially on larger vocabularies.

**The plan (in order, each with a pass/fail gate):**
1. **Build a labelled chord test set** (prerequisite): Todd plays ~30 chords (open, barre, 7ths, sus, his own shapes) 4 strums each in a fixed order, through the phone mic and later the iRig. Score = % of strums named right.
2. **Guitar-voicing matching:** instead of 24 pitch-class templates, compare against a library of real guitar fingerings (each with its exact string pitches and overtones) on a log-frequency spectrum, plus a key-aware HMM so chords don't flicker. The guitar's own shape limits the search, it separates chords with the same notes in different voicings, and it gives the fingering for the tab directly. Name the result from its notes (C, Cmaj7, Em(add9)…).
3. **If 2 falls short: note-level transcription** (Basic Pitch-style model through Core AI) → name the chord from the detected notes. Handles any chord; accuracy depends on the note model (Basic Pitch got the right voicings on the Bm take, with octave ghosts).
4. **iRig direct input** removes room noise and the singer from the guitar signal.

**Gate:** target ≥ 90 % on open and barre triads and ≥ 75 % on 7ths/sus/add chords on the test set via the phone mic. If step 2 plus 3 can't reach that, chord naming stays a "best guess" feature (chord *diagrams* from the player's own edits, not auto-detection) and the app leans on the parts that work (single-note tab, key, tempo, Speak).

---

## 20. Bringing the plugin to the iPhone: AUv3 inside the app (plan, 2026-12-02)

**Goal:** the same Guitar Speech plugin that runs in Logic on the Mac, running on the iPhone with as close to the same behaviour as possible. First target: **Scene 12 "Sung Direct"** (each guitar note triggers a real singer's vowel, ah/eh/ee/oh/oo, re-pitched to the note with WORLD; voices Male 1, Mighty Man, Female 2, Female 8 from VocalSet), with **Scene 11 "Sung Vowels"** (the same vowels through the vocoder) nearly free alongside it.

**How "the plugin inside the app" works on iOS: AUv3.**
- iOS doesn't load the Mac's AU (`.component`, AUv2). Its plugin format is **AUv3**, an app extension that ships *inside* a container app. The GuitarSpeak iPhone app is that container.
- JUCE builds AUv3 from the **same plugin source** (`FORMATS AUv3 Standalone` for iOS). Same processor, same scenes JSON, same DSP.
- **Our app hosts it** with `AVAudioUnit.instantiate(with:)`: mic or iRig → Guitar Speech AU → speakers/amp. On iOS the extension runs in its own process (a little extra overhead; measure latency).
- **Talking to it:** scene, voice pack, mix and so on are exposed as **AU parameters** (`AUParameterTree`), which SwiftUI reads and sets; presets travel as the AU's `fullState`. The plugin's own JUCE editor can also be shown (`requestViewController`), but on iPhone our own compact SwiftUI "Speak" screen bound to those parameters is the better UI; the JUCE editor stays for iPad and other hosts.
- **Bonus:** other iOS hosts see it too: GarageBand, AUM, Loopy Pro, Logic Pro for iPad. Logic on the Mac also loads AUv3, so in time one format could cover both (keep AUv2 meanwhile).
- **Versus linking the C++ engine straight into Swift (§7):** AUv3 is the quickest way to get the plugin's exact behaviour and works in other apps; the `GuitarSpeakEngine` refactor (Phase 1) can come later and wouldn't conflict (the AUv3 is just another wrapper around the same processor).

**What has to change in the plugin build (from reading the code):**
- **Portable already:** DSP, scenes, ClipBankPlayer, SungDirectPath, WORLD, YIN/onsets, vocoder, `.gspeak` bundles, AppleTTSSource (AVSpeech), CoreMIDI. The only explicitly Mac-only source is PiperTTSSource (runs a separate process; not allowed on iOS).
- **CMake:** hardcoded macOS 13 / universal2; add an iOS configuration (Xcode generator, `CMAKE_SYSTEM_NAME=iOS`, arm64, iOS 27) and AUv3 + Standalone formats.
- **Leave out on iOS for v1** (a `GUITAR_DSP_MOBILE` option): Piper, Ollama (no local server on the phone), whisper.cpp + its 150 MB model (SpeechAnalyzer replaces it later), ONNX Runtime / RAVE (Scene 5; Core AI later), the Scene 4 mic sidechain. `guitar_dsp_audio` currently links `guitar_dsp_ml` (ONNX), so that needs a stub.
- **Files:** `AssetLocator` and `PrerenderCache` use JUCE "user app data". The app and the extension are separate sandboxes, so voice packs and bake caches go in a shared **App Group** container.
- **Memory:** WORLD pre-renders 37 pitch variants (±18 semitones) of every grain, held in memory as float. Roughly 100+ MB per voice at 48 kHz; fine on a Mac, too much to hold several in an extension. Load only the selected voice; store variants as 16-bit (and possibly 24 kHz, enough for vowels).
- **Pre-render time:** ~5 min per voice on the Mac, single-threaded, once (cached by bundle hash). On iPhone: render on first use in the background across all cores with a progress bar (the plugin already has "Loading vocals…"), or ship one default voice pre-baked in the app.
- **Feedback:** built-in mic + speaker feeds back; headphones or the iRig to an amp for real use.

**Milestones:**
- **S0** iOS build of the plugin as an AUv3 with the v1 subset (Scenes 11 and 12, one voice pack). Todd builds in Xcode and pastes errors, as before.
- **S1** Speak tab hosts it: input → AU → output; voice picker (4 voices), Sung Direct / Sung Vowels switch, mix; "Preparing voice…" progress.
- **S2** Memory, bake time and latency on the iPhone 17 Pro; headphone and iRig checks.
- **S3** More scenes: Say Text (AVSpeech → vocoder), Singing Mary, Vocal Guitar, then Conversation with Foundation Models + SpeechAnalyzer.

**Unknowns:** this repo has never been built for iOS, so S0 will surface compile and link errors; out-of-process AUv3 latency and extension memory limits on the phone have to be measured.

**Progress 2026-12-02 (evening):**
- Feature flags: `AppPreferences::midiEnabled()` (off on iPhone, on on Mac). With it off, no MIDI router, no device polling, and the picker shows "(MIDI off)". MidiRouter logs only when its line changes.
- Redraw rates: `src/app/UiRate.h` caps meter/readout timers at 15 Hz on iPhone (Mac unchanged).
- Idle CPU of the plugin's standalone app on iPhone 17 Pro: ~205% (Debug) → ~108% (RelWithDebInfo) → ~55% (MIDI off) → ~47% (15 Hz redraws). Memory ~90 MB.
- Host parameters exposed by the plugin: scene, voice, vowelAh..vowelOo, sensitivity (synced both ways at 15 Hz).
- GuitarSpeak Speak tab (Option B): native controls bound to those parameters (scene, voice, vowels, sensitivity, volume), speaker-feedback guard, "Plugin screen" sheet for everything else. Builds; awaiting a headphone test.

## 21. Streamlined plugin: one screen, three modes, packs (decisions 2026-12-02)

Mockup: "Guitar Speech – single phone screen" (claude.ai Design canvas: Sing, Talk typed, Talk AI, Synth).

**Decisions**
- D21.1 One simple screen for Mac and iPhone (same layout, wider on Mac). Today's full screen with all 15 scenes moves behind an **Advanced** button (kept for the presentation).
- D21.2 Three **modes** instead of 15 scenes: **Sing** (Sung Direct, scene 12), **Talk** (slices played one per note: typed text or the AI's reply; scenes 10 + 4), **Synth** (guitar-as-synth; replaces scene 8 Carousel work). Modes are how a note behaves; content is separate (packs). One "do everything" scene rejected: all three compete for the same note trigger.
- D21.3 Screen layout: top row Sound on/off + Advanced; Sing/Talk/Synth switch (per-mode colour: pink / blue / orange); readout card (note → what it produced, input meter, **waveform of the current clip with slice markers and playhead**, or live output wave in Synth); mode panel; bottom panel with note sensitivity, guitar↔voice mix, output. Nothing scrolls.
- D21.4 Guitar↔voice (dry/wet) mix is **saved per pack/preset** (as scenes save it today) and shown on every screen.
- D21.5 Ask the AI: one text field; **hold the mic to dictate into the field**, edit with the keyboard, send. Typing and speaking are the same path. Reply becomes the Talk slices; last Q/A shown as two bubbles.
- D21.6 **Packs.** Two kinds in one library ("My sounds"):
  - *Voice packs* (Sing + Talk) = the existing `.gspeak` bundle (audio + word/syllable/phoneme boundaries + text) plus default mode, mix, and optional pre-baked pitches. Any voice pack can be played in either mode. Sources: built-in, typed text (TTS), AI reply, your own recorded voice, imported file.
  - *Synth presets* = settings only. Later a preset may name an external synth to drive (see D21.8).
  - Save/share packs; content packs with many sounds later.
- D21.7 **Synth approach: start with A + a little B.**
  - A: shape the guitar signal itself (squaring/fuzz, sub-octave, resonant filter following pick dynamics, chorus, space). No tracking latency, bends perfect, chords roughly work.
  - B: pitch-tracked oscillator voice (amplitude follows the guitar, detuned unison, pitch smoothing on attacks), blended under A.
  - Controls in the mockup: Sound (Saw / Square / Soft / Vocal), Tone, Drive, Glide, Space, **Wah (envelope)**, **Talk (vowel)**. 4–5 presets judged by ear.
- D21.8 Later (C): **play any synth** via pitch → MIDI out (Logic MIDI FX in front of any instrument; iPhone app hosts any AUv3 synth). Monophonic first; chords are a separate, harder project. Not the device-MIDI scanning that is off on iPhone. Commercial synth presets can't be bundled; a preset can remember which synth to use.
- D21.9 **Auto-slicing** for new voice packs: when text is known (TTS, AI reply) align it to the audio; for recordings, transcribe with on-device speech recognition first. Word edges then snapped to real onsets (tab-work onset detector); syllables from in-word energy dips + hyphenation. Keep a quick marker touch-up (tap to hear, drag to nudge). **Measure first**: run the auto-slicer on Todd's hand-tuned `.gspeak` files and report per-slice error in ms.

**Speaking-related guitar effects to offer as sliders (Synth and possibly Sing/Talk)**
- Envelope filter / auto-wah (pick dynamics sweep a resonant filter) — "Wah".
- Vowel / formant filter ("talking" filter morphing ah-eh-ee-oh-oo; can reuse Sing's vowel shapes, optionally stepping a vowel per note) — "Talk".
- Manual wah position (expression pedal / on-screen pad) — later.
- Talk box (exists: scene 7, mic) and vocoder (exists) — keep under Advanced, revisit.
- Phaser / Uni-Vibe style swirl (vocal-ish motion), octave fuzz — candidates.

**Build order**
1. Simple screen in the plugin (Mac first, same component on iPhone) with Sing.
2. Synth A + a little B, with Wah and Talk sliders.
3. Talk with typed text; auto-slicer measured against hand-tuned bundles; marker touch-up.
4. Ask the AI in Talk (iPhone needs a cloud AI + TTS; Mac uses Ollama/Piper).
5. Record your own voice → pack. Packs library + save.
6. Pitch → MIDI out (C).

**Additions (2026-12-02, later)**
- D21.10 **Pack bar** on every mode screen, under the mode switch: `[folder · pack name • ▾]  [Save]`. The dot means unsaved changes. Tapping the name opens the **Sounds** sheet.
- D21.11 **Sounds sheet** (open / new / import): filter Sing · Talk · Synth · All, search, three "new" buttons (Type words, Record voice, Import file), **Mine**, **Built-in**, and "Open from Files…". Each of your own packs has ⋯ → Rename, Duplicate, Share, Delete.
- D21.12 **Saving rules:** built-ins are read-only; editing one and pressing Save asks for a name and saves a copy into Mine. Your own pack: Save overwrites, ⋯ → Duplicate is "Save as". Switching packs with unsaved changes asks Save / Discard. A pack from Talk typed text or an AI reply starts unsaved ("AI reply (new)") so a good one can be kept.
- D21.13 **Files:** a pack is one `.gspeak` file (zip: audio + slices + text + manifest; add mode, mix, effect settings, vowel on/off, and an optional pre-baked pitch cache that can be rebuilt). Synth presets are a small settings file in the same library. iPhone: packs live in the app's Documents (visible in the Files app), open from Files/AirDrop. Mac: same folder in Application Support plus drag-and-drop onto the plugin. In a Logic project the plugin state stores the pack's ID and, for small user packs, an embedded copy so projects still open on another machine.
- D21.14 **Vowel/slice controls:** vowel (or syllable) buttons sit directly under their slice of the waveform; buttons toggle, the waveform only shows playback. Marker dragging and tap-to-hear happen only in **Edit slices** mode (avoids accidental edits while playing; tiny slices are hard to tap). Long clips **scroll sideways** with the playhead kept in view; syllable labels stay readable (minimum width per slice); pinch to zoom in Edit slices.
- D21.15 (revises D21.10–12) **One file type, one word.** Synth settings are also `.gspeak` files (no audio, just settings); the library filter is the only difference between Sing/Talk/Synth items. The pack bar shows only the name (no "Pack"/"Preset" label).
- D21.16 **No bare Save button.** The pack bar ends in a save **icon** (dot badge = unsaved changes) that opens a menu: Save, Save a copy…, Rename…, Undo changes, Share…, Delete…. Nothing is written by a single tap, so a stray touch on stage can't overwrite a pack. Built-ins: Save is replaced by Save a copy.
- D21.17 **Edit slices** is its own full screen (Cancel / Done): zoom −/+/Fit, a tall scrolling waveform with big drag handles on the markers, the selected slice highlighted with its times; nudge start/end by 5 ms; label field; Hear slice, Play all, Split, Merge, Delete; "Snap markers to sound" and "Auto-slice again". Cancel throws away the edits; Done keeps them as unsaved changes (dot on the save icon).
- D21.18 Pack-bar menu icon is **⋯ in a circle** ("more about this item", the iOS convention), with the unsaved-changes dot as a badge. Replaces the save icon.
- D21.19 (revises D21.17) **Edit slices edits cuts, not slices**, so a drag always means one thing:
  - Navigation never happens by dragging the big waveform: an **overview strip** of the whole phrase (tap to jump), a **chip strip** of the slices with a thin tappable **cut** between each pair (swipe to scroll), and ‹ › buttons for previous/next cut.
  - The **zoom view** shows ±~0.3 s around the selected cut, the cut fixed in the centre ("lo | ev"). **Dragging the wave moves the cut** (like trimming video in Photos): the audio slides under a fixed line, scrubbing as it goes; the slice after the cut plays on release. Precision comes from the zoom, not tiny handles.
  - Green ticks mark nearby sound starts; the cut snaps to them with a haptic tick (hold to drag without snapping).
  - Hear lo / Hear ev; Add cut (at the quietest dip of the current slice) / Remove cut (merge); Rename.
  - **Auto-slice** card: Words / Syllables, a Fewer ↔ More cuts slider, "Auto-slice again".
  - **Mac / mouse & keyboard:** the same screen, wider; markers can also be dragged directly in the overview; trackpad scroll/pinch zooms; ←/→ previous/next cut, ⇧←/⇧→ nudge 5 ms (⌥ for 1 ms), Space hear the slice after the cut, Return add cut, Delete remove cut.
- D21.20 **Output volume moves to the top**, merged with Sound on/off into one pill: speaker button (tap = mute, icon shows state) + volume slider. Volume belongs to you and your rig, not to a pack, so it isn't saved with packs. The bottom card keeps only the two per-pack controls, **Sensitivity** and **Voice/Synth mix**, side by side.
- D21.21 **Sliders, not knobs, on touch.** Knobs need a vertical or circular drag that's ambiguous next to scrolling, are small for fingers, and show their value less clearly. Mac/iPad wide layout may use knobs for the same controls later; the settings are the same either way.
- D21.22 **Volume pill shows level and setting.** The volume bar is also the live **output meter** (green fill moves with what's coming out), a white thumb is the volume setting, a faint tick is the recent peak, and the set level is written in dB ("−6 dB"). Muted: crossed-out speaker, meter hidden, thumb and dB value greyed and struck through, so you still see where it's set.
- D21.23 Talk "Say" box and the Ask-the-AI box are **multi-line** (grow to about 4 lines, then scroll).
- D21.24 **Replay the last note** (Synth first; useful in all modes): the plugin keeps the raw audio of the last note played (~1.5 s ring). "Replay E2" runs it through the *current* settings; with "Replay on change" on, releasing a slider replays it. Uses your real note, not a test tone, so what you hear is what you'll get. Safeguards: only when the guitar has been quiet for ~0.5 s (never layered over live playing), never while muted, ~1.5 s max, and a new change cancels the previous replay. Off by default in a "Stage" setting later if it surprises anyone live.
- D21.25 **Later: online sound library.** Start with built-in packs only. Design for later: packs are self-contained `.gspeak` files with a stable ID, version, author and licence in the manifest, so a simple central server (browse, download, later share/upload) can be added without changing the format. Library gets a "Browse online" section then.
- D21.26 Replay with no note played yet uses a **built-in E2** (a short recorded guitar E2 shipped with the plugin, so the guitar-shaping part has real audio to work on); after the first detected note it uses your last note.
- D21.27 **Pack ID format:** `gs_` + 16 alphanumeric characters (e.g. `gs_k3P9xQ2mVb7Lw0Za`), generated once when a pack is created, kept through renames and edits; Save a copy gets a new ID.
- D21.28 **Settings** (sliders button, top right) replaces the old "Advanced" button: Performance (Stage lock, Replay on change, Keep screen on), Input (source, guitar/voice channels, lowest string), Output (route, ear-safe limiter, mute on iPhone speaker), Talk and AI (AI service, speaking voice, default slicing), Foot pedal (MIDI on/off, button mapping), Sounds (folder, free up space), Advanced (**Full plugin screen** with all 15 scenes, diagnostics, about).
- Open: Sing colour (pink not liked); options board shows violet, teal, gold, coral beside Talk blue and Synth orange.

**Built (2026-12-02, late):** simple screen (`src/app/SimpleView`) on Mac; GuitarSynth + scene 15; volume/mix/synth host parameters; replay last note; packs (`src/app/PackStore`, settings-only `.gspeak` packs in Application Support/Guitar Speech/Sounds, tested by `tools/pack_test`); cut-based Edit slices for Talk (`src/app/EditSlicesView`, installs via installEditedPhonemeClip/V1Clip, previews via PluginProcessor::previewSamples). RAVE/ONNX now opt-in (`-DGUITAR_DSP_RAVE=ON`). Still to do: audio packs (recorded voice / edited slices saved into the pack), slicer accuracy test vs hand-tuned bundles, the simple screen on iPhone.

## 22. Speak Kits: your own sounds on any note (decisions 2026-12-03)

- D22.1 **Name: "Speak Kit"** ("Kit" on buttons: My kits, Save kit, Kit collection). Replaces "pack" in the app. File stays `.gspeak`. Chosen because a drum kit = sounds on pads, a Speak Kit = sounds on notes; it fits Sing, Talk and Synth; it doesn't clash with Logic's own Patch/Preset menus; and "Speak" stays true if the product grows beyond guitar (any pitched instrument that "speaks").
- D22.2 **Recording your own sounds** (guided recorder):
  - "Match a pitch" toggle, **on by default**: target shown ("Sing *ah* on A3"), live tuner; once held steady ~0.5 s a **3-2-1 countdown** starts (target note shown so the singer can find it again), then ~2 s recorded with the tuner still visible; the attack is trimmed automatically; Keep / Retry / play. Jump to any target note.
  - Toggle **off**: no tuner or target; record any word or sound (countdown, then record); it plays as recorded.
  - Sing voices need only 3-4 pitches per vowel; the pitch shifter covers the rest (bake afterwards, ~30 s on Mac).
- D22.3 **Mapping sounds to notes ("pluck to assign")**, like Logic's Learn assignment: press Assign on a sound, banner "Pluck the note for 'Hey!'...", the fretboard lights where it heard you. Two views: **table** (Note · Sound · range · preview) and **fretboard** (a dot + name on every fret that plays that pitch). Mapping is **by pitch, not by string** (E3 on A-7 and D-2 is the same note; the fretboard shows both, and says so). Per mapping: a range (from-to) and "follow my pitch" vs "play as recorded".
- D22.4 **Unmapped notes** (per kit): **Guitar** (dry guitar plays through; default for keyed kits, e.g. "lowest 5 notes are magic, the rest is my guitar") · **Nearest sound, pitched** (default for Sing voices) · **Nearest sound, as recorded** · **Silent**.
- D22.5 **Licences.** Every kit records licence + source. Bundling rule: CC0 / public domain = bundle freely; CC-BY = bundle with a credits screen; CC-BY-SA = only if we accept share-alike; non-commercial / unknown / commercial = user import only, never bundled, never shared online. "Royalty-free" sample packs usually forbid redistribution inside another library or instrument, so they are import-only. Creative Commons licences cover content (no source-code obligations, unlike the GPL for software).
- D22.6 **Starter content (priority: dig into this):** build bundled Speak Kits from CC0 libraries: Versilian **VSCO 2 Community Edition** and **VCSL** (both CC0, SFZ), plus CC0 items from the sfzinstruments / smpldsnds indexes (check each licence file; skip "unknown"). Import order: SFZ, then DecentSampler, Logic Sampler (EXS), SoundFont. Kontakt can't be imported (encrypted).
- D22.7 **Kit file layout (one format, built on .gspeak).** A kit is a normal `.gspeak` (zip) with `"mode": "kit"`. Rename it to `.zip` and you can read it:
  ```
  My Kit.gspeak
    manifest.json        kind "pack", id gs_..., name, mode "kit", author, licence, sourceUrl,
                         unmapped (0 guitar, 1 nearest pitched, 2 nearest as is, 3 silent),
                         sounds: [{ name, note, lo, hi, root, followPitch, gain, source, file }]
    sounds/E2.wav        24-bit mono WAV, its own sample rate
    sounds/A3.wav
    sounds/Fs3.wav       sharps are "s" (safe in file names and URLs)
    sounds/hey.wav       sounds not tied to one pitch use their own name
  ```
  File names are the root note when the sound follows pitch or sits on one note; clashes get `-2`, `-3`. The manifest is the truth (each sound points at its `file`), so the names are for people, and older files with other names still load. Sing/Talk/Synth packs keep the same manifest without a `sounds/` folder.
- Build order: keyed kits + pluck-to-assign + table/fretboard views + SFZ import, then the guided voice recorder, then starter kits from CC0 libraries, then an online kit library.

### 22.x Notes from 2026-12-03 (kit ideas, sources, sharing)

- **Later: upload your own kits to a central server** (Todd's request). Kits are already single `.gspeak` files with id, author and licence in the manifest, so an online library is "upload a file + list/search manifests". Needs: accounts, a licence choice at upload (default CC0 for own recordings; non-commercial/unknown never shared, D22.5), moderation, and dedupe by `gs_` id.
- **Comedy sources (bundle-safe):** VCSL/VSCO (CC0, already used); BigSoundBank (CC0/WTFPL/public domain, no conditions: crickets #1020, applause #2479, laughter); Freesound only with the CC0 filter; OpenGameArt CC0 items; Kenney (CC0, UI/impact). **Not bundle-safe:** Pixabay and Mixkit (no standalone redistribution), Zapsplat free tier, Sonniss GDC bundles (no re-publishing raw sounds), BBC RemArc (non-commercial), ElevenLabs free tier (attribution).
- **Kit ideas:** Comedy Tour (built), Slide Whistle (built), Game Show (ding/buzzer/drumroll/applause), Cartoon Foley (boing, zip, bonk, splat), Animal Choir (cats/dogs/goats, pitched), 8-bit Arcade (synthesised), Sci-Fi/Theremin (glide), Horror (stingers, creaks), Sports Arena (organ stabs, air horn synth, crowd), Beatbox (record your own mouth sounds, low strings = kick/snare/hat), Your Band's Catchphrases (record), Kids' Storytime (animal + magic sounds).

---

## 23. One UI, kit sharing, capture and the live note model (decisions 2026-12-04)

- **D23.1 One UI everywhere.** The product's screens (Sing/Talk/Synth, Speak Kits, kit editor, recorder) are custom-drawn JUCE components, where native UI frameworks add little. Building them again in SwiftUI and later Compose would triple the work and drift apart. So the JUCE UI is the UI on every platform, with **responsive layouts** (desktop / tablet / phone: same components, rearranged, touch-sized targets, no hover or right-click dependence). A **thin native shell** covers system features only: share sheet, document picker, permissions, in-app purchase, Sign in with Apple/Google later. JUCE's `ContentSharer` already covers the iOS/Android share sheet. Accepted costs: less native feel (scroll physics, Dynamic Type, VoiceOver is weaker in JUCE), and phone layouts must be designed, not shrunk. Existing SwiftUI Live Listen / Songs screens are kept until there is a reason to move them.
- **D23.2 Kit sharing in stages.**
  - *Stage 0 (now):* `.gspeak` is a registered document type on Mac and iOS (opening a file imports the kit); **Share kit…** (share sheet on iOS/Android, save-as on desktop) and **Open kit…**. No backend. Imported kits are untrusted files: size limits, safe unzip (no path traversal, no zip bombs), manifest validation, every WAV must decode.
  - *Stage 1 (later, Todd decides when):* official kit library as static files on a CDN plus an `index.json`; also how the iPhone app ships few kits and downloads the rest.
  - *Stage 2 (after the curated kits are solid):* community uploads. Thin backend (Todd's leaning: Better Auth with Apple/Google sign-in, a small Next.js or Node API, minimal web UI for admin/user management); UI stays in the app/plugin. Needs upload validation, licence choice at upload (D22.5), moderation (filter, report, block, contact info: required by Apple for user-generated content), DMCA takedown process, in-app account deletion. Not allowed to delay the first release.
- **D23.3 Capture, not a looper (yet).** A simple **Capture** panel: record the dry guitar, replay it through the current mode/kit, loop toggle, save WAV. Dry input is stored so a take can be auditioned through any kit (fast kit browsing and tuning). Takes are files, never inside the plugin state (keeps Logic projects small). Deferred: multi-layer looper (overdubs, tempo sync) and transcription to notes/tab (that depends on the live note model being good; offline transcription then comes cheaply).
- **D23.4 Live note detection: a trained model in a separate repo** (`guitar-live-notes`, run in its own chat). Hand-built detection on Todd's real let-ring takes scores precision 42 % / recall 29 %; Basic Pitch run live needs ~93 ms look-ahead (P 89 % / R 48 %, ~156 ms delay). Target: note-onset F1 ≥ 80 % at ≤ 40 ms latency, precision-first (a wrong note is worse than a missed one). Causal CNN+GRU sized for **RTNeural** (one C++ path on macOS, iOS, Android, Windows, Linux), ONNX secondary, trained on GuitarSet + Guitar-TECHS (both CC BY 4.0; attribution in the model card), optional string head for later string/fret detection. Todd's takes stay a **blind test set**, scored here with `tools/riff_eval` + `score.py`. **Integration into the app only after the model beats the gate on those takes.**
- **Datasets for later instruments** (2026-12-04 survey): bass — IDMT-SMT-Bass (research terms, not for shipped weights), Slakh2100 (CC BY 4.0, synthetic); voice — vocadito (small), MIR-ST500 (YouTube audio, not usable), VocalNotes (non-commercial); ukulele — nothing notable (fine-tune from guitar or record). The repo stays guitar-only for now; fork or extend later.


---

## 24. Talk slicing from the voice's own word timing (decisions 2026-12-05)

- **D24.1 Why Talk was ~80 %.** Typed Say in the Talk scene went through Piper + espeak (`PhonemeAlignedClipBuilder`): espeak labels, uniform phoneme durations, RMS snapping. That gave "sen|ten|ce", empty/sliver slices, and labels one off (the waveform drew `syllables` while the player stepped `words`).
- **D24.2 Default: Apple voice + its word marks, whole words** (Mac and iPhone). Apple (macOS 14 / iOS 17+) reports where each word starts; `byteSampleOffset` is in **bytes** (probe, §23 follow-up). It gives word marks only, no phoneme marks. Each slice's cut *and* label come from the same mark (`EngineAligner::slicesFromMarks`), stored in one list (`clip->words`) used by both the player and the display.
- **D24.3 Never shift labels.** If the marks don't match the typed words (count or text), the phrase is spoken **one word at a time** (`PerWordSynth`, 4 Apple synths in parallel, joined by `joinWordClips`); only if that fails, `WordAligner`.
- **D24.4 Cut placement.** A mark moves only to a real dip (≥ 6 dB quieter within ±25 ms); a mark inside fricative noise ("s", "th") cuts where the noise begins, so "start" keeps its "s".
- **D24.5 Settings > Talk:** *Split words into syllables* (count from espeak phonemes per word via `Syllabifier`; cuts only inside the word, at the quietest point near the phoneme-weighted position, each part ≥ 40 ms; labels split at vowel groups; words espeak or the spelling can't split stay whole; needs espeak, so Mac only for now), *Speak one word at a time*, *Use the older Piper voice* (Mac). Hand-hyphenated text ("gent-ly") keeps the hyphen path.
- **D24.6 Display:** highlights the slice the **next** pluck will play (`NoteSteppedTTSPlayer::nextSegmentIndex()`); each slice is at least as wide as its label; the count line says how it was sliced (voice timing / one at a time / from pauses).
- **Checks:** `tests/unit/audio/test_talk_slicing.cpp` on recorded Apple output (`tests/fixtures/engine_marks`, Todd's three sentences × Shelley/Samantha/Daniel): every slice is one typed word, in order. `GUITAR_SPEAK_TALK_DEMO=<folder>` runs the same sentences inside the real app, plucks through them (replay-last-note), saves screenshots, and transcribes each slice with whisper (a rough signal only: whisper adds words and drops 50–100 ms words like "a").
- **Open:** connected speech merges sounds across words ("words start" share one /s/; "typed sentence" → whisper hears "tides"), so some slices carry a neighbour's consonant. One word at a time avoids it at the cost of sentence melody. Syllables on iPhone need a phoneme source (no espeak there).


---

## 25. Speak Kits v2: 62 built kits, GM drums, loops and previews (decisions 2026-12-05)

The kit builder (`tools/kitbuilder`, README there has the full format and kit list) made 62 kits: 9 drum kits and 53 instruments, from our own synthesis and CC0 libraries (Virtuosity Drums, VSCO 2 CE, VCSL). Format v2 extends D22.7; older kits play exactly as before.

- **D25.1 Every drum kit carries the full GM Level 1 percussion map.** All 47 sounds (keys 35–81), each tagged with its `gm` key, `drumMap: "gm1"`. Any GM drum track plays on any of our kits, and switching kits keeps every drum in its place.
- **D25.2 The guitar layout is separate from the kit (`layout: "guitar-drums-v1"`).** The core kit is in first position (frets 0–4), every open string is a main voice (open E kick, A snare, D closed hi-hat, G ride, B crash), and Latin percussion climbs the high E string; all 47 GM sounds are reachable from E2 to D6. Each sound's `lo`/`hi` is its guitar note. Drum kits have two ways in, both landing on the same samples: guitar note → layout → GM key → sound, and (later) MIDI channel 10 note = GM key → sound. A second layout, "GM direct" (guitar note number = GM key, with an octave offset), can be added for people who think in MIDI notes.
- **D25.3 Kits carry MIDI identity.** Melodic kits: `gmProgram` (General MIDI 1–128): an imported MIDI channel with that program picks this kit. Drum kits: `gsDrumKit` (Roland GS / GM2 drum set: 1 Standard, 9 Room, 17 Power, 25 Electronic, 26 TR-808, 33 Jazz, 49 Orchestra). Later, MIDI out: the guitar's drum hits leave as GM keys on channel 10, so the guitar can play Logic Drummer or any drum machine.
- **D25.4 Format v2 fields** (all optional; `formatVersion: 2` marks them). Kit: `kitType` (`"drums"`/`"melodic"`), `category`, `description`, `tags`, `credits`, `transpose` (documentation only: semitones above the guitar, already folded into `root`), `play` (`followPitch`, `followDynamics`, `sustain` `"hold"`/`"natural"`, `attackMs`, `releaseMs`, `fold`, `naturalRange`, `chokeGroups`), `gmProgram`, `gsDrumKit`, `drumMap`, `layout`, `preview`. Sound: `gm`, `loopStart`/`loopEnd` (sample frames of a seamless, crossfaded sustain loop, at that WAV's own rate), `recordedRoot` (true pitch of the recording). Several sound entries may point at the same file (octave-folded zones).
  - *How the app plays it* (`tools/kitbuilder/reference_player.py` is the executable spec): `sustain: "hold"` + a loop → the sound loops while the string rings (the read wraps across the seam; the fractional position is kept); on release it keeps looping under a `releaseMs` fade (default 150 ms), never jumping. A looping sound also fades once the strings have been quiet for 60 ms, so nothing loops on over silence. Choke groups: a hit fades the other ringing sounds of its group in ~10 ms (closed hi-hat cuts the open one; drum kits list `[[42,44,46],[78,79],[80,81]]`). `KeyedPlayer::findGm` / `Pack::soundForGm` find a drum by GM key, for MIDI later.
  - *Saving keeps it all* (`PackStore`): every field the app doesn't edit is kept in `Pack::extra` / `KitSound::extra` and written back, so "save a copy", rename and import never lose data, including fields from future versions. Each sound keeps its bit depth (kit samples stay 16-bit; new recordings are 24-bit). Zones that share a recording are written once. Editing a kit's sounds or note mapping **drops its preview** (it no longer sounds like the kit); replacing or trimming a recording drops that sound's loop.
  - *Untrusted-file caps* (D23.2): preview ≤ 2 MB, ≤ 30 s, plain file name; loop points inside the sound and in order, otherwise ignored; `gm`/`recordedRoot` 0–127.
- **D25.5 Size budget per kit:** synth ≤ 2 MB, sampled ≤ 3 MB, acoustic drums ≤ 3.5 MB (Orchestra Percussion is 3.96 MB, accepted). Kit WAVs are 16-bit mono 44.1 kHz (Lo-Fi Kit 22.05 kHz); 16-bit instead of D22.7's 24-bit halves the size with no audible loss for these sounds.
- **D25.6 Previews in every kit.** `preview: {"file": "preview.mp3", "seconds": 12.4, "format": "mp3"}`: a listening demo (mono MP3, 96 kbps, 9–15 s) rendered through the reference player, stored (not deflated) in the kit. A copy, `<Kit>.preview.mp3`, sits beside each kit for a download server to list. In the Sounds list each kit with a preview has a ▶︎/■ button: the list reads manifests only; the bytes are read and decoded (system decoder: Core Audio on Mac, iPhone and in the AU) on a background thread when ▶︎ is pressed, then handed to the audio thread by pointer swap and mixed after the effects and bypass, before the output volume. One at a time; it stops when another starts, the list closes, a sound is picked, the output is muted (none start while muted), or the guitar is played.
- **D25.7 The manifest matches PackStore, with transpose and folding baked into `root`.** `{"version":1,"kind":"pack","savedBy":...,"pack":{...}}`, the app's own fields set the way the built-in kits use them (sampled sustained instruments: glide/followLevel off; Sine Theremin: glide + followLevel + legato; decaying sounds: letRing; drum kits: unmapped 3, silent). The app plays rate = 2^((note − root)/12), so `transpose` and octave-fold shifts are folded into each sound's `root`; guitar notes beyond an instrument's real range play in another octave instead of being stretched. The recording's true pitch is kept as `recordedRoot`. Four kits were renamed to avoid built-in names: Soft Music Box, Sine Theremin, Kenya Kalimba, 8-bit Arcade Jingles.
- **Shipping (for now):** all 62 kits are bundled in the app for QA, from gitignored `assets/kits/Drums` and `assets/kits/Instruments` (unzip the kit zips there; ~96 MB stays out of git). Every build copies them into the Mac app, the AU and the iPhone app (the iPhone app grows to ~171 MB). Downloading them instead (Stage 1 of D23.2) comes later; each kit is self-contained with a stable `gs_` id and its own preview, ready for a server `index.json`. The drum zip came from an earlier builder (flat manifest); `tools/kitbuilder/upgrade_manifest.py` rewrites such kits in the app schema.
- **iPhone:** built-in kits come from the app bundle, so the app and the AUv3 both see them. Kits the user saves go to the app's `Documents/Sounds`; the AUv3 is a separate sandbox and does **not** see those yet. The shared App Group container §20 called for isn't set up (it needs an App Group on the Apple developer team).
- **Checks:** `tests/unit/app/test_pack_store_v2.cpp` (round trip, copy, rename, import, edits, caps, a real kit, preview decode), `tests/unit/audio/test_keyed_player_v2.cpp` (still sounding at 5 s, no seam click, smooth mute fade, ends on silence, unchanged without hold, glide, choke within 10 ms, GM lookup), `tools/kit_check` (62 kits, 0 failed), `GUITAR_SPEAK_KIT_DEMO=<folder>` (in the real app: 62/62 previews decode, ▶︎ plays, closing the list stops it, no preview while muted).
- **Known, accepted:** French Horn has one 8-semitone stretch (a gap in the source recordings); the validator flags two noisy pizzicato notes; Sitar runs a little quieter than other kits; Orchestra Percussion is slightly over budget.
- **Drums ring out (decided 2026-12-05).** Drum kits (`kitType: "drums"`) play every hit to its end, so a crash rings under the next kick; only choke groups and a six-voice limit (oldest fades) cut sounds, and drums fire only on a pick attack (not on pitch drift). Detection stays on the single-note path (not let-ring).
- **Sounds list labels (2026-12-05).** Kits are their own family (purple, **Kits** filter chip; the Talk chip no longer lists them). The badge says what a kit is: **Drums**, **Instrument**, or **Sounds** (effects and voices). v2 kits say it with `kitType`; older kits count: mostly pitched sounds = an instrument. The kit's family (`category`: Woodwinds, Drums / Acoustic…) leads the detail line, then size and description.


---

## 26. Ask the AI: on-device first, cloud and local as fallbacks (decisions 2026-12-06)

- **D26.1 Apple Intelligence first on Apple devices.** Apple's on-device model (Foundation Models framework, macOS 26 / iOS 26+, Apple silicon / Apple Intelligence iPhones): free, private, offline, no key. A small (~3B) model, right for short spoken replies. Swift-only API, so a small bridge (`src/ai/AppleLlmBridge.swift`, three C functions) is built with swiftc into a static library and weak-linked; the app still runs on older systems and reports why it's unavailable. Measured on the Mac: 3.3 s for the first answer, under 1.5 s after.
- **D26.2 One chain, configured in Settings > Ask the AI:** ask first (Apple / Claude / Ollama), then the others switched on, in the order Apple, Claude, Ollama (`FallbackLlmClient`; the reply says who answered, the error says why each one couldn't). Defaults: Apple first, all on.
- **D26.3 Claude is the cross-platform answer.** It's the option on every platform (Windows and Android until their on-device models are added). Default model `claude-opus-5-5` (Sonnet 5.5 / Haiku 5.5 selectable), effort `low`, text read after the thinking block, server-side fallback on Opus/Sonnet.
- **D26.4 Ollama stays as a local option** (development, offline Macs without Apple Intelligence). An empty model choice picks an installed one; a name that isn't installed falls back to the same family.
- **Later:** Android (Gemini Nano via ML Kit GenAI / AICore) and Windows (Phi Silica / Windows AI APIs on Copilot+ PCs) slot in as more `ILlmClient`s in the same chain. The App Group (§25) matters for the AUv3 only for downloaded kits, not for the AI (the model is a system service).
