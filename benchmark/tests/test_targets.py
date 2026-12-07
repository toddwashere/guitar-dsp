"""Guards benchmark/targets.json against drifting from Todd's agreed Q09 numbers."""

import json
import unittest
from pathlib import Path

TARGETS = Path(__file__).resolve().parent.parent / "targets.json"

# The Q09 table (docs/plans/Q08-Q09-detection-benchmark.md, Todd, 2026-12-06).
EXPECTED = {
    "tuner.cents_error_median": ("tuner", "cents_error_median", "<=", 3, "cents"),
    "tuner.cents_error_p95": ("tuner", "cents_error_p95", "<=", 5, "cents"),
    "single_note.pitch_octave_accuracy": ("single_note", "pitch_octave_accuracy", ">=", 0.98, "ratio"),
    "chord.time_accuracy": ("chord", "time_accuracy", ">=", 0.90, "ratio"),
    "chord.change_latency_s": ("chord", "change_latency_s", "<=", 0.3, "s"),
    "chord.flicker_per_minute": ("chord", "flicker_per_minute", "<=", 1, "per minute"),
    "draft_tab.note_onset_50ms_accuracy": ("draft_tab", "note_onset_50ms_accuracy", ">=", 0.85, "ratio"),
}


def load():
    with TARGETS.open(encoding="utf-8") as handle:
        return json.load(handle)


class TargetsTest(unittest.TestCase):
    def test_targets_match_q09_table_exactly(self):
        data = load()
        self.assertEqual(set(data), {"schemaVersion", "source", "targets"})
        self.assertEqual(data["schemaVersion"], 1)
        self.assertIn("Q08-Q09-detection-benchmark.md", data["source"])
        self.assertIn("Todd, 2026-12-06", data["source"])
        self.assertEqual(len(data["targets"]), 7)
        actual = {}
        for target in data["targets"]:
            self.assertEqual(set(target), {"id", "feature", "metric", "comparison", "value", "unit"})
            actual[target["id"]] = (target["feature"], target["metric"], target["comparison"],
                                    target["value"], target["unit"])
        self.assertEqual(actual, EXPECTED)

    def test_target_ids_unique_and_comparisons_valid(self):
        targets = load()["targets"]
        ids = [target["id"] for target in targets]
        self.assertEqual(len(ids), len(set(ids)))
        for target in targets:
            self.assertIn(target["comparison"], ("<=", ">="))
            self.assertNotIsInstance(target["value"], bool)
            self.assertIsInstance(target["value"], (int, float))


if __name__ == "__main__":
    unittest.main()
