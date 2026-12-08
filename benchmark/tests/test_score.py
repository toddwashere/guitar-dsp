"""Scoring CLI, report, quick subset and baselines (benchmark/score.py)."""

import contextlib
import io
import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np
import soundfile

import lab
import score
from label_format import dump_clip

TARGET_IDS = [t["id"] for t in json.loads(score.TARGETS.read_text(encoding="utf-8"))["targets"]]


def write_tone(path, rate=48000, seconds=2.0, hz=220.0):
    t = np.arange(int(seconds * rate)) / rate
    soundfile.write(path, np.where(t >= 0.5, 0.3 * np.sin(2 * np.pi * hz * t), 0.0), rate, subtype="PCM_16")


def synthetic_lab(folder):
    write_tone(folder / "take.wav")
    expectations = {"chordHoldSeconds": 0.25, "takes": [
        {"name": "tone", "audio": str(folder / "take.wav"), "notes": ["A3"], "chords": [], "maxStrayNotes": 3}]}
    path = folder / "expectations.json"
    path.write_text(json.dumps(expectations), encoding="utf-8")
    return path


class ScoreRunTest(unittest.TestCase):
    def run_score(self, tmp, *args, env=None):
        environment = {"GUITAR_SPEECH_BENCH_CACHE": str(tmp / "cache"), **(env or {})}
        with mock.patch.dict(os.environ, environment), contextlib.redirect_stdout(io.StringIO()), \
                contextlib.redirect_stderr(io.StringIO()):
            return score.main(["--out", str(tmp / "out"), "--jobs", "1", "--baseline-dir", str(tmp / "baselines"),
                               "--lab-expectations", str(synthetic_lab(tmp)), *args])

    def test_run_without_prepared_data_scores_lab_and_names_missing_sources(self):
        with tempfile.TemporaryDirectory() as name:
            tmp = Path(name)
            self.assertEqual(self.run_score(tmp, "--detector", "fastlane"), 0)
            report = (tmp / "out" / "report.md").read_text(encoding="utf-8")
            result = json.loads((tmp / "out" / "scores.json").read_text(encoding="utf-8"))
        self.assertEqual(result["missingSources"], list(score.SOURCES))
        for source in score.SOURCES:
            self.assertIn(source, report)
        self.assertEqual([(r["name"], r["status"]) for r in result["detectors"]["fastlane"]["lab"]],
                         [("tone", "pass")])
        self.assertIn("| tone | pass |", report)

    def test_full_baseline_refuses_when_a_detector_is_not_available(self):
        with tempfile.TemporaryDirectory() as name:
            tmp = Path(name)
            (tmp / "cache" / "audio" / "guitar-techs" / "di").mkdir(parents=True)
            (tmp / "cache" / "labels" / "guitar-techs" / "di").mkdir(parents=True)
            write_tone(tmp / "cache" / "audio" / "guitar-techs" / "di" / "P3_01.wav")
            dump_clip({"schemaVersion": 1, "clip": "P3_01", "source": "guitar-techs/di", "chords": [],
                       "notes": [{"onset": 0.5, "offset": 2.0, "midi": 57, "string": None}]},
                      tmp / "cache" / "labels" / "guitar-techs" / "di" / "P3_01.json")
            no_glnotes = tmp / "no-glnotes"
            no_glnotes.mkdir()
            code = self.run_score(tmp, "--detector", "all", "--save-baseline", env={"GLNOTES_ROOT": str(no_glnotes)})
            self.assertEqual(code, 3)
            self.assertFalse((tmp / "baselines" / "full.json").exists())
            self.assertFalse((tmp / "report.md").exists())
            result = json.loads((tmp / "out" / "scores.json").read_text(encoding="utf-8"))
            self.assertIn("guitar-techs/di", result["detectors"]["fastlane"]["sources"])

    def test_saved_full_baseline_report_includes_the_baseline_comparison(self):
        # Prevents the committed benchmark/report.md saying "No saved full baseline yet" for the run that is the baseline.
        with tempfile.TemporaryDirectory() as name:
            tmp = Path(name)
            (tmp / "cache" / "audio" / "guitar-techs" / "di").mkdir(parents=True)
            (tmp / "cache" / "labels" / "guitar-techs" / "di").mkdir(parents=True)
            write_tone(tmp / "cache" / "audio" / "guitar-techs" / "di" / "P3_01.wav")
            dump_clip({"schemaVersion": 1, "clip": "P3_01", "source": "guitar-techs/di", "chords": [],
                       "notes": [{"onset": 0.5, "offset": 2.0, "midi": 57, "string": None}]},
                      tmp / "cache" / "labels" / "guitar-techs" / "di" / "P3_01.json")
            stub = {"glnotes": lambda path: score.detectors.DetectorOutput(notes=[(0.5, 57)])}
            with mock.patch.dict(score.detectors.DETECTORS, stub):
                code = self.run_score(tmp, "--detector", "all", "--save-baseline")
            self.assertEqual(code, 0)
            report = (tmp / "report.md").read_text(encoding="utf-8")
            self.assertNotIn("No saved full baseline yet", report)
            self.assertIn("This run is the saved baseline", report)
            self.assertIn("| `draft_tab.note_onset_50ms_accuracy` | glnotes |", report)
            self.assertEqual(report, (tmp / "out" / "report.md").read_text(encoding="utf-8"))


class ReportTest(unittest.TestCase):
    def test_report_lists_every_target_with_pass_fail_or_na(self):
        targets = json.loads(score.TARGETS.read_text(encoding="utf-8"))["targets"]
        judged = {t["id"]: {"value": None, "status": "n/a", "sources": []} for t in targets}
        judged["chord.time_accuracy"] = {"value": 0.95, "status": "pass", "sources": ["guitarset/mic"]}
        judged["tuner.cents_error_median"] = {"value": 7.5, "status": "fail", "sources": ["guitarset/mic"]}
        result = {"mode": "full", "split": "test", "date": "2026-12-08", "gitCommit": "abc", "elapsedSeconds": 1.0,
                  "glnotesThreshold": 0.82, "missingSources": [], "missingClips": [],
                  "detectors": {"fastlane": {"reason": None, "sources": {}, "failedClips": {}, "lab": [],
                                             "targets": judged}}}
        report = score.render_report(result, targets)
        rows = {line.split("|")[1].strip(" `"): line for line in report.splitlines()
                if line.startswith("| `")}
        self.assertEqual(sorted(rows), sorted(TARGET_IDS))
        self.assertIn("95.0% pass", rows["chord.time_accuracy"])
        self.assertIn("7.5 ¢ fail", rows["tuner.cents_error_median"])
        self.assertTrue(rows["draft_tab.note_onset_50ms_accuracy"].rstrip(" |").endswith("n/a"))
        self.assertIn("Dataset credits", report)
        self.assertIn("CC BY 4.0", report)


class QuickSubsetTest(unittest.TestCase):
    def test_quick_subset_is_fixed_and_at_most_180_seconds(self):
        subset = json.loads(score.QUICK_SUBSET.read_text(encoding="utf-8"))
        lab_seconds = sum(soundfile.info(str(lab.audio_path(t))).duration
                          for t in lab.load_expectations()["takes"] if lab.audio_path(t).is_file())
        total = sum(c["seconds"] for c in subset["clips"]) + lab_seconds
        self.assertLessEqual(total, 180)
        self.assertEqual(subset["maxSeconds"], 180)
        guitarset = [c["clip"] for c in subset["clips"] if c["source"] == "guitarset/mic"]
        self.assertTrue(all(score.clip_split("guitarset/mic", c) == "test" for c in guitarset))
        self.assertEqual({c.rsplit("_", 1)[-1] for c in guitarset}, {"comp", "solo"})
        self.assertTrue({"guitar-techs/di", "guitar-techs/micamp"} <= {c["source"] for c in subset["clips"]})


class BaselineTest(unittest.TestCase):
    def test_committed_baselines_have_provenance_and_every_target(self):
        expected_detectors = {"full": ["fastlane", "glnotes"], "quick": ["fastlane"]}
        for kind, detectors in expected_detectors.items():
            baseline = json.loads((score.BASELINES / f"{kind}.json").read_text(encoding="utf-8"))
            self.assertEqual(baseline["kind"], kind)
            self.assertRegex(baseline["gitCommit"], r"^[0-9a-f]{40}")
            self.assertRegex(baseline["date"], r"^\d{4}-\d{2}-\d{2}T")
            self.assertEqual(baseline["detectors"], detectors)
            self.assertEqual(baseline["glnotesThreshold"], 0.82)
            self.assertTrue(baseline["archives"])
            for detector in detectors:
                self.assertEqual(sorted(baseline["targets"][detector]), sorted(TARGET_IDS), detector)
                for judged in baseline["targets"][detector].values():
                    self.assertIn(judged["status"], ("pass", "fail", "n/a"))
        self.assertIn("## Targets (Q09)", (score.BENCHMARK / "report.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
