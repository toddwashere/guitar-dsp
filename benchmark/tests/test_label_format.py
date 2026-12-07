"""Tests for the benchmark clip label format (benchmark/labels/FORMAT.md)."""

import copy
import json
import math
import tempfile
import unittest
from pathlib import Path

from label_format import LabelError, dump_clip, load_clip, validate_clip

BENCHMARK = Path(__file__).resolve().parent.parent
FIXTURES = BENCHMARK / "labels" / "fixtures"
VALID = sorted((FIXTURES / "valid").glob("*.json"))
INVALID = sorted((FIXTURES / "invalid").glob("*.json"))

# The field each invalid fixture must name in its error message.
INVALID_FIELDS = {
    "bad_chord_id": "chords[0].chordId",
    "bad_schema_version": "schemaVersion",
    "chord_end_not_after_start": "chords[0].end",
    "chord_not_object": "chords[0]",
    "empty_source": "source",
    "empty_symbol": "chords[0].symbol",
    "infinite_offset": "notes[0].offset",
    "midi_out_of_range": "notes[0].midi",
    "nan_onset": "notes[0].onset",
    "note_missing_midi": "notes[0].midi",
    "notes_not_list": "notes",
    "offset_before_onset": "notes[0].offset",
    "overlapping_chords": "chords[1].start",
    "string_out_of_range": "notes[0].string",
    "unknown_key": "notes[0].velocity",
}

REQUIRED_INVALID = {
    "offset_before_onset", "string_out_of_range", "overlapping_chords", "nan_onset", "infinite_offset",
    "note_missing_midi", "chord_not_object", "unknown_key", "bad_schema_version",
}


def clip(**overrides):
    data = {"schemaVersion": 1, "clip": "test-clip", "source": "synthetic", "notes": [], "chords": []}
    data.update(overrides)
    return data


def note(**overrides):
    item = {"onset": 0.0, "offset": 0.5, "midi": 40.0, "string": 0}
    item.update(overrides)
    return item


def chord(**overrides):
    item = {"start": 0.0, "end": 1.0, "symbol": "G:maj"}
    item.update(overrides)
    return item


def write_json(directory, data):
    path = Path(directory) / "clip.json"
    path.write_text(json.dumps(data), encoding="utf-8")
    return path


class LabelFormatTest(unittest.TestCase):
    def assertRejects(self, data, field):
        with self.assertRaises(LabelError) as caught:
            validate_clip(data)
        message = str(caught.exception)
        self.assertIn(field, message)
        if isinstance(data, dict) and isinstance(data.get("clip"), str) and data["clip"]:
            self.assertIn(data["clip"], message)
        return message

    def test_format_doc_names_every_field_and_rule(self):
        text = (BENCHMARK / "labels" / "FORMAT.md").read_text(encoding="utf-8")
        for word in ("schemaVersion", "clip", "source", "notes", "chords", "onset", "offset", "midi",
                     "string", "start", "end", "symbol", "chordId", "null", "Harte", "music-theory-core",
                     "guitarset/mic", "guitar-techs/di", "lab/phone", "synthetic",
                     "glnotes.guitarset.parse_notes", "LabelError", "NaN", "Infinity", "negative",
                     "offset < onset", "[0, 128)", "boolean", "end <= start", "empty", "overlap",
                     "unknown", "JSON object", "not a list", "missing"):
            self.assertIn(word, text, word)

    def test_load_sorts_notes_and_chords(self):
        loaded = load_clip(FIXTURES / "valid" / "strum_and_chords.json")
        self.assertEqual([n["string"] for n in loaded["notes"]], [0, 1, 2, 3, 4, 5])
        onsets = [n["onset"] for n in loaded["notes"]]
        self.assertEqual(onsets, sorted(onsets))
        self.assertLessEqual(onsets[-1] - onsets[0], 0.022)
        self.assertEqual([c["symbol"] for c in loaded["chords"]], ["G:maj", "C:maj", "N"])
        self.assertEqual([c["chordId"] for c in loaded["chords"]], ["G-major", None, None])
        singles = load_clip(FIXTURES / "valid" / "single_notes.json")
        self.assertEqual([(n["onset"], n["string"]) for n in singles["notes"]], [(0.0, 0), (1.0, 1), (2.0, 3)])

    def test_sort_ties_unknown_string_before_known(self):
        data = clip(notes=[note(string=2), note(string=0), {"onset": 0.0, "offset": 0.5, "midi": 40.0}])
        with tempfile.TemporaryDirectory() as directory:
            loaded = load_clip(write_json(directory, data))
        self.assertEqual([n["string"] for n in loaded["notes"]], [None, 0, 2])

    def test_valid_fixtures_round_trip(self):
        self.assertEqual({p.name for p in VALID},
                         {"single_notes.json", "strum_and_chords.json", "glnotes_shape.json"})
        for path in VALID:
            with self.subTest(fixture=path.name), tempfile.TemporaryDirectory() as directory:
                first = load_clip(path)
                copy_path = Path(directory) / "copy.json"
                dump_clip(first, copy_path)
                self.assertEqual(load_clip(copy_path), first)
                # The written file is UTF-8 JSON with no NaN/Infinity extensions.
                json.loads(copy_path.read_text(encoding="utf-8"), parse_constant=self.fail)

    def test_every_invalid_fixture_is_rejected(self):
        names = {p.stem for p in INVALID}
        self.assertTrue(REQUIRED_INVALID <= names, REQUIRED_INVALID - names)
        self.assertEqual(names, set(INVALID_FIELDS))
        for path in INVALID:
            with self.subTest(fixture=path.name):
                with self.assertRaises(LabelError) as caught:
                    load_clip(path)
                self.assertIn(INVALID_FIELDS[path.stem], str(caught.exception))
                self.assertIn(path.stem, str(caught.exception))

    def test_rejects_each_invalid_case_with_field_in_message(self):
        nan, inf = float("nan"), float("inf")
        cases = [
            (clip(schemaVersion=2), "schemaVersion"),
            (clip(schemaVersion="1"), "schemaVersion"),
            ({k: v for k, v in clip().items() if k != "schemaVersion"}, "schemaVersion"),
            ({k: v for k, v in clip().items() if k != "clip"}, "clip"),
            (clip(clip=""), "clip"),
            ({k: v for k, v in clip().items() if k != "source"}, "source"),
            (clip(source=""), "source"),
            (clip(notes={}), "notes"),
            (clip(chords="G:maj"), "chords"),
            (clip(notes=[{"offset": 0.5, "midi": 40.0}]), "notes[0].onset"),
            (clip(notes=[{"onset": 0.0, "midi": 40.0}]), "notes[0].offset"),
            (clip(notes=[{"onset": 0.0, "offset": 0.5}]), "notes[0].midi"),
            (clip(chords=[{"end": 1.0, "symbol": "G"}]), "chords[0].start"),
            (clip(chords=[{"start": 0.0, "symbol": "G"}]), "chords[0].end"),
            (clip(chords=[{"start": 0.0, "end": 1.0}]), "chords[0].symbol"),
            (clip(notes=[note(onset=nan)]), "notes[0].onset"),
            (clip(notes=[note(onset=-0.1)]), "notes[0].onset"),
            (clip(notes=[note(offset=inf)]), "notes[0].offset"),
            (clip(notes=[note(onset=-inf)]), "notes[0].onset"),
            (clip(notes=[note(onset=1.0, offset=0.9)]), "notes[0].offset"),
            (clip(notes=[note(midi=nan)]), "notes[0].midi"),
            (clip(notes=[note(midi=-1)]), "notes[0].midi"),
            (clip(notes=[note(midi=128)]), "notes[0].midi"),
            (clip(notes=[note(midi="40")]), "notes[0].midi"),
            (clip(notes=[note(), note(string=6)]), "notes[1].string"),
            (clip(notes=[note(string=-1)]), "notes[0].string"),
            (clip(notes=[note(string=1.0)]), "notes[0].string"),
            (clip(chords=[chord(start=nan)]), "chords[0].start"),
            (clip(chords=[chord(start=-1.0)]), "chords[0].start"),
            (clip(chords=[chord(end=inf)]), "chords[0].end"),
            (clip(chords=[chord(start=1.0, end=1.0)]), "chords[0].end"),
            (clip(chords=[chord(start=1.0, end=0.5)]), "chords[0].end"),
            (clip(chords=[chord(symbol="")]), "chords[0].symbol"),
            (clip(chords=[chord(symbol=None)]), "chords[0].symbol"),
            (clip(chords=[chord(chordId=7)]), "chords[0].chordId"),
            (clip(chords=[chord(start=2.0, end=3.0), chord(start=0.0, end=2.5)]), "chords[0].start"),
            (dict(clip(), extra=1), "extra"),
            (clip(notes=[note(velocity=1)]), "notes[0].velocity"),
            (clip(chords=[chord(root="G")]), "chords[0].root"),
        ]
        for data, field in cases:
            with self.subTest(field=field, data=repr(data)[:120]):
                self.assertRejects(data, field)

    def test_rejects_boolean_string_index(self):
        self.assertRejects(clip(notes=[note(string=True)]), "notes[0].string")
        self.assertRejects(clip(notes=[note(string=False)]), "notes[0].string")
        self.assertRejects(clip(notes=[note(onset=False)]), "notes[0].onset")
        self.assertRejects(clip(notes=[note(midi=True)]), "notes[0].midi")
        self.assertRejects(clip(schemaVersion=True), "schemaVersion")
        self.assertRejects(clip(chords=[chord(end=True)]), "chords[0].end")

    def test_rejects_malformed_items_with_label_error(self):
        # Never a KeyError or TypeError: every shape problem is a LabelError.
        for data, field in [
            (clip(notes=[None]), "notes[0]"),
            (clip(notes=[[0.0, 0.5, 40.0]]), "notes[0]"),
            (clip(notes=[note(), "C4"]), "notes[1]"),
            (clip(chords=[42]), "chords[0]"),
            (clip(chords=[chord(), None]), "chords[1]"),
        ]:
            with self.subTest(field=field):
                self.assertRejects(data, field)
        for data in (None, [], "clip", 1):
            with self.subTest(data=data), self.assertRaises(LabelError):
                validate_clip(data)
        self.assertTrue(issubclass(LabelError, ValueError))

    def test_accepts_glnotes_note_shape(self):
        # glnotes.guitarset.parse_notes: float midi, int string 0-5, no other keys, offset may equal onset.
        notes = [{"onset": 0.25, "offset": 0.25, "midi": 40.0, "string": 0},
                 {"onset": 0.5, "offset": 1.25, "midi": 52.01, "string": 1},
                 {"onset": 0.5, "offset": 0.75, "midi": 64.4, "string": 5}]
        data = clip(source="guitarset/mic", notes=copy.deepcopy(notes))
        validate_clip(data)
        self.assertEqual(data["notes"], notes)
        with tempfile.TemporaryDirectory() as directory:
            loaded = load_clip(write_json(directory, data))
        self.assertEqual(loaded["notes"], notes)
        self.assertEqual(loaded["chords"], [])

    def test_missing_string_loads_as_null(self):
        # glnotes.guitar_techs.midi_notes: integer midi, no string key.
        data = clip(source="guitar-techs/di", notes=[{"onset": 0.0, "offset": 0.5, "midi": 40}],
                    chords=[chord()])
        validate_clip(data)
        with tempfile.TemporaryDirectory() as directory:
            loaded = load_clip(write_json(directory, data))
        self.assertEqual(loaded["notes"], [{"onset": 0.0, "offset": 0.5, "midi": 40, "string": None}])
        self.assertIsNone(loaded["chords"][0]["chordId"])
        glnotes = load_clip(FIXTURES / "valid" / "glnotes_shape.json")
        self.assertIn(None, [n["string"] for n in glnotes["notes"]])
        self.assertTrue(all(math.isfinite(n["midi"]) for n in glnotes["notes"]))


if __name__ == "__main__":
    unittest.main()
