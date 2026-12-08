# Source of this copy

Copied from guitar-live-notes (`~/GIT/guitar-live-notes`, MIT licence, see [`LICENSE`](LICENSE)) at commit
`315df73111cbca118c61b8682bef7b557f4e5965`, per decision D51 (reuse its dataset preparation and scoring, keep this
repo self-contained). Everything that needs torch or the model was removed.

| File here | Copied from | Kept | Removed |
|---|---|---|---|
| `guitarset.py` | `~/GIT/guitar-live-notes/src/glnotes/guitarset.py` | `Archive`, `zenodo_archive`, `ANNOTATIONS`, `MONO_AUDIO`, `PLAYER_SPLIT`, `checksum`, `fetch_archive`, `index_members`, `parse_notes` | `prepare_manifest`, `read_split`, `load_audio`, `main` |
| `guitar_techs.py` | `~/GIT/guitar-live-notes/src/glnotes/guitar_techs.py` | `MUSIC`, `SINGLES`, `CHORDS`, `midi_notes`, `alignment_seconds` | feature/model code (`isolated_note_takes`, windows, `mix_plucks`, `chord_*`, `test_items`, `main`) |
| `evaluate.py` | `~/GIT/guitar-live-notes/src/glnotes/evaluate.py` (+ `MIDI_MIN`/`MIDI_MAX` from `~/GIT/guitar-live-notes/src/glnotes/model.py`) | `reference_notes`, `reference_groups`, the `match_notes` call from `score()` (as `match_events`) | `infer`, the rest of `score`, `choose_threshold`, `main` |

The code is otherwise unchanged. Do not edit it to change scoring rules: the benchmark's note scores are meant to
stay comparable with guitar-live-notes' published numbers.
