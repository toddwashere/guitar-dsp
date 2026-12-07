"""Load, validate and write benchmark clip label files (see labels/FORMAT.md).

Python standard library only. Field names match guitar-live-notes
(glnotes.guitarset.parse_notes) so its dataset code can write these files directly.
"""

import json
import math
from pathlib import Path

SCHEMA_VERSION = 1
TOP_KEYS = ("schemaVersion", "clip", "source", "notes", "chords")
NOTE_REQUIRED = ("onset", "offset", "midi")
NOTE_OPTIONAL = ("string",)
CHORD_REQUIRED = ("start", "end", "symbol")
CHORD_OPTIONAL = ("chordId",)
STRING_COUNT = 6
MIDI_LIMIT = 128


class LabelError(ValueError):
    """A label file breaks the format; the message names the clip and the field."""


def _is_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def _is_nonempty_str(value):
    return isinstance(value, str) and value != ""


class _Checker:
    def __init__(self, clip):
        self.clip = clip

    def fail(self, field, reason):
        raise LabelError(f"{self.clip}: {field}: {reason}")

    def item_keys(self, item, field, required, optional):
        if not isinstance(item, dict):
            self.fail(field, "must be a JSON object")
        for key in item:
            if key not in required and key not in optional:
                self.fail(f"{field}.{key}", "unknown key")
        for key in required:
            if key not in item:
                self.fail(f"{field}.{key}", "missing")

    def time(self, item, field, key):
        value = item[key]
        if not _is_number(value) or not math.isfinite(value) or value < 0:
            self.fail(f"{field}.{key}", f"must be a finite, non-negative number of seconds, got {value!r}")
        return value


def _clip_name(data):
    if isinstance(data, dict) and _is_nonempty_str(data.get("clip")):
        return data["clip"]
    return "<unnamed clip>"


def validate_clip(data):
    """Raise LabelError if `data` is not a valid clip label dict; return None otherwise."""
    check = _Checker(_clip_name(data))
    if not isinstance(data, dict):
        check.fail("<root>", "must be a JSON object")
    for key in data:
        if key not in TOP_KEYS:
            check.fail(key, "unknown top-level key")
    version = data.get("schemaVersion")
    if not isinstance(version, int) or isinstance(version, bool) or version != SCHEMA_VERSION:
        check.fail("schemaVersion", f"must be {SCHEMA_VERSION}, got {version!r}")
    for key in ("clip", "source"):
        if not _is_nonempty_str(data.get(key)):
            check.fail(key, "must be a non-empty string")
    for key in ("notes", "chords"):
        if not isinstance(data.get(key), list):
            check.fail(key, "missing or not a list")

    for index, item in enumerate(data["notes"]):
        field = f"notes[{index}]"
        check.item_keys(item, field, NOTE_REQUIRED, NOTE_OPTIONAL)
        onset = check.time(item, field, "onset")
        offset = check.time(item, field, "offset")
        if offset < onset:
            check.fail(f"{field}.offset", f"offset < onset ({offset!r} < {onset!r})")
        midi = item["midi"]
        if not _is_number(midi) or not math.isfinite(midi) or not 0 <= midi < MIDI_LIMIT:
            check.fail(f"{field}.midi", f"must be a finite number in [0, {MIDI_LIMIT}), got {midi!r}")
        string = item.get("string")
        if string is not None and (not isinstance(string, int) or isinstance(string, bool)
                                   or not 0 <= string < STRING_COUNT):
            check.fail(f"{field}.string", f"must be an integer 0-{STRING_COUNT - 1} or null, got {string!r}")

    spans = []
    for index, item in enumerate(data["chords"]):
        field = f"chords[{index}]"
        check.item_keys(item, field, CHORD_REQUIRED, CHORD_OPTIONAL)
        start = check.time(item, field, "start")
        end = check.time(item, field, "end")
        if end <= start:
            check.fail(f"{field}.end", f"end <= start ({end!r} <= {start!r})")
        if not _is_nonempty_str(item["symbol"]):
            check.fail(f"{field}.symbol", f"must be a non-empty string, got {item['symbol']!r}")
        chord_id = item.get("chordId")
        if chord_id is not None and not isinstance(chord_id, str):
            check.fail(f"{field}.chordId", f"must be a string or null, got {chord_id!r}")
        spans.append((start, end, index))

    spans.sort()
    for (_, previous_end, previous), (start, _, index) in zip(spans, spans[1:]):
        if start < previous_end:
            check.fail(f"chords[{index}].start", f"overlaps chords[{previous}] (starts before it ends)")


def _note_key(note):
    return note["onset"], note["midi"], -1 if note["string"] is None else note["string"]


def _normalize(data):
    notes = [{"onset": n["onset"], "offset": n["offset"], "midi": n["midi"], "string": n.get("string")}
             for n in data["notes"]]
    chords = [{"start": c["start"], "end": c["end"], "symbol": c["symbol"], "chordId": c.get("chordId")}
              for c in data["chords"]]
    return {
        "schemaVersion": data["schemaVersion"],
        "clip": data["clip"],
        "source": data["source"],
        "notes": sorted(notes, key=_note_key),
        "chords": sorted(chords, key=lambda chord: chord["start"]),
    }


def load_clip(path):
    """Read and validate a label file; return it with optional keys filled and items sorted."""
    with Path(path).open(encoding="utf-8") as handle:
        try:
            data = json.load(handle)
        except json.JSONDecodeError as error:
            raise LabelError(f"{path}: <root>: not valid JSON ({error})") from error
    validate_clip(data)
    return _normalize(data)


def dump_clip(clip, path):
    """Validate `clip` and write it to `path` as UTF-8 JSON (sorted, optional keys explicit)."""
    validate_clip(clip)
    text = json.dumps(_normalize(clip), indent=2, ensure_ascii=False, allow_nan=False)
    Path(path).write_text(text + "\n", encoding="utf-8")
