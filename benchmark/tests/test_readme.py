"""Guards benchmark/README.md and the copied guitar-live-notes code's notices."""

import unittest
from pathlib import Path

BENCHMARK = Path(__file__).resolve().parent.parent
SOURCE_COMMIT = "315df73111cbca118c61b8682bef7b557f4e5965"


class ReadmeTest(unittest.TestCase):
    def setUp(self):
        self.text = (BENCHMARK / "README.md").read_text(encoding="utf-8")

    def test_readme_points_to_format_targets_and_test_command(self):
        for target in ("labels/FORMAT.md", "targets.json"):
            self.assertIn(target, self.text)
            self.assertTrue((BENCHMARK / target).is_file(), target)
        self.assertIn("uv run --project benchmark python -m unittest discover -s benchmark/tests -t benchmark",
                      self.text)
        for later in ("score.py", "report", "CLI", "Dataset"):
            self.assertIn(later, self.text)

    def test_readme_records_dataset_licences_and_q08b_design(self):
        for credit in ("GuitarSet 1.1.0", "Qingyang Xi", "https://doi.org/10.5281/zenodo.3371780",
                       "Guitar-TECHS", "Hegel Pedroza", "https://zenodo.org/records/14963133",
                       "https://creativecommons.org/licenses/by/4.0/", "Todd's own recordings", "MIT"):
            self.assertIn(credit, self.text)
        self.assertIn("## Q08b guided recorder (design)", self.text)
        design = self.text.split("## Q08b guided recorder (design)", 1)[1]
        for idea in ("play open G, strum 4 times", "10 minutes", "phone", "Scarlett", "label"):
            self.assertIn(idea, design)
        for metric in ("tuner.cents_error_median", "chord.change_latency_s", "chord.flicker_per_minute",
                       "single_note.pitch_octave_accuracy", "draft_tab.note_onset_50ms_accuracy"):
            self.assertIn(metric, self.text)

    def test_glnotes_copy_keeps_mit_notice_and_source_commit(self):
        copy = BENCHMARK / "glnotes_copy"
        licence = (copy / "LICENSE").read_text(encoding="utf-8")
        self.assertIn("MIT License", licence)
        self.assertIn("Permission is hereby granted, free of charge", licence)
        source = (copy / "SOURCE.md").read_text(encoding="utf-8")
        self.assertIn(SOURCE_COMMIT, source)
        copied = sorted(p.name for p in copy.glob("*.py") if p.name != "__init__.py")
        self.assertEqual(copied, ["evaluate.py", "guitar_techs.py", "guitarset.py"])
        for name in copied:
            self.assertIn(f"`{name}`", source)
            self.assertIn("315df73", (copy / name).read_text(encoding="utf-8"))
        self.assertIn("glnotes_copy/", self.text)


if __name__ == "__main__":
    unittest.main()
