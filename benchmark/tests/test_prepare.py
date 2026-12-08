"""Dataset preparation: archive checks and conversion of GuitarSet / Guitar-TECHS annotations to v1 labels."""

import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

import prepare
from glnotes_copy.guitarset import Archive
from label_format import validate_clip

FIXTURES = Path(__file__).resolve().parent / "fixtures"


class ArchiveTest(unittest.TestCase):
    def test_archive_with_wrong_md5_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp) / "glnotes-data" / "guitarset"
            data.mkdir(parents=True)
            (data / "annotation.zip").write_bytes(b"not the real archive")
            archive = Archive("annotation.zip", "https://invalid.example/annotation.zip", "0" * 32)
            with mock.patch.object(prepare, "fetch_archive", side_effect=AssertionError("downloaded")):
                with self.assertRaises(prepare.PrepareError) as raised:
                    prepare.find_archive(archive, Path(tmp) / "glnotes-data", Path(tmp) / "cache")
            self.assertIn("annotation.zip", str(raised.exception))
            self.assertIn("MD5", str(raised.exception))

    def test_existing_glnotes_archive_is_used_without_download(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp) / "glnotes-data" / "guitar-techs"
            data.mkdir(parents=True)
            content = b"a verified archive"
            (data / "P3_music.zip").write_bytes(content)
            archive = Archive("P3_music.zip", "https://invalid.example/P3_music.zip",
                              hashlib.md5(content).hexdigest())
            with mock.patch.object(prepare, "fetch_archive", side_effect=AssertionError("downloaded")):
                found = prepare.find_archive(archive, Path(tmp) / "glnotes-data", Path(tmp) / "cache")
            self.assertEqual(found, data / "P3_music.zip")


class GuitarSetLabelTest(unittest.TestCase):
    def test_guitarset_jams_becomes_v1_label_with_notes_and_performed_chords(self):
        doc = json.loads((FIXTURES / "tiny.jams").read_text(encoding="utf-8"))
        label, contour = prepare.guitarset_label(doc, "05_Tiny1-100-E_comp")
        validate_clip(label)
        self.assertEqual(label["source"], "guitarset/mic")
        self.assertEqual(
            [(n["onset"], n["midi"], n["string"]) for n in label["notes"]],
            [(0.5, 45.02, 0), (0.5, 49.9, 2), (2.0, 50.1, 2)],
        )
        self.assertEqual(label["notes"][0]["offset"], 1.5)
        # The performed track, verbatim, not the instructed lead-sheet chords.
        self.assertEqual([(c["start"], c["end"], c["symbol"], c["chordId"]) for c in label["chords"]],
                         [(0.0, 2.0, "D#:maj6(2)/5", None), (2.0, 4.0, "G#:7/1", None)])
        # Voiced contour points only, per string.
        self.assertEqual(contour["strings"]["0"], {"time": [0.5, 0.51, 0.53], "hz": [110.0, 110.2, 110.3]})
        self.assertNotIn("2", contour["strings"])


class GuitarTechsLabelTest(unittest.TestCase):
    def test_guitar_techs_midi_becomes_v1_label_without_strings(self):
        rate = 8000
        audio = np.zeros(rate * 2, dtype=np.float32)
        shift = 0.032  # the recording runs 32 ms behind the MIDI
        for onset in (0.5, 1.0):
            start = round((onset + shift) * rate)
            audio[start:start + rate // 10] = 0.5 * np.sin(2 * np.pi * 440 * np.arange(rate // 10) / rate)
        label = prepare.guitar_techs_label((FIXTURES / "tiny.mid").read_bytes(), audio, rate,
                                           "P3_01", "guitar-techs/di")
        validate_clip(label)
        self.assertEqual(label["source"], "guitar-techs/di")
        self.assertEqual(label["chords"], [])
        self.assertEqual([n["string"] for n in label["notes"]], [None, None])
        self.assertEqual([n["midi"] for n in label["notes"]], [60, 64])
        self.assertAlmostEqual(label["notes"][0]["onset"], 0.5 + shift)
        self.assertAlmostEqual(label["notes"][1]["offset"], 1.5 + shift)


if __name__ == "__main__":
    unittest.main()
