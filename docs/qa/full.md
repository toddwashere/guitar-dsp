# Full checklist (before every external beta)

Run it on the uploaded TestFlight build.
Start a results file: `scripts/qa/new-results.sh full --device "<your iPhone>"`.
Skip a row whose feature is not in this build yet, and write "not in build" in Notes.

## First: the smoke checklist

Run every smoke row first: S01, S02, S03, S04, S05, S06, S07, S08, S09, S10 ([smoke.md](smoke.md)).
The results file includes them.

## Audio routes and interruptions

| ID | Check | Steps | Expected | Result (pass/fail) | Notes | Source |
|---|---|---|---|---|---|---|
| F01 | Wired headphones | Plug in wired headphones and play. | Clean sound in the headphones, no delay you can feel. | | | Q06 |
| F02 | USB interface | Plug the guitar into a USB interface and play. | The app uses the interface for input and output. | | | Q06 |
| F03 | Bluetooth warning | Connect Bluetooth headphones and open the app. | A warning says Bluetooth adds delay. | | | Q06 |
| F04 | Unplug mid-play | Pull the interface or headphones while a note rings. Plug back in. | No crash or blast of sound. The feedback rule mutes, then sound returns. | | | G25.3 |
| F05 | Phone call | Call the phone while playing, answer, hang up. | Audio stops for the call and comes back after. | | | Q06 |
| F06 | Siri | Invoke Siri while playing, then dismiss it. | Audio comes back. | | | Q06 |
| F07 | Other audio apps | Play music in another app, then switch back and play. | No crash. Both behave sensibly and sound recovers. | | | Q06 |
| F08 | Background and foreground | Send the app to the background for a minute, then return. | It resumes with the same kit and settings. | | | Q06 |
| F09 | Low battery mode | Turn on Low Power Mode and play for five minutes. | No dropouts or crackles. | | | Q06 |

## Sound and playing

| ID | Check | Steps | Expected | Result (pass/fail) | Notes | Source |
|---|---|---|---|---|---|---|
| F10 | All kit categories | Browse every category. Preview and play a few kits from each. | Every kit loads and plays. | | | G06.1, F05.2, F11.1 |
| F11 | Packs round trip | Load every voice pack. Save a copy of a pack and reopen it. | Every pack loads. The copy opens and sounds the same. | | | F11.1 |
| F12 | Kit expression | On a flute or strings kit, play a slow bend and wide vibrato, then strum chords. | Bends are smooth with no steps. Chords do not warble. | | | G05.1, G05.2 |
| F13 | Kit dynamics and sustain | Pick softly, then hard. Hold a sustained note until it dies, then mute. | Soft and hard differ clearly. The note fades with the string and stops fast on mute. | | | G05.3, G05.4 |
| F14 | All factory rigs | Play each factory rig on the Mac and the iPhone. | None sounds bad. Note any that do. | | | G08-G10.1 |
| F15 | Wah and octave | Try wah with the on-screen pedal, an expression pedal and auto mode. Play notes and chords through octave. | Wah follows each control. Single notes are clean; chords may warble. | | | G08-G10.2, G08-G10.3 |
| F16 | Your own captures | Load a `.nam` file and an IR. Save a rig with them and reopen it. | Both load and the saved rig restores them. | | | G08-G10.4 |
| F17 | Vowel talk box | Drag the XY pad while holding a chord. Try an expression pedal and auto mode. | The vowel follows your moves. | | | G12.1 |
| F18 | Mic talk box | Mac with the 18i20: guitar in 1, mic in 2, headphones. Say "talk box" while playing, then stay quiet. | Words are clear. Mic bleed does not open it when you are silent. | | | G12.2 |
| F19 | Looper with pedal | With a MIDI or Bluetooth pedal, record, overdub, undo and save hands-free. | Every step works from the pedal. | | | G07.2 |
| F20 | Loop timing | Let a loop run for a few minutes. Listen at the loop point and to the overdubs. | No clicks or drift. Overdubs line up; note any offset. | | | G07.3, G07.4 |
| F21 | Tone listening check | Compare Sing, Talk, Synth and three kits with the last build on Mac and iPhone. Todd approves sound changes. | No unplanned change in sound. | | | F07.1, F06.1, G08-G10.1 |
| F22 | CPU and memory glance | Switch rigs while playing. Watch CPU in Settings > Advanced and memory in Xcode. | No crackles. CPU and memory stay steady. | | | G08-G10.5 |

## Detection

| ID | Check | Steps | Expected | Result (pass/fail) | Notes | Source |
|---|---|---|---|---|---|---|
| F23 | Tuner | Tune each string on the iPhone mic and on an interface. | The needle is steady. | | | Q10.1 |
| F24 | Single notes | Play slow and fast lines on a Speak Kit, including the low strings. | No wrong or late notes. | | | Q10.2 |
| F25 | Chords | Strum songs you know (open, barre, slash chords), then a single-note melody. | Chords are right, quick and steady. The melody shows "no chord". | | | Q11.1, Q11.2 |
| F26 | GS Lab chords and notes | In GS Lab, strum Bm-G-D-A and pick Mary Had a Little Lamb. | Chords and notes read as before. | | | F09.1 |
| F27 | GS Lab takes | Open old takes, record a new one, view Tab and Chart. | Old and new takes open and both views show. | | | F10.1 |
| F28 | Draft tab | Record a short riff and a fingerpicked pattern, save, open the draft tab. | The tab is close. Note the worst mistakes. | | | R05-R07.1 |

## App, hosts and store rules

| ID | Check | Steps | Expected | Result (pass/fail) | Notes | Source |
|---|---|---|---|---|---|---|
| F29 | Host matrix | Run the hosts in [hosts.md](hosts.md) (from G21): Logic, GarageBand, AUM. Pick a kit and rig, save, reopen. | Each host loads the plugin and restores the kit and rig. | | | G21.1, G21.2, F06.1 |
| F30 | Imported kit in a host | Import a kit in the app, then open the plugin in a host. | The kit is there. | | | G21.3 |
| F31 | Mac app, songs and Ask the AI | Open the Mac app. Check kits and songs, then use Ask the AI. | Kits and songs appear. Ask answers (Apple first, then Claude, then Ollama). | | | F08.1 |
| F32 | iPhone kits and logs | Open the kits list and the logs or diagnostics screen. | Kits load and logs show. | | | F08.2 |
| F33 | iPhone feel | Use the app for 10 minutes: type in Say and Ask, switch modes, change kits, move sliders, scroll. | It feels like an iPhone app. Note what does not. | | | G24.1 |
| F34 | AI consent flow | Turn on Claude in Settings. Then withdraw consent. | The consent screen shows before anything is sent. After withdrawing, Claude is off. | | | L02.2 |
| F35 | Send diagnostics | Settings > Help > Send diagnostics. Open the shared files. | The share sheet shows the files. Nothing private is in them. | | | Q05.1 |
| F36 | Download size | Look at the app size in TestFlight. | No unexplained jump from the last build. | | | G06.2 |
