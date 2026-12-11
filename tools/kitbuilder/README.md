# Guitar Speech kit builder and kit format v2

Builds the bundled Speak Kits (`.gspeak`) from our own synthesis and CC0 sample
libraries, checks them, and renders a demo of each.

## Setup

```
cd tools/kitbuilder
python3 -m pip install -r requirements.txt   # numpy, scipy, soundfile, numba, matplotlib; ffmpeg must be on PATH
./setup_sources.sh                            # CC0 sources -> ./src (blobless sparse git clones, see below)
```

`build.py` builds the sampled kits from three CC0 libraries on GitHub: Virtuosity
Drums, VSCO 2 CE and VCSL. `setup_sources.sh` makes blobless sparse clones of
them under a local `src/` folder; `build.py` then checks out only the sample
files each kit needs (`fetch.sh`), so nothing near the libraries' full size is
downloaded (Virtuosity Drums' `Samples` folder is checked out whole).
The synthesized kits need no sources.

Paths: sources from `GS_KITS_SRC` (default `./src`), kits to `GS_KITS_OUT`
(default `./kits_out`); `build.py` also takes `--src DIR` and `--out DIR`.

## Run

```
python3 build.py all            # build every kit -> kits_out/{Drums,Instruments}
python3 build.py drums jazz      # one group, builders whose function name contains "jazz" (kit_jazz)
python3 validate.py <kits dir>  # check every kit from the files alone
python3 audition.py             # render a demo mp3 per kit through reference_player.py
python3 add_previews.py         # embed preview.mp3 in each kit (build.py does this for you)
python3 upgrade_manifest.py <kit.gspeak>...   # early builder output (flat manifest) -> the app schema
```
Rebuilding is deterministic: same sounds, same kit IDs (`gs_` + 16 characters derived from the kit's slug).

## Into the app

The kits ship inside the app for now (2026-12-05): unzip them into
`assets/kits/Drums` and `assets/kits/Instruments` (both gitignored, so the
~96 MB of audio stays out of git) and every build copies them into the Mac
app, the AU and the iPhone app. Check them with the app's own loader:
`build-tests/tools/kit_check_artefacts/RelWithDebInfo/kit_check assets/kits/*/*.gspeak`.
The plan is to download them instead later (each kit is self-contained with a
stable id and its own preview, ready for a server `index.json`).

The app plays format v2 as `reference_player.py` describes (design doc §24):
sustain loops for `play.sustain: "hold"` kits, `releaseMs` fades, choke groups,
GM key lookup, and the preview button in the Sounds list.

## Kit format v2 (extends D22.7)

**Matches the app (PackStore, 2026-12-05):** `manifest.json` is `{"version":1,"kind":"pack","savedBy":...,"pack":{...}}`, and the app's
own fields (`mix`, `sensitivityDb`, `tone`, `wah`, `glide`, `glideMs`, `legato`, `followLevel`, `letRing`, `unmapped`) are
set the way the built-in kits use them. `transpose` and octave-fold `shift` are folded into each sound's `root`
(the app plays rate = 2^((note − root)/12)); the recording's true pitch is kept as `recordedRoot`. Every kit was
loaded through the app's own `PackStore::read`, compiled from the repo (all 62 load, every sample present).
The fields below are extras inside `pack` that today's app ignores.
A kit is still a zip renamed `.gspeak` with `manifest.json` + `sounds/*.wav` (mono, 16-bit, 44.1 kHz; Lo-Fi Kit is 22.05 kHz).
16-bit instead of D22.7's 24-bit halves the size with no audible loss for these sounds.

New manifest fields (all optional for older players; `formatVersion: 2` marks them):

| Field | Where | Meaning |
|---|---|---|
| `formatVersion` | kit | 2 |
| `kitType` | kit | `"drums"` or `"melodic"` |
| `category`, `description`, `tags`, `credits`, `version` | kit | For the Sounds library and the future online library |
| `gmProgram` | melodic kit | General MIDI Level 1 program (1–128) this kit stands for. An imported MIDI channel with that program picks this kit. |
| `gsDrumKit` | drum kit | Roland GS / GM2 drum-set program (1 Standard, 9 Room, 17 Power, 25 Electronic, 26 TR-808, 33 Jazz, 49 Orchestra). |
| `drumMap` | drum kit | `"gm1"`: every kit contains all 47 GM Level 1 percussion sounds (keys 35–81). |
| `layout` | drum kit | `"guitar-drums-v1"` (below). |
| `transpose` | kit | Documentation only: semitones the kit sits above the guitar (flute +12, bass −12). Already folded into `root`. |
| `play` | kit | Instrument behaviour defaults: `followPitch` (`"start"`, `"continuous"`, `"off"`), `followDynamics`, `sustain` (`"hold"`, `"natural"`), `attackMs`, `releaseMs`, `fold`, `naturalRange`, `chokeGroups` (drums: hi-hats 42/44/46, cuica, triangle). |
| `preview` | kit | `{"file": "preview.mp3", "seconds": 12.4, "format": "mp3"}`: a listening demo (mono MP3, 96 kbps, at most 20 s) rendered through the reference player. A copy, `<Kit>.preview.mp3`, sits beside each kit for a download server to list. |
| `gm` | drum sound | GM percussion key of this sound. |
| `loopStart`, `loopEnd` | sound | Sample frames of a seamless (crossfaded) sustain loop. |
| `recordedRoot` | sound | True pitch of the recording. Where it differs from `root` by more than `transpose`, the zone is octave-folded: guitar notes beyond the instrument's real range play in another octave instead of being stretched far. |

Several sound entries may point at the same `file` (octave-folded zones).

### How a kit plays (reference_player.py is the executable version)
- Guitar note `g` → the entry with `lo ≤ g ≤ hi`.
- `followPitch` sounds: rate = 2^((g + transpose + shift − root)/12). Others play as recorded.
- `sustain: "hold"` and a loop: loop `loopStart..loopEnd` while the note is held; on release keep looping under a `releaseMs` fade. Never jump positions at release (that clicks).
- Drum kits have two ways in, both landing on the same samples:
  - **Guitar:** note → `guitar-drums-v1` layout → GM key → sound.
  - **MIDI file / MIDI in:** channel 10 note = GM key → sound. Any GM drum track plays on any of our kits, and switching kits keeps every drum in its place.
  - **MIDI out (later):** the guitar's drum hits leave as GM keys on channel 10, so the guitar can play Logic Drummer or any drum machine.

### Guitar drum layout `guitar-drums-v1`
The core kit is in first position (frets 0–4), every open string is a main voice, and Latin percussion climbs the high E string. All 47 GM sounds are reachable from E2 to D6.
A second layout, "GM direct" (guitar note number = GM key, with an octave offset setting), can be added for people who think in MIDI notes.

| Guitar note | Where | GM key | Sound |
|---|---|---|---|
| E2 (40) | E string, fret 0 | 36 | Bass Drum 1 |
| F2 (41) | E string, fret 1 | 35 | Acoustic Bass Drum |
| F#2 (42) | E string, fret 2 | 37 | Side Stick |
| G2 (43) | E string, fret 3 | 41 | Low Floor Tom |
| G#2 (44) | E string, fret 4 | 43 | High Floor Tom |
| A2 (45) | A string, fret 0 | 38 | Acoustic Snare |
| A#2 (46) | A string, fret 1 | 40 | Electric Snare |
| B2 (47) | A string, fret 2 | 39 | Hand Clap |
| C3 (48) | A string, fret 3 | 45 | Low Tom |
| C#3 (49) | A string, fret 4 | 47 | Low-Mid Tom |
| D3 (50) | D string, fret 0 | 42 | Closed Hi-Hat |
| D#3 (51) | D string, fret 1 | 44 | Pedal Hi-Hat |
| E3 (52) | D string, fret 2 | 46 | Open Hi-Hat |
| F3 (53) | D string, fret 3 | 48 | Hi-Mid Tom |
| F#3 (54) | D string, fret 4 | 50 | High Tom |
| G3 (55) | G string, fret 0 | 51 | Ride Cymbal 1 |
| G#3 (56) | G string, fret 1 | 53 | Ride Bell |
| A3 (57) | G string, fret 2 | 59 | Ride Cymbal 2 |
| A#3 (58) | G string, fret 3 | 54 | Tambourine |
| B3 (59) | B string, fret 0 | 49 | Crash Cymbal 1 |
| C4 (60) | B string, fret 1 | 57 | Crash Cymbal 2 |
| C#4 (61) | B string, fret 2 | 55 | Splash Cymbal |
| D4 (62) | B string, fret 3 | 52 | Chinese Cymbal |
| D#4 (63) | B string, fret 4 | 56 | Cowbell |
| E4 (64) | e string, fret 0 | 60 | Hi Bongo |
| F4 (65) | e string, fret 1 | 61 | Low Bongo |
| F#4 (66) | e string, fret 2 | 62 | Mute Hi Conga |
| G4 (67) | e string, fret 3 | 63 | Open Hi Conga |
| G#4 (68) | e string, fret 4 | 64 | Low Conga |
| A4 (69) | e string, fret 5 | 65 | High Timbale |
| A#4 (70) | e string, fret 6 | 66 | Low Timbale |
| B4 (71) | e string, fret 7 | 67 | High Agogo |
| C5 (72) | e string, fret 8 | 68 | Low Agogo |
| C#5 (73) | e string, fret 9 | 69 | Cabasa |
| D5 (74) | e string, fret 10 | 70 | Maracas |
| D#5 (75) | e string, fret 11 | 71 | Short Whistle |
| E5 (76) | e string, fret 12 | 72 | Long Whistle |
| F5 (77) | e string, fret 13 | 73 | Short Guiro |
| F#5 (78) | e string, fret 14 | 74 | Long Guiro |
| G5 (79) | e string, fret 15 | 75 | Claves |
| G#5 (80) | e string, fret 16 | 76 | Hi Wood Block |
| A5 (81) | e string, fret 17 | 77 | Low Wood Block |
| A#5 (82) | e string, fret 18 | 78 | Mute Cuica |
| B5 (83) | e string, fret 19 | 79 | Open Cuica |
| C6 (84) | e string, fret 20 | 80 | Mute Triangle |
| C#6 (85) | e string, fret 21 | 81 | Open Triangle |
| D6 (86) | e string, fret 22 | 58 | Vibraslap |

## Sources and licences
- **Synthesized by us** (CC0): 808, 909 and 8-bit drums; all organs; all synths; theremin, sitar, steel drum, music box; 8-bit kits (the Game Over jingle is an original melody).
- **Virtuosity Drums** (Versilian Studios & Karoryfer, CC0): acoustic kits and Latin percussion.
- **VSCO 2 Community Edition** (Versilian Studios, CC0): strings, brass, woodwinds, orchestral percussion.
- **VCSL** (Versilian Studios, CC0): sax, harmonica, ocarina, mallets, bells, kalimba, harp, harpsichord, piano, TX81Z, claps, woodblocks.
No attribution is required for CC0; the kits credit the sources anyway.

## Notes from checking
- Libraries name octaves inconsistently (some use middle C = C3), so octaves are set from known instrument ranges, and the pitch tracker decides for ones whose range is ambiguous. The validator flags a pitch only when two independent methods agree.
- VCSL's pipe organ had samples sounding an octave or more off their names; Church Organ is synthesized instead.
- French Horn: the source recordings skip a stretch of notes, so one zone stretches 8 semitones.

## Kits
| Kit | Category | Size | GM / GS |
|---|---|---|---|
| Acoustic Studio Kit | Drums / Acoustic | 3.28 MB | GS 1 |
| Jazz Kit | Drums / Acoustic | 3.34 MB | GS 33 |
| Lo-Fi Kit | Drums / Acoustic | 1.52 MB |  |
| Power Rock Kit | Drums / Acoustic | 3.43 MB | GS 17 |
| Room Kit | Drums / Acoustic | 3.44 MB | GS 9 |
| 8-bit Drums | Drums / Electronic | 0.47 MB |  |
| 808 Drum Machine | Drums / Electronic | 1.47 MB | GS 26 |
| 909 Electronic | Drums / Electronic | 1.42 MB | GS 25 |
| Orchestra Percussion | Drums / Orchestral | 3.73 MB | GS 49 |
| 8-bit Arcade | 8-bit | 0.63 MB | 81 |
| 8-bit Bass | 8-bit | 0.34 MB | 39 |
| 8-bit Lead | 8-bit | 0.33 MB | 81 |
| 8-bit Square | 8-bit | 0.36 MB | 81 |
| Glockenspiel | Bells | 0.65 MB | 10 |
| Hand Chimes | Bells | 2.05 MB |  |
| Music Box | Bells | 1.07 MB | 11 |
| Tubular Bells | Bells | 1.04 MB | 15 |
| Brass Section | Brass | 1.43 MB | 62 |
| Brass Stabs | Brass | 0.32 MB | 57 |
| French Horn | Brass | 1.04 MB | 61 |
| Trumpet | Brass | 1.22 MB | 57 |
| Wine Glasses | Fun | 0.96 MB |  |
| FM Electric Piano | Keys | 1.21 MB | 6 |
| FM Piano (TX81Z) | Keys | 1.25 MB | 6 |
| Grand Piano | Keys | 2.48 MB | 1 |
| Harpsichord | Keys | 2.01 MB | 7 |
| Marimba | Mallets | 0.92 MB | 13 |
| Vibraphone | Mallets | 1.32 MB | 12 |
| Xylophone | Mallets | 0.33 MB | 14 |
| Cello Section | Orchestral | 1.71 MB | 43 |
| Concert Harp | Orchestral | 1.36 MB | 47 |
| Orchestra Hit | Orchestral | 0.26 MB | 56 |
| Pizzicato Strings | Orchestral | 0.40 MB | 46 |
| String Section | Orchestral | 1.91 MB | 49 |
| Violin | Orchestral | 1.99 MB | 41 |
| 60s Combo Organ | Organ | 1.26 MB | 17 |
| Ballpark Organ | Organ | 1.46 MB | 17 |
| Church Organ | Organ | 1.69 MB | 20 |
| Gospel Organ | Organ | 1.46 MB | 17 |
| Jazz Organ | Organ | 1.36 MB | 18 |
| Rock Organ | Organ | 1.40 MB | 19 |
| Theremin | Sci-Fi | 1.21 MB |  |
| 808 Bass | Synth / Bass | 1.19 MB | 39 |
| Acid Bass | Synth / Bass | 0.76 MB | 40 |
| Reese Bass | Synth / Bass | 1.20 MB | 40 |
| Synth Bass | Synth / Bass | 0.87 MB | 39 |
| Synth Brass | Synth / Brass | 1.21 MB | 63 |
| Hoover | Synth / Lead | 1.26 MB |  |
| Saw Lead | Synth / Lead | 1.18 MB | 82 |
| Square Lead | Synth / Lead | 0.66 MB | 81 |
| Synth Pluck | Synth / Lead | 0.34 MB |  |
| Supersaw | Synth / Pad | 1.50 MB | 91 |
| Warm Pad | Synth / Pad | 1.63 MB | 90 |
| Blues Harmonica | Woodwinds | 2.23 MB | 23 |
| Clarinet | Woodwinds | 1.65 MB | 72 |
| Flute | Woodwinds | 1.73 MB | 74 |
| Oboe | Woodwinds | 1.47 MB | 69 |
| Ocarina | Woodwinds | 1.26 MB | 80 |
| Tenor Sax | Woodwinds | 2.60 MB | 67 |
| Kalimba | World | 0.68 MB | 109 |
| Sitar | World | 1.57 MB | 105 |
| Steel Drum | World | 0.71 MB | 115 |
