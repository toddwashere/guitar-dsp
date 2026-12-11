# Guitar Speech for iOS

The SwiftUI app for iPhone (decision D2 in `docs/superpowers/specs/2026-12-01-mobile-port-design.md`).

**Home screen: Live Listen.** Tap **Start listening** and the app shows, live:
- **Chord** (instant, ~0.2–0.3 s after you change) and **single note + tuner** (fast lane, our own signal processing on every input buffer)
- **Tab**: an endless tab line of the notes you pick and the chords you strum; tap a chord name for its diagram
- **Tempo** and a beat light (Music Understanding, every 2 s)
- **Key**, energy and instruments (Music Understanding, every 6 s)

See `docs/superpowers/specs/2026-12-01-mobile-port-design.md` §15 for how the three lanes work. The **flask** button opens the **Lab**: the original M0 test screen for recording a take or analyzing a file, with timings and the raw JSON.

Requirements: Xcode 27 (macOS Tahoe 26.6+ or macOS 27), and an iPhone on iOS 27 with Developer Mode on. Music Understanding is iOS 27+, so use the real phone, not the Simulator.

## Run it (first time)

1. Open `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj` in Xcode 27.
2. Click the **GuitarSpeak** project in the sidebar, then the **GuitarSpeak** target, then **Signing & Capabilities**.
   - Leave **Automatically manage signing** on.
   - **Team:** pick your *Personal Team* (your Apple ID).
   - If Xcode says the bundle ID is taken, change `com.toddbfisher.guitarspeech.lab` to something unique, e.g. add `.dev`.
3. Plug in the iPhone, unlock it, and pick it as the run destination in the toolbar.
4. Press **Run** (⌘R).
5. The first time only, the iPhone will refuse to open the app. On the phone, go to **Settings → General → VPN & Device Management**, tap your Apple ID, then **Trust**. Run again.
6. Allow microphone access when asked.

If the build fails, copy the errors from Xcode's Issue navigator (⌘5) and paste them to Claude.

## What to test (M0 checklist)

Do each test once with the **built-in mic** and once with the **iRig Pro Duo I/O** plugged in (guitar on input 1, mic on input 2). The **Input** line in the app shows which device is active.

| # | Play | Watch for |
|---|---|---|
| 1 | 15 s, a simple strummed progression in a known key and tempo (play to a metronome) | Is the key right? Is the BPM close to the metronome? |
| 2 | 15 s, the same thing while singing over it | Does **Vocal** activity go up? Does the key still hold? |
| 3 | 30 s, two parts with a clear change (quiet verse, then loud chorus) | Do sections or phrases split at the change? Does pace go up? |
| 4 | 10 s, single-note riff | Key and BPM on sparse playing |
| 5 | A full song file (Analyze an audio file…), e.g. a song in Files | Analysis time on a full mix, as a baseline |

For each run, note **Analysis time** and **× real time**, then tap **Share text summary** and AirDrop it to the Mac (or paste it into the chat).

Recordings are saved in **Files → On My iPhone → GuitarSpeak → Recordings**, so you can replay them or analyze them again.

## Layout

```
GuitarSpeak/
  GuitarSpeakApp.swift          app entry (opens RootView)
  RootView.swift                tab bar: Live · Songs · Speak; one shared LiveListener + TakeStore
  Live/
    LiveDashboardView.swift     Live tab: big chord + note/tuner, key · tempo · energy row, instruments, 60 s timeline
    LiveListener.swift          input capture + the three analysis lanes
    FastLane.swift              chord + single-note detection (port of prototypes/fastlane_reference.py)
    SampleRing.swift            rolling audio buffer + input tap
  Settings/
    SettingsView.swift          gear on Live/Songs: screen awake, flats, chord shapes, take leveling, input info, Lab
  Songs/
    SongsView.swift             Songs tab: record a take with the live tab (full screen in landscape) + list of takes
    TakeDetailView.swift        one take: playback, Tab view (scrolls sideways) and bar-by-bar Chart view
    Take.swift                  Take model, TakeStore (Documents/Takes/<id>/take.json + audio.caf), TakePlayer
  Tab/
    TabStaffView.swift          draws the six-line staff (shared by the live strip and saved takes) + layout maths
    TabStripView.swift          live scrolling tab: span scales with width, chords spaced so they never overlap
    ChordDiagramView.swift      chord box + the sheet shown when a chord is tapped
    ChordShapes.swift           24 chord voicings + Fretboard (string/fret chooser)
  Analysis/AnalyzerWarmup.swift loads the models at launch (first analysis is ~8–10 s otherwise)
  Audio/LevelNormalizer.swift   boosts quiet audio before analysis
  ContentView.swift             Lab screen (M0): record / import → analyze → results
  ReportView.swift              result sections + share text
  Analysis/
    MusicAnalyzer.swift         platform-neutral MusicReport + MusicAnalyzer protocol
    AppleMusicAnalyzer.swift    Music Understanding implementation (iOS 27+)
  Audio/
    InputRecorder.swift         AVAudioSession (.measurement) + WAV recording, route display
```

The project uses a **synchronized folder**: any `.swift` file added under `GuitarSpeak/` is picked up automatically, with no project-file edits.

**If the project file won't open** (it was written by hand): in Xcode choose File → New → Project → iOS App. Name it `GuitarSpeak`, Interface SwiftUI, and save it somewhere temporary. Delete its `ContentView.swift` and `GuitarSpeakApp.swift`, then drag this `GuitarSpeak/` source folder into it. Set iOS Deployment Target to 27.0, and add *Privacy – Microphone Usage Description* to the target's Info tab.

## Tuning the fast lane
`prototypes/fastlane_reference.py` is the reference version of the chord and note detector. Run it against recordings in `test-results/Recordings/` (`python3 prototypes/fastlane_reference.py`, which needs numpy + scipy) and keep `FastLane.swift` in step with any parameter change.

## Using the app
- **Live:** tap *Start listening*. Tap the big chord (or a trail chip) for its diagram. The eraser clears the history (chords, timeline, key) to start a new song; the gear opens Settings (the M0 lab is in there).
- **Songs:** tap *Record a take*, play, then *Stop & save take*. The take opens with Tab and Chart views and playback. Turn the phone sideways while recording for a full-screen tab. Swipe left on a take to delete it. On a take's page: play, scrub, *New take*, rename (pencil), and ⋯ → share audio or delete. Takes are also in Files → GuitarSpeak → Takes.
- **Speak:** placeholder for the Guitar Speech voices.

## Next
- Songwriter mode: lyrics from SpeechAnalyzer under the chords in the Chart view, ChordPro export.
- Per-channel routing for the iRig Pro Duo I/O (guitar → chords and notes, vocal → singing).
- Key-aware chord preference; 7th chords.
- Port the fast lane to shared C++ for the Mac plugin and Android.
