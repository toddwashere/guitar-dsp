# Clip label format (schema version 1)

One JSON file per clip holds the reference labels for that clip: note events and chord segments.
`benchmark/label_format.py` loads (`load_clip`), validates (`validate_clip`) and writes (`dump_clip`) these files.
Times are seconds from the start of the clip's audio.

## File

```json
{
  "schemaVersion": 1,
  "clip": "00_BN1-129-Eb_comp",
  "source": "guitarset/mic",
  "notes": [
    {"onset": 0.5, "offset": 1.25, "midi": 52.01, "string": 1}
  ],
  "chords": [
    {"start": 0.0, "end": 2.0, "symbol": "G:maj", "chordId": null}
  ]
}
```

| Key | Type | Meaning |
|---|---|---|
| `schemaVersion` | integer, exactly `1` | Format version. |
| `clip` | non-empty string | Clip id, unique within its source. |
| `source` | non-empty string | Where the clip comes from, for example "guitarset/mic", "guitar-techs/di", "lab/phone", "synthetic" (a label, not a path). |
| `notes` | list of note events | May be empty. |
| `chords` | list of chord segments | May be empty. |

## Note event

`{"onset", "offset", "midi", "string"}`

| Key | Required | Type | Meaning |
|---|---|---|---|
| `onset` | yes | number | Note start, seconds. |
| `offset` | yes | number | Note end, seconds. `offset == onset` is allowed. |
| `midi` | yes | number | MIDI pitch. May be fractional (GuitarSet stores the mean pitch); scorers round it. |
| `string` | no | integer 0–5 or `null` | String index, 0 = low E, 5 = high E. `null` or absent when unknown (for example Guitar-TECHS MIDI-derived labels). Absent loads as `null`. |

These field names match guitar-live-notes' `glnotes.guitarset.parse_notes` output (float `midi`, integer
`string`, no other keys), and `glnotes.guitar_techs.midi_notes` output (no `string`), so that code can write
these files without a translation layer (compatibility checked against guitar-live-notes commit `315df73`).

## Chord segment

`{"start", "end", "symbol", "chordId"}`

| Key | Required | Type | Meaning |
|---|---|---|---|
| `start` | yes | number | Segment start, seconds. |
| `end` | yes | number | Segment end, seconds. |
| `symbol` | yes | non-empty string | Harte-style chord symbol as given by the source, for example `C:maj`, `G:7`, or `N` for no chord. Stored verbatim, not normalized. |
| `chordId` | no | string or `null` | The music-theory-core chord id for this symbol, or `null` when not mapped. Absent loads as `null`. The mapping arrives once music-theory-core has chord data. |

## Loading

`load_clip(path)` reads UTF-8 JSON, validates it, and returns a dict with:

- every note carrying all four keys (`string` filled with `null` when absent), sorted by `(onset, midi, string)`
  with a `null` string ordered before string 0;
- every chord segment carrying all four keys (`chordId` filled with `null` when absent), sorted by `start`.

`dump_clip(clip, path)` validates and writes the same normalized shape as UTF-8 JSON, so load → dump → load gives an
identical dict.

## Validation rules

`validate_clip(data)` raises `LabelError` (a `ValueError` subclass) whose message names the clip and the offending
field (for example `my-clip: notes[3].offset: offset < onset (0.4 < 0.5)`). It rejects:

- the file not being a JSON object;
- `schemaVersion` missing or not the integer `1` (a boolean is rejected);
- `clip` or `source` missing or empty (or not a string);
- `notes` or `chords` missing or not a list;
- a note or chord item that is not a JSON object;
- a note missing `onset`, `offset` or `midi`;
- a chord segment missing `start`, `end` or `symbol`;
- a note `onset` or `offset` that is not a number, is non-finite (`NaN`, `Infinity`) or negative;
- a note with `offset < onset`;
- a note `midi` that is not a number, is non-finite, or lies outside `[0, 128)`;
- a note `string` that is not an integer in 0–5 or `null` (a boolean is rejected);
- a chord `start` or `end` that is not a number, is non-finite or negative;
- a chord segment with `end <= start`;
- a chord segment with an empty `symbol` (or a `symbol` that is not a string);
- a chord `chordId` that is neither a string nor `null`;
- a chord segment that overlaps another segment (segments may touch: one may start exactly where another ends);
- unknown keys at the top level, in a note, or in a chord segment.

Booleans are never accepted where a number or integer is expected. `string` and `chordId` are the only optional item
keys. Everything else is accepted.
