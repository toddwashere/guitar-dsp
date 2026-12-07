"""Guards benchmark/README.md against pointing at moved files or a stale test command."""

import unittest
from pathlib import Path

BENCHMARK = Path(__file__).resolve().parent.parent


class ReadmeTest(unittest.TestCase):
    def test_readme_points_to_format_targets_and_test_command(self):
        text = (BENCHMARK / "README.md").read_text(encoding="utf-8")
        for target in ("labels/FORMAT.md", "targets.json"):
            self.assertIn(target, text)
            self.assertTrue((BENCHMARK / target).is_file(), target)
        self.assertIn("python3 -m unittest discover -s benchmark/tests -t benchmark", text)
        self.assertIn("gds-016", text)
        for later in ("score.py", "report", "CLI", "Dataset"):
            self.assertIn(later, text)


if __name__ == "__main__":
    unittest.main()
