"""Lab take expectations and sequence checks (benchmark/lab.py)."""

import ast
import re
import tempfile
import unittest
from pathlib import Path

import lab
from detectors import DetectorOutput

REGRESSION = lab.REPO / "apps" / "ios" / "prototypes" / "regression.py"


def regression_case(source, name):
    """Return (file name, body) of one @case in regression.py."""
    match = re.search(rf"@case\('{re.escape(name)}', '([^']+)'.*?(?=\n@case|\ndef main)", source, re.S)
    return match.group(1), match.group(0)


class ExpectationsTest(unittest.TestCase):
    def test_expectations_match_regression_cases(self):
        source = REGRESSION.read_text(encoding="utf-8")
        verse = re.search(r"MARY_VERSE = '([^']+)'", source).group(1).split()
        takes = {t["name"]: t for t in lab.load_expectations()["takes"]}
        self.assertEqual(sorted(takes), ["fast-strum", "mary-melody", "slow-strum", "strum-and-sing"])
        for name, take in takes.items():
            filename, body = regression_case(source, name)
            self.assertEqual(take["audio"], f"apps/ios/test-results/Recordings/{filename}", name)
            self.assertTrue(lab.audio_path(take).is_file(), name)
            chords = re.search(r"is_subsequence\((\[[^\]]*\]), chords\)", body)
            self.assertEqual(take["chords"], ast.literal_eval(chords.group(1)) if chords else [], name)
            limit = re.search(r"len\(notes\) <= (\d+)", body)
            self.assertEqual(take["maxStrayNotes"], int(limit.group(1)) if limit else None, name)
        self.assertEqual([n.rstrip("0123456789") for n in takes["mary-melody"]["notes"]], verse)
        self.assertEqual(lab.load_expectations()["chordHoldSeconds"],
                         float(re.search(r"CHORD_HOLD = ([0-9.]+)", source).group(1)))

    def test_missing_take_audio_is_skipped_not_failed(self):
        with tempfile.TemporaryDirectory() as tmp:
            expectations = {"chordHoldSeconds": 0.25, "takes": [
                {"name": "gone", "audio": str(Path(tmp) / "missing.wav"), "notes": ["A4"], "chords": [],
                 "maxStrayNotes": None}]}
            results = lab.score_lab(expectations, lambda path: self.fail("detector ran on missing audio"))
        self.assertEqual([(r["name"], r["status"]) for r in results], [("gone", "skipped")])

    def test_octave_error_fails_lab_note_sequence(self):
        take = {"name": "melody", "notes": ["G#4", "F#4", "E4"], "chords": [], "maxStrayNotes": None}
        right = lab.check_take(take, DetectorOutput(notes=[(0.0, 68), (0.5, 66), (1.0, 64)]), 0.25)
        self.assertEqual(right["status"], "pass")
        octave = lab.check_take(take, DetectorOutput(notes=[(0.0, 68), (0.5, 54), (1.0, 64)]), 0.25)  # F#3
        self.assertEqual(octave["status"], "fail")
        self.assertAlmostEqual(octave["checks"]["notes"]["accuracy"], 2 / 3)


if __name__ == "__main__":
    unittest.main()
